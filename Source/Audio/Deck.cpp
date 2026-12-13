#include "Audio/Deck.h"

#include <algorithm>
#include <cmath>

namespace blendy
{

namespace
{
constexpr double minRate = 0.5;
constexpr double maxRate = 2.0;
constexpr float minGainDb = -60.0f;
constexpr float maxGainDb = 6.0f;
constexpr float maxEqDb = 12.0f;
constexpr double eqLowHz = 200.0;
constexpr double eqMidHz = 1000.0;
constexpr double eqHighHz = 4000.0;
constexpr double eqMidQ = 0.9;
constexpr int coefficientUpdateInterval = 64;
}

void Deck::prepare (double newSampleRate, int maxBlockSize)
{
    engineSampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    blockSize = std::max (1, maxBlockSize);

    stretch = makeTimeStretchEngine();
    stretch->prepare (engineSampleRate, blockSize, 2);
    stretchInput.setSize (2, blockSize * 2, false, true, true);
    stretchOutput.setSize (2, blockSize, false, true, true);

    gainSmoother.reset (engineSampleRate, 0.02);
    gainSmoother.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDb.load()));

    for (int band = 0; band < numEqBands; ++band)
    {
        eqSmoother[band].reset (engineSampleRate, 0.02);
        eqSmoother[band].setCurrentAndTargetValue (eqDb[band].load());
        for (int ch = 0; ch < 2; ++ch)
        {
            eqFilters[band][ch].reset();
            eqFilters[band][ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
                engineSampleRate, eqMidHz, eqMidQ, 1.0f);
        }
        lastCoefficientGainDb[band] = -1000.0f;
    }

    updateCoefficients (true);
}

void Deck::reset() noexcept
{
    positionSamples = 0.0;
    publishedPosition.store (0.0);
    playing.store (false);
    seekRequest.store (-1.0);
    nudgeRequest.store (0.0);

    if (stretch != nullptr)
        stretch->reset();

    for (int band = 0; band < numEqBands; ++band)
        for (int ch = 0; ch < 2; ++ch)
            eqFilters[band][ch].reset();
}

void Deck::setTrack (std::shared_ptr<const LoadedTrack> newTrack)
{
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        currentTrack = std::move (newTrack);
    }

    positionSamples = 0.0;
    seekRequest.store (-1.0);
    nudgeRequest.store (0.0);

    if (stretch != nullptr)
        stretch->reset();

    if (currentTrack != nullptr)
    {
        publishedBpm.store (currentTrack->info.bpm);
        publishedFirstBeat.store (currentTrack->info.firstBeatSeconds);
        publishedDuration.store (currentTrack->info.durationSeconds);
        publishedPosition.store (0.0);
    }
    else
    {
        publishedBpm.store (0.0);
        publishedFirstBeat.store (0.0);
        publishedDuration.store (0.0);
        publishedPosition.store (0.0);
    }
}

void Deck::eject()
{
    setPlaying (false);
    setTrack (nullptr);
}

void Deck::setPlaying (bool shouldPlay) noexcept
{
    playing.store (shouldPlay, std::memory_order_relaxed);
}

void Deck::setRate (double newRate) noexcept
{
    rate.store (juce::jlimit (minRate, maxRate, newRate), std::memory_order_relaxed);
}

void Deck::setGainDb (float db) noexcept
{
    gainDb.store (juce::jlimit (minGainDb, maxGainDb, db), std::memory_order_relaxed);
}

void Deck::setEqDb (int band, float db) noexcept
{
    if (band >= 0 && band < numEqBands)
        eqDb[band].store (juce::jlimit (-maxEqDb, maxEqDb, db), std::memory_order_relaxed);
}

float Deck::getEqDb (int band) const noexcept
{
    return (band >= 0 && band < numEqBands) ? eqDb[band].load (std::memory_order_relaxed) : 0.0f;
}

void Deck::seekSeconds (double seconds) noexcept
{
    seekRequest.store (std::max (0.0, seconds), std::memory_order_relaxed);
}

void Deck::nudgeSeconds (double delta) noexcept
{
    nudgeRequest.store (nudgeRequest.load (std::memory_order_relaxed) + delta, std::memory_order_relaxed);
}

std::shared_ptr<const Deck::LoadedTrack> Deck::getTrack() const
{
    const juce::SpinLock::ScopedLockType lock (trackLock);
    return currentTrack;
}

void Deck::updateCoefficients (bool force) noexcept
{
    for (int band = 0; band < numEqBands; ++band)
    {
        const float currentDb = eqSmoother[band].getCurrentValue();
        if (! force && std::abs (currentDb - lastCoefficientGainDb[band]) < 0.01f)
            continue;

        lastCoefficientGainDb[band] = currentDb;
        const float linear = juce::Decibels::decibelsToGain (currentDb);

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& filter = eqFilters[band][ch];

            switch (band)
            {
                case 0:
                    filter.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowShelf (
                        engineSampleRate, eqLowHz, 0.7f, linear);
                    break;
                case 1:
                    filter.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
                        engineSampleRate, eqMidHz, eqMidQ, linear);
                    break;
                default:
                    filter.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (
                        engineSampleRate, eqHighHz, 0.7f, linear);
                    break;
            }
        }
    }
}

