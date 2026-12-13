#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>

namespace blendy
{

/**
    A master limiter that keeps the output and the recording under the ceiling.

    Gain reduction is driven by the peak of both channels, with a fast attack and
    a slow release, and the result is clamped to the ceiling, so the ceiling is a
    guarantee rather than an average. It runs on the summed master, which is the
    buffer both the device and the recorder read.
*/
class MasterLimiter
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;

    void setEnabled (bool on) noexcept { enabled.store (on, std::memory_order_relaxed); }
    bool isEnabled() const noexcept { return enabled.load (std::memory_order_relaxed); }

    /** Processes in place. */
    void process (juce::AudioBuffer<float>& buffer, int numSamples) noexcept;

    /** How much it is pulling down right now, in dB (0 = not working). */
    float getGainReductionDb() const noexcept { return reductionDb.load (std::memory_order_relaxed); }

    /** The most it has pulled down since the last reset, in dB. */
    float getPeakReductionDb() const noexcept { return peakReductionDb.load (std::memory_order_relaxed); }
    void resetPeakReduction() noexcept { peakReductionDb.store (0.0f, std::memory_order_relaxed); }

    static constexpr float ceilingDb = -0.3f;

private:
    std::atomic<bool> enabled { true };
    std::atomic<float> reductionDb { 0.0f };
    std::atomic<float> peakReductionDb { 0.0f };

    double sampleRate = 48000.0;
    float attackCoefficient = 0.0f;
    float releaseCoefficient = 0.0f;
    float gain = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterLimiter)
};

} // namespace blendy
