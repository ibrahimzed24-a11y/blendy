#pragma once

#include "Audio/CueFeed.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>

namespace blendy
{

/**
    The second audio device: the one the headphones are plugged into.

    A DJ with an interface and a laptop has two boxes making sound, and until now Blendy
    could only ever talk to one of them. This is the callback for the second: it takes the
    cue mix out of the feed and writes it to whatever device it was opened on, and it
    counts what it did so the status line and the trail can say whether that device is
    actually being fed.

    It owns nothing but its own scratch buffer. The device manager and the feed belong to
    the window, because both outlive a device change and both have to be told when one
    happens.
*/
class CueDeviceOutput final : public juce::AudioIODeviceCallback
{
public:
    explicit CueDeviceOutput (CueFeed& feedToPull) : feed (feedToPull) {}

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    /** Frames written since the device opened, and blocks where it asked for frames the
        feed had not primed yet. Both are read by the status line; neither is touched off
        the audio thread. */
    juce::int64 framesWritten() const noexcept { return framesWrittenAtomic.load (std::memory_order_relaxed); }
    int silentBlocks() const noexcept { return silentBlocksAtomic.load (std::memory_order_relaxed); }
    double sampleRate() const noexcept { return rateAtomic.load (std::memory_order_relaxed); }

    /** Set by the window when the feed is reset, so the count starts with the device. */
    void resetCounters() noexcept
    {
        framesWrittenAtomic.store (0, std::memory_order_relaxed);
        silentBlocksAtomic.store (0, std::memory_order_relaxed);
    }

private:
    CueFeed& feed;
    juce::AudioBuffer<float> scratch;
    std::atomic<juce::int64> framesWrittenAtomic { 0 };
    std::atomic<int> silentBlocksAtomic { 0 };
    std::atomic<double> rateAtomic { 0.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CueDeviceOutput)
};

} // namespace blendy
