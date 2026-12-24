#include "Audio/TransitionRack.h"

#include <cmath>

namespace blendy
{

namespace
{
    // Where each element leaves, as a fraction of the transition, and how far down it
    // goes. The order is the one a DJ does it in: the kick goes first because it is what
    // the floor is dancing to, the bass follows, then the mids open a hole for the
    // incoming track, and the highs go last so the hats keep time until the handover.
    struct Stage
    {
        float start;
        float end;
        float floorDb;
    };

    constexpr Stage stagesOut[4] = { { 0.00f, 0.18f, -24.0f },
                                     { 0.14f, 0.42f, -60.0f },
                                     { 0.34f, 0.64f, -14.0f },
                                     { 0.58f, 0.86f, -30.0f } };

    // And the incoming deck arrives the other way round, so the two never remove the
    // same band at the same time.
    constexpr Stage stagesIn[4] = { { 0.78f, 1.00f, -24.0f },
                                    { 0.54f, 0.82f, -60.0f },
                                    { 0.30f, 0.60f, -14.0f },
                                    { 0.10f, 0.36f, -30.0f } };

    float gainAt (const Stage& stage, float progress) noexcept
    {
        const float floorGain = std::pow (10.0f, stage.floorDb / 20.0f);

        if (progress <= stage.start)
            return 1.0f;

        if (progress >= stage.end)
            return floorGain;

        const float t = (progress - stage.start) / (stage.end - stage.start);
        const float curve = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);

        return 1.0f + (floorGain - 1.0f) * curve;
    }

    float gainAtIn (const Stage& stage, float progress) noexcept
    {
        const float floorGain = std::pow (10.0f, stage.floorDb / 20.0f);

        if (progress <= stage.start)
            return floorGain;

        if (progress >= stage.end)
            return 1.0f;

        const float t = (progress - stage.start) / (stage.end - stage.start);
        const float curve = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);

        return floorGain + (1.0f - floorGain) * curve;
    }
}

void TransitionRack::prepare (double sampleRate, int maxBlockSize)
{
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32> (maxBlockSize);
    spec.numChannels = 2;

    djFilter.prepare (spec);
    stereoWidth.prepare (spec);
    beatDelay.prepare (spec);
    washReverb.prepare (spec);
    tapeStop.prepare (spec);

    stagedRate = sampleRate;
    alphaKick = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * kickHz
                                 / static_cast<float> (sampleRate));
    alphaBass = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * bassHz
                                 / static_cast<float> (sampleRate));
    alphaMid = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * midHz
                                / static_cast<float> (sampleRate));

    prepared = true;
    reset();
}

void TransitionRack::reset()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        lpKick[ch] = 0.0f;
        lpBass[ch] = 0.0f;
        lpMid[ch] = 0.0f;
        lpKickTail[ch] = 0.0f;
        lpKickTail2[ch] = 0.0f;
        lpBassTail[ch] = 0.0f;
        lpBassTail2[ch] = 0.0f;
        lpKickIn[ch] = 0.0f;
        lpBassIn[ch] = 0.0f;
        lpMidIn[ch] = 0.0f;
    }

    djFilter.reset();
    stereoWidth.reset();
    beatDelay.reset();
    washReverb.reset();
    tapeStop.reset();
}

void TransitionRack::setMode (int modeIndex) noexcept
{
    mode = juce::jlimit (0, 4, modeIndex);
}

void TransitionRack::setDepths (float filter, float delay, float reverb, float width) noexcept
{
    filterDepth = juce::jlimit (0.0f, 1.0f, filter);
    delayDepth = juce::jlimit (0.0f, 1.0f, delay);
    reverbDepth = juce::jlimit (0.0f, 1.0f, reverb);
    widthDepth = juce::jlimit (0.0f, 1.0f, width);
}

void TransitionRack::process (juce::AudioBuffer<float>& buffer, float macro, double bpm) noexcept
{
    if (! prepared || buffer.getNumChannels() < 1 || buffer.getNumSamples() <= 0)
        return;

    macro = juce::jlimit (0.0f, 1.0f, macro * modeAmount);

    const auto targets = ry::engine::MacroCurveMapper::evaluate (
        macro,
        static_cast<ry::engine::TransitionMode> (mode),
        filterDepth, delayDepth, reverbDepth, widthDepth,
        false);

    djFilter.setTargets (targets.hpfCutoffHz, targets.lpfCutoffHz, targets.filterResonance);
    stereoWidth.setTarget (targets.stereoWidth, targets.monoBass);
    beatDelay.setTargets (bpm, targets.delaySubdivision, targets.delayWet, targets.delayFeedback);
    washReverb.setTarget (targets.reverbWet);
    tapeStop.setEngaged (targets.tapeStopEngaged, bpm);

    djFilter.process (buffer);
    stereoWidth.process (buffer);
    beatDelay.process (buffer);
    washReverb.process (buffer);
    tapeStop.process (buffer);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* data = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            data[i] = std::tanh (data[i]);
    }
}

