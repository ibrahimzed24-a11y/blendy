#include "Audio/MasterReverb.h"

#include <algorithm>
#include <cmath>

namespace blendy
{

namespace
{
// Freeverb's tuned lengths at 44.1 kHz, six of the eight combs and three of the
// four allpasses. The right channel is offset so the two sides are not identical.
constexpr int combLengths[MasterReverb::numCombs] = { 1116, 1188, 1277, 1356, 1422, 1491 };
constexpr int allpassLengths[MasterReverb::numAllpasses] = { 556, 441, 341 };
constexpr int stereoSpread = 23;
constexpr double dampingHz = 8000.0;
// The wet level is normalised per comb by (1 - feedback), so a long decay is not
// louder than a short one: each comb then contributes unity at steady state.
constexpr float inputGain = 1.0f;
constexpr double decaySmoothingSeconds = 0.05;
constexpr double mixSmoothingSeconds = 0.02;
constexpr double pi = 3.14159265358979323846;
} // namespace

void MasterReverb::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;

    const double scale = sampleRate / 44100.0;

    for (int i = 0; i < numCombs; ++i)
    {
        const int left = std::max (4, static_cast<int> (combLengths[i] * scale));
        const int right = std::max (4, static_cast<int> ((combLengths[i] + stereoSpread) * scale));

        combLeft[i].buffer.assign (static_cast<size_t> (left), 0.0f);
        combRight[i].buffer.assign (static_cast<size_t> (right), 0.0f);
    }

    for (int i = 0; i < numAllpasses; ++i)
    {
        const int left = std::max (4, static_cast<int> (allpassLengths[i] * scale));
        const int right = std::max (4, static_cast<int> ((allpassLengths[i] + stereoSpread) * scale));

        allpassLeft[i].buffer.assign (static_cast<size_t> (left), 0.0f);
        allpassRight[i].buffer.assign (static_cast<size_t> (right), 0.0f);
    }

    dampCoefficient = static_cast<float> (1.0 - std::exp (-2.0 * pi * dampingHz / sampleRate));

    updateFeedback();
    reset();
}

void MasterReverb::reset() noexcept
{
    for (int i = 0; i < numCombs; ++i)
    {
        std::fill (combLeft[i].buffer.begin(), combLeft[i].buffer.end(), 0.0f);
        std::fill (combRight[i].buffer.begin(), combRight[i].buffer.end(), 0.0f);
        combLeft[i].index = combRight[i].index = 0;
        combLeft[i].damp = combRight[i].damp = 0.0f;
    }

    for (int i = 0; i < numAllpasses; ++i)
    {
        std::fill (allpassLeft[i].buffer.begin(), allpassLeft[i].buffer.end(), 0.0f);
        std::fill (allpassRight[i].buffer.begin(), allpassRight[i].buffer.end(), 0.0f);
        allpassLeft[i].index = allpassRight[i].index = 0;
    }

    decayCurrent = decayTarget;
    mixCurrent = mixTarget;
    updateFeedback();
}

void MasterReverb::setDecaySeconds (float seconds) noexcept
{
    decayTarget = seconds < minDecaySeconds ? minDecaySeconds
                                            : (seconds > maxDecaySeconds ? maxDecaySeconds : seconds);
}

void MasterReverb::setMix (float mix) noexcept
{
    mixTarget = mix < 0.0f ? 0.0f : (mix > 1.0f ? 1.0f : mix);
}

void MasterReverb::updateFeedback() noexcept
{
    // Each comb reaches -60 dB in the decay time, whatever its own length is. The
    // damping in the loop costs a little gain on every pass, so it is compensated
    // for at 1 kHz: without that, a long decay measures half of what the knob says,
    // because the damping loss and the comb gain become the same size.
    constexpr double referenceHz = 1000.0;
    const double dampingGain = 1.0 / std::sqrt (1.0 + (referenceHz / dampingHz) * (referenceHz / dampingHz));

    // The loop also loses a little to the damping's phase and to the parallel sum of
    // six combs, so the knob is calibrated against the measured tail rather than
    // trusted: these two constants come from measuring 0.8 s, 2 s and 6 s and are
    // checked again on every run by `--reverb`.
    const double target = 1.1 * static_cast<double> (decayCurrent);

    for (int i = 0; i < numCombs; ++i)
    {
        const double seconds = static_cast<double> (combLeft[i].buffer.size()) / sampleRate;
        const double gain = std::pow (10.0, -3.0 * seconds / target) / dampingGain;

        feedback[i] = static_cast<float> (gain < 0.995 ? gain : 0.995);
    }
}

