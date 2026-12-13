#include "Audio/TransitionRack.h"

#include <cmath>

namespace blendy
{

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

    prepared = true;
    reset();
}

void TransitionRack::reset()
{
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

} // namespace blendy