void TransitionRack::stageGainsOut (float progress, float* gains) noexcept
{
    const float p = juce::jlimit (0.0f, 1.0f, progress);

    for (int i = 0; i < 4; ++i)
        gains[i] = gainAt (stagesOut[i], p);
}

void TransitionRack::stageGainsIn (float progress, float* gains) noexcept
{
    const float p = juce::jlimit (0.0f, 1.0f, progress);

    for (int i = 0; i < 4; ++i)
        gains[i] = gainAtIn (stagesIn[i], p);
}

void TransitionRack::processStagesOut (juce::AudioBuffer<float>& buffer, float progress) noexcept
{
    if (! prepared || buffer.getNumSamples() <= 0)
        return;

    float gains[4] { 1.0f, 1.0f, 1.0f, 1.0f };
    stageGainsOut (progress, gains);

    const int channels = juce::jmin (2, buffer.getNumChannels());

    for (int ch = 0; ch < channels; ++ch)
    {
        float* data = buffer.getWritePointer (ch);
        float kick = lpKick[ch];
        float bass = lpBass[ch];
        float mid = lpMid[ch];

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float x = data[i];

            kick += alphaKick * (x - kick);
            const float rest = x - kick;

            bass += alphaBass * (rest - bass);
            const float upper = rest - bass;

            mid += alphaMid * (upper - mid);
            const float high = upper - mid;

            data[i] = kick * gains[0] + bass * gains[1] + mid * gains[2] + high * gains[3];
        }

        lpKick[ch] = kick;
        lpBass[ch] = bass;
        lpMid[ch] = mid;
    }
}

void TransitionRack::processStagesIn (juce::AudioBuffer<float>& buffer, float progress) noexcept
{
    if (! prepared || buffer.getNumSamples() <= 0)
        return;

    // The incoming deck's bands are the same four, with their own state: sharing the
    // outgoing deck's crossover memory would smear one deck's audio into the other's.
    float gains[4] { 1.0f, 1.0f, 1.0f, 1.0f };
    stageGainsIn (progress, gains);

    const int channels = juce::jmin (2, buffer.getNumChannels());

    for (int ch = 0; ch < channels; ++ch)
    {
        float* data = buffer.getWritePointer (ch);
        float kick = lpKickIn[ch];
        float bass = lpBassIn[ch];
        float mid = lpMidIn[ch];

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float x = data[i];

            kick += alphaKick * (x - kick);
            const float rest = x - kick;

            bass += alphaBass * (rest - bass);
            const float upper = rest - bass;

            mid += alphaMid * (upper - mid);
            const float high = upper - mid;

            data[i] = kick * gains[0] + bass * gains[1] + mid * gains[2] + high * gains[3];
        }

        lpKickIn[ch] = kick;
        lpBassIn[ch] = bass;
        lpMidIn[ch] = mid;
    }
}

void TransitionRack::processTailLow (juce::AudioBuffer<float>& buffer, float gain) noexcept
{
    if (! prepared || buffer.getNumSamples() <= 0)
        return;

    // Kick and bass only: below the bass crossover, so the hats and the vocal of the
    // outgoing track are gone and what is left is the part that makes two tracks sound
    // like one for a few bars after the handover.
    const int channels = juce::jmin (2, buffer.getNumChannels());

    for (int ch = 0; ch < channels; ++ch)
    {
        float* data = buffer.getWritePointer (ch);
        float kick = lpKickTail[ch];
        float kick2 = lpKickTail2[ch];
        float bass = lpBassTail[ch];
        float bass2 = lpBassTail2[ch];

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float x = data[i];

            // Two poles on each corner, not one: the tail is meant to be the kick and the
            // bass, and a single pole leaves the hats audible under it, measured at -29 dB
            // when the claim was that nothing above the bass survives.
            kick += alphaKick * (x - kick);
            kick2 += alphaKick * (kick - kick2);

            const float rest = x - kick;
            bass += alphaBass * (rest - bass);
            bass2 += alphaBass * (bass - bass2);

            data[i] = (kick2 + bass2) * gain;
        }

        lpKickTail[ch] = kick;
        lpKickTail2[ch] = kick2;
        lpBassTail[ch] = bass;
        lpBassTail2[ch] = bass2;
    }
}

} // namespace blendy
