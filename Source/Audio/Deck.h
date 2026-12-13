#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <memory>
#include <vector>

#include "Audio/TimeStretchEngine.h"
#include "Model/TrackInfo.h"

namespace blendy
{

/**
    One deck: a decoded track, a fractional read position, a playback rate,
    three EQ bands and a channel gain.

    The audio thread owns the read position and the filters. Everything the UI
    or the load thread writes crosses over as an atomic value, except the track
    itself, which is swapped under a spin lock the audio thread only tries.
*/
class Deck
{
public:
    struct LoadedTrack
    {
        std::shared_ptr<juce::AudioBuffer<float>> audio;
        TrackInfo info;
        std::vector<float> peaksMin;
        std::vector<float> peaksMax;
    };

    static constexpr int numEqBands = 3;   // 0 = low shelf, 1 = mid peak, 2 = high shelf
    static constexpr int numPeaks = 1024;

    Deck() = default;

    void prepare (double newSampleRate, int maxBlockSize);
    void reset() noexcept;

    void setTrack (std::shared_ptr<const LoadedTrack> newTrack);
    void eject();

    void setPlaying (bool shouldPlay) noexcept;
    void setRate (double newRate) noexcept;
    void setGainDb (float db) noexcept;
    void setEqDb (int band, float db) noexcept;
    void seekSeconds (double seconds) noexcept;
    void nudgeSeconds (double delta) noexcept;

    /** Renders into dest (stereo, already cleared) and applies EQ and channel gain. */
    void render (juce::AudioBuffer<float>& dest, int numSamples) noexcept;

    bool isPlaying() const noexcept { return playing.load (std::memory_order_relaxed); }
    double getPositionSeconds() const noexcept { return publishedPosition.load (std::memory_order_relaxed); }
    double getRate() const noexcept { return rate.load (std::memory_order_relaxed); }
    float getGainDb() const noexcept { return gainDb.load (std::memory_order_relaxed); }
    float getEqDb (int band) const noexcept;
    double getSampleRate() const noexcept { return engineSampleRate; }
    double getBpm() const noexcept { return publishedBpm.load (std::memory_order_relaxed); }
    double getFirstBeatSeconds() const noexcept { return publishedFirstBeat.load (std::memory_order_relaxed); }
    double getDurationSeconds() const noexcept { return publishedDuration.load (std::memory_order_relaxed); }
    bool hasTrack() const noexcept { return publishedDuration.load (std::memory_order_relaxed) > 0.0; }

    /** Message thread only. */
    std::shared_ptr<const LoadedTrack> getTrack() const;
    void clearKeepAlive();

private:
    void updateCoefficients (bool force) noexcept;

    double engineSampleRate = 48000.0;
    int blockSize = 256;

    // Lock-free handover: the loader publishes a raw pointer and keeps the owning
    // shared_ptr alive here; the audio thread only ever does one atomic load.
    std::atomic<const LoadedTrack*> liveTrack { nullptr };
    std::vector<std::shared_ptr<const LoadedTrack>> keepAlive;

    std::atomic<bool> playing { false };
    std::atomic<double> rate { 1.0 };
    std::atomic<float> gainDb { 0.0f };
    std::atomic<float> eqDb[numEqBands] { { 0.0f }, { 0.0f }, { 0.0f } };
    std::atomic<double> publishedPosition { 0.0 };
    std::atomic<double> publishedBpm { 0.0 };
    std::atomic<double> publishedFirstBeat { 0.0 };
    std::atomic<double> publishedDuration { 0.0 };
    std::atomic<double> seekRequest { -1.0 };
    std::atomic<double> nudgeRequest { 0.0 };

    double positionSamples = 0.0;

    std::unique_ptr<TimeStretchEngine> stretch;
    juce::AudioBuffer<float> stretchInput;
    juce::AudioBuffer<float> stretchOutput;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gainSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> eqSmoother[numEqBands];
    juce::dsp::IIR::Filter<float> eqFilters[numEqBands][2];
    float lastCoefficientGainDb[numEqBands] { -1000.0f, -1000.0f, -1000.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Deck)
};

} // namespace blendy