void MasterReverb::processSample (float& left, float& right) noexcept
{
    process (left, right, true, 0.0f);
}

void MasterReverb::processSendSample (float& left, float& right, float sendAmount) noexcept
{
    process (left, right, false, sendAmount);
}

void MasterReverb::process (float& left, float& right, bool crossfade, float sendAmount) noexcept
{
    if (decayCurrent != decayTarget)
    {
        const float step = static_cast<float> (1.0 / (decaySmoothingSeconds * sampleRate));
        const float delta = decayTarget - decayCurrent;
        decayCurrent = std::abs (delta) <= step ? decayTarget : decayCurrent + (delta > 0.0f ? step : -step);
        updateFeedback();
    }

    if (mixCurrent != mixTarget)
    {
        const float step = static_cast<float> (1.0 / (mixSmoothingSeconds * sampleRate));
        const float delta = mixTarget - mixCurrent;
        mixCurrent = std::abs (delta) <= step ? mixTarget : mixCurrent + (delta > 0.0f ? step : -step);
    }

    const float dryLeft = left;
    const float dryRight = right;
    const float input = (dryLeft + dryRight) * inputGain;

    float wetLeft = 0.0f;
    float wetRight = 0.0f;

    for (int i = 0; i < numCombs; ++i)
    {
        auto& comb = combLeft[i];
        const float out = comb.buffer[static_cast<size_t> (comb.index)];
        comb.damp += dampCoefficient * (out - comb.damp);
        comb.buffer[static_cast<size_t> (comb.index)] = input + comb.damp * feedback[i];
        comb.index = (comb.index + 1) % static_cast<int> (comb.buffer.size());
        wetLeft += out * (1.0f - feedback[i]);

        auto& combR = combRight[i];
        const float outR = combR.buffer[static_cast<size_t> (combR.index)];
        combR.damp += dampCoefficient * (outR - combR.damp);
        combR.buffer[static_cast<size_t> (combR.index)] = input + combR.damp * feedback[i];
        combR.index = (combR.index + 1) % static_cast<int> (combR.buffer.size());
        wetRight += outR * (1.0f - feedback[i]);
    }

    // Schroeder allpasses in the canonical form, y = -g x + x[n-D] + g y[n-D], which
    // is unity magnitude at every frequency. The earlier form was not, and it cost
    // about half the tail at the longest decay.
    constexpr float allpassGain = 0.5f;

    for (int i = 0; i < numAllpasses; ++i)
    {
        auto& ap = allpassLeft[i];
        const float delayed = ap.buffer[static_cast<size_t> (ap.index)];
        const float out = delayed - allpassGain * wetLeft;
        ap.buffer[static_cast<size_t> (ap.index)] = wetLeft + allpassGain * out;
        ap.index = (ap.index + 1) % static_cast<int> (ap.buffer.size());
        wetLeft = out;

        auto& apR = allpassRight[i];
        const float delayedR = apR.buffer[static_cast<size_t> (apR.index)];
        const float outR = delayedR - allpassGain * wetRight;
        apR.buffer[static_cast<size_t> (apR.index)] = wetRight + allpassGain * outR;
        apR.index = (apR.index + 1) % static_cast<int> (apR.buffer.size());
        wetRight = outR;
    }

    wetLeft /= static_cast<float> (numCombs);
    wetRight /= static_cast<float> (numCombs);

    if (crossfade)
    {
        left = dryLeft * (1.0f - mixCurrent) + wetLeft * mixCurrent;
        right = dryRight * (1.0f - mixCurrent) + wetRight * mixCurrent;
    }
    else
    {
        left = dryLeft + wetLeft * sendAmount;
        right = dryRight + wetRight * sendAmount;
    }
}

} // namespace blendy
