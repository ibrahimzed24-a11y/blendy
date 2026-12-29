#include "Audio/CueDeviceOutput.h"

namespace blendy
{

void CueDeviceOutput::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    if (device == nullptr)
        return;

    // Sized for the largest block this device says it will ask for. Nothing here
    // allocates in the callback: a malloc on the audio thread is a dropout, and this
    // thread is the one the headphones are listening to.
    const int block = juce::jmax (64, device->getCurrentBufferSizeSamples());
    scratch.setSize (2, block, false, true, false);
    scratch.clear();

    rateAtomic.store (device->getCurrentSampleRate(), std::memory_order_relaxed);
    resetCounters();
}

void CueDeviceOutput::audioDeviceStopped()
{
    scratch.setSize (0, 0);
}

void CueDeviceOutput::audioDeviceIOCallbackWithContext (const float* const*,
                                                        int,
                                                        float* const* outputChannelData,
                                                        int numOutputChannels,
                                                        int numSamples,
                                                        const juce::AudioIODeviceCallbackContext&)
{
    if (outputChannelData == nullptr || numOutputChannels <= 0 || numSamples <= 0)
        return;

    const int capacity = scratch.getNumSamples();

    if (capacity <= 0)
    {
        for (int ch = 0; ch < numOutputChannels; ++ch)
            if (outputChannelData[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

        return;
    }

    for (int done = 0; done < numSamples; done += capacity)
    {
        const int chunk = juce::jmin (capacity, numSamples - done);

        feed.pull (scratch.getWritePointer (0), scratch.getWritePointer (1), chunk);

        if (! feed.hasStarted())
            silentBlocksAtomic.fetch_add (1, std::memory_order_relaxed);

        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            if (outputChannelData[ch] == nullptr)
                continue;

            // A mono cue device still gets the cue: the two channels summed, not one of
            // them, because a cue mix panned to one side would otherwise disappear.
            if (numOutputChannels == 1)
            {
                const float* left = scratch.getReadPointer (0);
                const float* right = scratch.getReadPointer (1);
                float* out = outputChannelData[ch] + done;

                for (int i = 0; i < chunk; ++i)
                    out[i] = 0.5f * (left[i] + right[i]);
            }
            else
            {
                juce::FloatVectorOperations::copy (outputChannelData[ch] + done,
                                                   scratch.getReadPointer (juce::jmin (ch, 1)),
                                                   chunk);
            }
        }

        framesWrittenAtomic.fetch_add (chunk, std::memory_order_relaxed);
    }
}

} // namespace blendy
