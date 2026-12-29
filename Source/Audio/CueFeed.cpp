#include "Audio/CueFeed.h"

#include <algorithm>
#include <cmath>

namespace blendy
{

CueFeed::CueFeed() = default;

void CueFeed::prepare (double masterRate, double cueRate) noexcept
{
    masterRateHz = masterRate > 0.0 ? masterRate : 48000.0;
    cueRateHz = cueRate > 0.0 ? cueRate : masterRateHz;

    writeIndex.store (0, std::memory_order_relaxed);
    readIndex.store (0, std::memory_order_relaxed);
    correctionAtomic.store (1.0, std::memory_order_relaxed);
    underrunsAtomic.store (0, std::memory_order_relaxed);
    overrunsAtomic.store (0, std::memory_order_relaxed);
    readPosition = 0.0;
    started = false;
    startedAtomic.store (false, std::memory_order_relaxed);
}

int CueFeed::fillFrames() const noexcept
{
    const int write = writeIndex.load (std::memory_order_acquire);
    const int read = readIndex.load (std::memory_order_acquire);

    return write - read;
}

void CueFeed::push (const float* left, const float* right, int numFrames) noexcept
{
    if (left == nullptr || right == nullptr || numFrames <= 0)
        return;

    int write = writeIndex.load (std::memory_order_relaxed);
    const int read = readIndex.load (std::memory_order_acquire);
    const int space = capacityFrames - (write - read);

    if (numFrames > space)
    {
        // The cue device has stopped asking for frames. Drop the oldest rather than the
        // newest: the cue has to stay with what the master is playing now.
        overrunsAtomic.fetch_add (numFrames - space, std::memory_order_relaxed);
        numFrames = space;
    }

    for (int i = 0; i < numFrames; ++i)
    {
        const int slot = (write + i) % capacityFrames;
        ring[0][static_cast<size_t> (slot)] = left[i];
        ring[1][static_cast<size_t> (slot)] = right[i];
    }

    writeIndex.store (write + numFrames, std::memory_order_release);
}

void CueFeed::pull (float* left, float* right, int numFrames) noexcept
{
    if (left == nullptr || right == nullptr || numFrames <= 0)
        return;

    int read = readIndex.load (std::memory_order_relaxed);
    const int write = writeIndex.load (std::memory_order_acquire);
    const int available = write - read;

    // The reader keeps a fractional position so the rate can be a ratio rather than a
    // count of whole frames. It is snapped to the write index the first time it runs, so a
    // cue device that starts before the master has pushed anything waits instead of
    // reading stale ring content.
    if (! started)
    {
        if (available < targetFillFrames())
        {
            for (int i = 0; i < numFrames; ++i)
            {
                left[i] = 0.0f;
                right[i] = 0.0f;
            }

            // Priming: the reader waits for the buffer to reach its working depth. This
            // silence is the wait, not a starved feed, so it is not counted.
            return;
        }

        readPosition = static_cast<double> (read);
        started = true;
        startedAtomic.store (true, std::memory_order_relaxed);
    }

    // The correction: how far the buffer is from its target, as a fraction of the target,
    // scaled into the small range the read rate is allowed to move. A buffer that is too
    // full means the reader is behind, so it is sped up.
    const double fill = static_cast<double> (available);
    const double target = static_cast<double> (targetFillFrames());
    const double error = (fill - target) / juce::jmax (1.0, target);

    // The master and cue rates are also folded in: two devices that report different rates
    // need the reader to run at the ratio between them before any correction at all.
    const double nominal = cueRateHz > 0.0 ? masterRateHz / cueRateHz : 1.0;
    const double correction = juce::jlimit (0.995, 1.005, nominal * (1.0 + error * 0.02));

    correctionAtomic.store (correction, std::memory_order_relaxed);

    for (int i = 0; i < numFrames; ++i)
    {
        const double position = readPosition + correction * i;
        const int floorIndex = static_cast<int> (std::floor (position));
        const double fraction = position - floorIndex;

        if (floorIndex < read || floorIndex >= write)
        {
            left[i] = 0.0f;
            right[i] = 0.0f;
            underrunsAtomic.fetch_add (1, std::memory_order_relaxed);
            continue;
        }

        const int slot = floorIndex % capacityFrames;
        const int nextSlot = (floorIndex + 1) % capacityFrames;

        for (int channel = 0; channel < 2; ++channel)
        {
            const float a = ring[static_cast<size_t> (channel)][static_cast<size_t> (slot)];
            const float b = ring[static_cast<size_t> (channel)][static_cast<size_t> (nextSlot)];
            const float sample = static_cast<float> (a + (b - a) * fraction);

            if (channel == 0)
                left[i] = sample;
            else
                right[i] = sample;
        }
    }

    readPosition += correction * numFrames;
    read = static_cast<int> (std::floor (readPosition));

    // Never let the read pass the write: a cue device that asks for more than the master
    // has produced waits at the write index rather than reading into the future.
    if (read > write)
        read = write;

    readIndex.store (read, std::memory_order_release);
}

} // namespace blendy
