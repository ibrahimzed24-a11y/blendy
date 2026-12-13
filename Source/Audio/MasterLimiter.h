#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <vector>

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
    MasterLimiter() = default;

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

    /** Samples the final clamp had to catch, i.e. what the attack missed. There is
        no look-ahead, so the ceiling is kept by the clamp rather than by a delay. */
    int getClampedSamples() const noexcept { return clampedSamples.load (std::memory_order_relaxed); }

    /** The largest amount the clamp had to catch, in dB above the ceiling. */
    float getMaxOvershootDb() const noexcept { return maxOvershootDb.load (std::memory_order_relaxed); }
    void resetClampedSamples() noexcept { clampedSamples.store (0, std::memory_order_relaxed); }

    static constexpr float ceilingDb = -0.3f;

    /** The look-ahead, in seconds: the gain is worked out from the signal that is
        about to arrive, so the ceiling is kept without clamping. It costs exactly
        this much latency on the master path. */
    static constexpr double lookaheadSeconds = 0.0015;
    int getLookaheadSamples() const noexcept { return lookaheadSamples; }

private:
    std::atomic<bool> enabled { true };
    std::atomic<float> reductionDb { 0.0f };
    std::atomic<float> peakReductionDb { 0.0f };
    std::atomic<int> clampedSamples { 0 };
    std::atomic<float> maxOvershootDb { 0.0f };

    double sampleRate = 48000.0;
    float attackCoefficient = 0.0f;
    float releaseCoefficient = 0.0f;
    float envelopeDecay = 0.0f;
    int lookaheadSamples = 0;
    int writeIndex = 0;
    std::vector<std::vector<float>> delayLine;
    float gain = 1.0f;
    float envelope = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterLimiter)
};

} // namespace blendy
