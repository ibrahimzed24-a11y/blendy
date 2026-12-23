#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include "Audio/DeckFilter.h"
#include <juce_dsp/juce_dsp.h>

#include <array>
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

        // The same buckets split into three bands, so the waveform can show where
        // the energy actually is instead of one flat colour.
        std::vector<float> bandLow;
        std::vector<float> bandMid;
        std::vector<float> bandHigh;
    };

    static constexpr int numEqBands = 3;   // 0 = low shelf, 1 = mid peak, 2 = high shelf
    static constexpr int numPeaks = 16384;   // fine enough for a zoomed window

    Deck() = default;

    void prepare (double newSampleRate, int maxBlockSize);
    void reset() noexcept;

    void setTrack (std::shared_ptr<const LoadedTrack> newTrack);
    void eject();

    void setPlaying (bool shouldPlay) noexcept;
    void setRate (double newRate) noexcept;
    void setGainDb (float db) noexcept;

    /** Trim in front of the EQ, so a quiet file can be lifted without moving the
        channel fader. */
    void setTrimDb (float db) noexcept;
    float getTrimDb() const noexcept { return trimDb.load (std::memory_order_relaxed); }

    /** Peak of this block's output, for the deck meter. */
    float getPeakLevel() const noexcept { return publishedPeak.load (std::memory_order_relaxed); }
    void setEqDb (int band, float db) noexcept;

    /** The performance filter: -1 low-pass, 0 bypass, +1 high-pass. */
    void setFilterAmount (float bipolar) noexcept;
    float getFilterAmount() const noexcept { return filterAmount.load (std::memory_order_relaxed); }
    void seekSeconds (double seconds) noexcept;
    void nudgeSeconds (double delta) noexcept;

    /** Jog wheel. While scrubbing the read position follows the wheel instead of the rate. */
    void setScrubbing (bool shouldScrub) noexcept;
    void scrubBy (double seconds) noexcept;
    bool isScrubbing() const noexcept { return scrubbing.load (std::memory_order_relaxed); }

    /** Loop region in seconds; inactive loop leaves playback linear. */
    void setLoop (bool active, double startSeconds, double endSeconds) noexcept;
    bool isLoopActive() const noexcept { return loopActive.load (std::memory_order_relaxed); }
    double getLoopStart() const noexcept { return loopStart.load (std::memory_order_relaxed); }
    double getLoopEnd() const noexcept { return loopEnd.load (std::memory_order_relaxed); }

    static constexpr int numCuePoints = 8;
    void setCuePoint (int index, double seconds) noexcept;
    double getCuePoint (int index) const noexcept;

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

    /** Which beat of the bar is the downbeat, 0-3. The analyser's answer, moved by
        hand when it read the wrong one. */
    int getBarPhaseBeats() const noexcept { return publishedBarPhase.load (std::memory_order_relaxed); }
    void setBarPhaseBeats (int beats) noexcept
    {
        publishedBarPhase.store (juce::jlimit (0, 3, beats), std::memory_order_relaxed);
    }

    /** The time of the track's first downbeat: the first beat plus the bar phase. */
    double getFirstDownbeatSeconds() const noexcept
    {
        const double bpm = getBpm();
        if (bpm <= 0.0)
            return getFirstBeatSeconds();
        return getFirstBeatSeconds() + getBarPhaseBeats() * 60.0 / bpm;
    }

    /** Moves the beat grid: the first beat the analyser found, plus whatever the hand
        has added. The loop, the waveform and the queue all read the grid from here. */
    void setFirstBeatSeconds (double seconds) noexcept
    {
        publishedFirstBeat.store (std::max (0.0, seconds), std::memory_order_relaxed);
    }
    double getDurationSeconds() const noexcept { return publishedDuration.load (std::memory_order_relaxed); }
    bool hasTrack() const noexcept { return publishedDuration.load (std::memory_order_relaxed) > 0.0; }

    /** Message thread only. */
    std::shared_ptr<const LoadedTrack> getTrack() const;
    void clearKeepAlive();

private:
    void updateCoefficients (bool force) noexcept;

public:
    /** The deck's EQ biquads, written into a coefficient array that already exists. The
        make* functions in juce::dsp::IIR return a new reference-counted object on every
        call, and the audio callback called them every sixty-four samples while a knob
        moved, which is an allocation on the audio thread. These write the same numbers in
        place, taken line for line from the vendored JUCE 8.0.4 source. Public so the
        harness can check them against JUCE's own makers, coefficient for coefficient. */
    static void writeLowShelfCoefficients (juce::dsp::IIR::Coefficients<float>& target,
                                           double sampleRate, double frequency,
                                           double q, double gain) noexcept;
    static void writePeakCoefficients (juce::dsp::IIR::Coefficients<float>& target,
                                       double sampleRate, double frequency,
                                       double q, double gain) noexcept;
    static void writeHighShelfCoefficients (juce::dsp::IIR::Coefficients<float>& target,
                                            double sampleRate, double frequency,
                                            double q, double gain) noexcept;

private:

    double engineSampleRate = 48000.0;
    int blockSize = 256;

    // Lock-free handover: the loader publishes a raw pointer and keeps the owning
    // shared_ptr alive here; the audio thread only ever does one atomic load.
    std::atomic<const LoadedTrack*> liveTrack { nullptr };
    std::vector<std::shared_ptr<const LoadedTrack>> keepAlive;

    std::atomic<bool> playing { false };
    std::atomic<double> rate { 1.0 };
    std::atomic<float> gainDb { 0.0f };
    std::atomic<float> trimDb { 0.0f };
    std::atomic<float> publishedPeak { 0.0f };
    std::atomic<float> eqDb[numEqBands] { { 0.0f }, { 0.0f }, { 0.0f } };
    std::atomic<float> filterAmount { 0.0f };
    DeckFilter filter;
    std::atomic<double> publishedPosition { 0.0 };
    std::atomic<double> publishedBpm { 0.0 };
    std::atomic<double> publishedFirstBeat { 0.0 };
    std::atomic<int> publishedBarPhase { 0 };
    std::atomic<double> publishedDuration { 0.0 };
    std::atomic<double> seekRequest { -1.0 };
    std::atomic<double> nudgeRequest { 0.0 };
    std::atomic<bool> scrubbing { false };
    std::atomic<double> scrubAccumulator { 0.0 };
    std::atomic<bool> loopActive { false };
    std::atomic<double> loopStart { 0.0 };
    std::atomic<double> loopEnd { 0.0 };
    std::atomic<double> cuePoints[numCuePoints];

    double positionSamples = 0.0;

    std::unique_ptr<TimeStretchEngine> stretch;
    juce::AudioBuffer<float> stretchInput;

    // The fraction of an input frame the stretch reader owes the source after the
    // last block, so the long-run pull is exactly rate x the output frames.
    double stretchPullRemainder = 0.0;
    juce::AudioBuffer<float> stretchOutput;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gainSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> trimSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> eqSmoother[numEqBands];
    juce::dsp::IIR::Filter<float> eqFilters[numEqBands][2];
    float lastCoefficientGainDb[numEqBands] { -1000.0f, -1000.0f, -1000.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Deck)
};

} // namespace blendy
