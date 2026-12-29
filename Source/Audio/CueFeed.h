#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>

namespace blendy
{

/**
    The cue mix on its way to a second audio device.

    Two devices are two clocks: the master device asks for 512 frames every time its
    hardware is ready, and the cue device does the same on its own schedule, at a rate
    that is never exactly the same. Feeding one straight into the other therefore drifts
    apart, slowly at first and then completely, so the cue mix travels through a ring
    buffer and the reader corrects its own rate from how full that buffer is.

    The correction is a rate on the read pointer, in the range 1 +/- 0.005: a reader that
    is ahead of the writer is slowed down, one that is behind is sped up, and the result is
    a cue feed that stays aligned for hours instead of seconds. The read is linear between
    samples, which at these corrections is inaudible; it is not a resampler and it is not
    asked to be one.

    Nothing here allocates or locks on the audio thread: the buffer is sized once, the
    indices are atomics, and both push and pull are single-producer single-consumer.
*/
class CueFeed
{
public:
    /** Two seconds at 48 kHz is far more than the drift correction ever needs; it is the
        runway for a device that stops asking for a moment, not the working depth. */
    static constexpr int capacityFrames = 96000;

    CueFeed();

    /** Called before the first push: the sample rate of the master device, and the rate the
        cue device reports for itself, so the correction starts from the right place. */
    void prepare (double masterRate, double cueRate) noexcept;

    /** The audio thread of the master device hands the cue mix over here. */
    void push (const float* left, const float* right, int numFrames) noexcept;

    /** The audio thread of the cue device takes it back out. Frames it cannot fill are
        written as silence and counted, so a starved cue device reads as an underrun rather
        than as a fault in the mix. */
    void pull (float* left, float* right, int numFrames) noexcept;

    /** How far the reader has been moved from its nominal rate, as a ratio: 1.0 means the
        two clocks agree, 0.9985 means the reader has been slowed to keep up. */
    double correction() const noexcept { return correctionAtomic.load (std::memory_order_relaxed); }

    /** How full the buffer is, in frames. The proof watches this stay bounded. */
    int fillFrames() const noexcept;

    /** Frames the cue device asked for and did not get, and frames the master pushed into a
        full buffer. Both should be zero over any run. */
    int underrunFrames() const noexcept { return underrunsAtomic.load (std::memory_order_relaxed); }

    /** Whether the feed has primed: before this the reader is waiting for the buffer to
        reach its working depth, and the silence it writes is the wait, not a fault. */
    bool hasStarted() const noexcept { return startedAtomic.load (std::memory_order_relaxed); }
    int overrunFrames() const noexcept { return overrunsAtomic.load (std::memory_order_relaxed); }

    /** What the correction is aiming at: the buffer level the reader steers towards. */
    int targetFillFrames() const noexcept { return capacityFrames / 4; }

private:
    std::array<std::array<float, capacityFrames>, 2> ring {};
    std::atomic<int> writeIndex { 0 };
    std::atomic<int> readIndex { 0 };
    std::atomic<double> correctionAtomic { 1.0 };
    std::atomic<int> underrunsAtomic { 0 };
    std::atomic<int> overrunsAtomic { 0 };
    std::atomic<bool> startedAtomic { false };

    double masterRateHz = 48000.0;
    double cueRateHz = 48000.0;
    double readPosition = 0.0;      // in ring frames, fractional so the rate can be a ratio
    bool started = false;
};

} // namespace blendy