void Deck::render (juce::AudioBuffer<float>& dest, int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    dest.clear();

    const juce::SpinLock::ScopedTryLockType lock (trackLock);
    if (! lock.isLocked())
        return;

    const auto* track = currentTrack.get();
    if (track == nullptr || track->audio == nullptr)
        return;

    const auto& source = *track->audio;
    const int sourceChannels = source.getNumChannels();
    const int sourceLength = source.getNumSamples();
    const double sourceRate = track->info.sampleRate > 0.0 ? track->info.sampleRate : engineSampleRate;
    const double sourceStep = sourceRate / engineSampleRate;   // sample-rate conversion only
    const double playbackRate = rate.load (std::memory_order_relaxed);

    const double seek = seekRequest.exchange (-1.0, std::memory_order_relaxed);
    if (seek >= 0.0)
        positionSamples = seek * sourceRate;

    const double nudge = nudgeRequest.exchange (0.0, std::memory_order_relaxed);
    if (nudge != 0.0)
        positionSamples = juce::jlimit (0.0, static_cast<double> (sourceLength - 2),
                                        positionSamples + nudge * sourceRate);

    gainSmoother.setTargetValue (juce::Decibels::decibelsToGain (gainDb.load (std::memory_order_relaxed)));

    for (int band = 0; band < numEqBands; ++band)
        eqSmoother[band].setTargetValue (eqDb[band].load (std::memory_order_relaxed));

    if (! playing.load (std::memory_order_relaxed))
    {
        gainSmoother.skip (numSamples);
        for (auto& smoother : eqSmoother)
            smoother.skip (numSamples);
        return;
    }

    if (sourceLength < 2)
        return;

    float* outL = dest.getWritePointer (0);
    float* outR = dest.getNumChannels() > 1 ? dest.getWritePointer (1) : nullptr;

    const bool needsStretch = stretch != nullptr && std::abs (playbackRate - 1.0) > 1.0e-6;

    // Reads the source at unity tempo, with sample-rate conversion only.
    auto readSource = [&] (int frames, float* left, float* right) noexcept
    {
        for (int i = 0; i < frames; ++i)
        {
            if (positionSamples >= static_cast<double> (sourceLength - 1))
            {
                playing.store (false, std::memory_order_relaxed);
                positionSamples = static_cast<double> (sourceLength - 1);
                left[i] = 0.0f;
                if (right != nullptr)
                    right[i] = 0.0f;
                continue;
            }

            const int index = static_cast<int> (positionSamples);
            const float frac = static_cast<float> (positionSamples - index);
            const float s0 = source.getSample (0, index);
            const float s1 = source.getSample (0, index + 1);
            const float l = s0 + (s1 - s0) * frac;

            float r = l;
            if (sourceChannels > 1)
            {
                const float t0 = source.getSample (1, index);
                const float t1 = source.getSample (1, index + 1);
                r = t0 + (t1 - t0) * frac;
            }

            left[i] = l;
            if (right != nullptr)
                right[i] = r;

            positionSamples += sourceStep;
        }
    };

    if (needsStretch)
    {
        const int inputFrames = juce::jmin (stretchInput.getNumSamples(),
                                           static_cast<int> (std::ceil (numSamples * playbackRate)) + 2);

        stretch->setRate (playbackRate);

        float* inL = stretchInput.getWritePointer (0);
        float* inR = stretchInput.getWritePointer (1);
        readSource (inputFrames, inL, inR);

        float* outPtrs[2] = { stretchOutput.getWritePointer (0),
                              stretchOutput.getWritePointer (1) };
        const float* inPtrs[2] = { inL, inR };

        stretch->process (inPtrs, inputFrames, outPtrs, numSamples);

        juce::FloatVectorOperations::copy (outL, outPtrs[0], numSamples);
        if (outR != nullptr)
            juce::FloatVectorOperations::copy (outR, outPtrs[1], numSamples);
    }
    else
    {
        readSource (numSamples, outL, outR);
    }

    // EQ, coefficient refresh every 64 samples, then channel gain.
    for (int i = 0; i < numSamples; ++i)
    {
        if ((i % coefficientUpdateInterval) == 0)
        {
            for (auto& smoother : eqSmoother)
                smoother.skip (coefficientUpdateInterval);
            updateCoefficients (false);
        }

        float left = outL[i];
        float right = outR != nullptr ? outR[i] : left;

        for (int band = 0; band < numEqBands; ++band)
        {
            left = eqFilters[band][0].processSample (left);
            right = eqFilters[band][1].processSample (right);
        }

        const float gain = gainSmoother.getNextValue();
        outL[i] = left * gain;
        if (outR != nullptr)
            outR[i] = right * gain;
    }

    publishedPosition.store (positionSamples / sourceRate, std::memory_order_relaxed);
}

} // namespace blendy
