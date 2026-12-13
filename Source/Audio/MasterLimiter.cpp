#include "Audio/MasterLimiter.h"

#include <algorithm>
#include <cmath>

namespace blendy
{

void MasterLimiter::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;

    // 0.2 ms attack, 120 ms release: fast enough to catch a kick, slow enough not
    // to pump on a bass line. The look-ahead means the attack has already done its
    // work by the time the peak reaches the output.
    attackCoefficient = static_cast<float> (1.0 - std::exp (-1.0 / (0.0002 * sampleRate)));
    releaseCoefficient = static_cast<float> (1.0 - std::exp (-1.0 / (0.120 * sampleRate)));

    // The detector holds its peak for 50 ms, so the gain does not creep back up
    // between the cycles of a bass line.
    envelopeDecay = static_cast<float> (std::exp (-1.0 / (0.050 * sampleRate)));

    lookaheadSamples = juce::jmax (1, static_cast<int> (std::round (lookaheadSeconds * sampleRate)));
    delayLine.assign (2, std::vector<float> (static_cast<size_t> (lookaheadSamples), 0.0f));

    reset();
}

void MasterLimiter::reset() noexcept
{
    gain = 1.0f;
    envelope = 0.0f;
    writeIndex = 0;

    for (auto& channel : delayLine)
        std::fill (channel.begin(), channel.end(), 0.0f);

    reductionDb.store (0.0f, std::memory_order_relaxed);
    peakReductionDb.store (0.0f, std::memory_order_relaxed);
    clampedSamples.store (0, std::memory_order_relaxed);
    maxOvershootDb.store (0.0f, std::memory_order_relaxed);
}

void MasterLimiter::process (juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    if (! isEnabled() || numSamples <= 0 || buffer.getNumChannels() <= 0)
        return;

    // A limiter asked to work before prepare() would index an empty delay line.
    if (lookaheadSamples <= 0 || delayLine.empty()
        || delayLine[0].size() != static_cast<size_t> (lookaheadSamples))
        prepare (sampleRate);

    if (delayLine.empty())
        return;

    const float ceiling = juce::Decibels::decibelsToGain (ceilingDb);
    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);

    float smallestGain = 1.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        float peak = 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
            peak = juce::jmax (peak, std::abs (buffer.getReadPointer (ch)[i]));

        envelope = juce::jmax (peak, envelope * envelopeDecay);

        const float desired = envelope > ceiling ? ceiling / envelope : 1.0f;

        gain += (desired - gain) * (desired < gain ? attackCoefficient : releaseCoefficient);
        gain = juce::jmin (gain, 1.0f);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);

            // The sample leaving the delay line was read before the peak that is
            // driving the gain now, so the gain is already down when it arrives.
            auto& line = delayLine[static_cast<size_t> (ch)];
            const float delayed = line[static_cast<size_t> (writeIndex)];
            line[static_cast<size_t> (writeIndex)] = data[i];

            const float limited = delayed * gain;

            // A hair of slack, so float rounding on the exact ceiling does not
            // read as a clamp.
            if (std::abs (limited) > ceiling * 1.0001f)
            {
                clampedSamples.fetch_add (1, std::memory_order_relaxed);

                const float overshoot = juce::Decibels::gainToDecibels (std::abs (limited) / ceiling, 0.0f);

                if (overshoot > maxOvershootDb.load (std::memory_order_relaxed))
                    maxOvershootDb.store (overshoot, std::memory_order_relaxed);
            }

            data[i] = juce::jlimit (-ceiling, ceiling, limited);
        }

        smallestGain = juce::jmin (smallestGain, gain);

        if (++writeIndex >= lookaheadSamples)
            writeIndex = 0;
    }

    const float reduction = juce::Decibels::gainToDecibels (smallestGain, -60.0f);
    reductionDb.store (reduction, std::memory_order_relaxed);

    const float previousPeak = peakReductionDb.load (std::memory_order_relaxed);

    if (reduction < previousPeak)
        peakReductionDb.store (reduction, std::memory_order_relaxed);
}

} // namespace blendy
