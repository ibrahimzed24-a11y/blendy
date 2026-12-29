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
constexpr float maxTrimDb = 12.0f;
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

    for (auto& cue : cuePoints)
        cue.store (-1.0, std::memory_order_relaxed);

    gainSmoother.reset (engineSampleRate, 0.02);
    gainSmoother.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDb.load()));
    trimSmoother.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (trimDb.load()));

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

    filter.prepare (engineSampleRate);
    filter.reset();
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

    stretchPullRemainder = 0.0;

    for (int band = 0; band < numEqBands; ++band)
        for (int ch = 0; ch < 2; ++ch)
            eqFilters[band][ch].reset();
}

void Deck::setTrack (std::shared_ptr<const LoadedTrack> newTrack)
{
    if (newTrack != nullptr)
    {
        keepAlive.push_back (newTrack);

        // Only the tracks the audio thread might still be inside are kept: the one it
        // is playing and the one it was playing a block ago. Keeping every track ever
        // loaded leaked nine megabytes a load, which a ten minute set turned into two
        // hundred.
        while (keepAlive.size() > 3)
            keepAlive.erase (keepAlive.begin());
    }

    liveTrack.store (newTrack.get(), std::memory_order_release);

    positionSamples = 0.0;
    seekRequest.store (-1.0);
    nudgeRequest.store (0.0);

    if (stretch != nullptr)
        stretch->reset();

    stretchPullRemainder = 0.0;

    filter.reset();

    if (newTrack != nullptr)
    {
        publishedBpm.store (newTrack->info.bpm);
        publishedFirstBeat.store (newTrack->info.firstBeatSeconds);
        publishedBarPhase.store (juce::jlimit (0, 3, newTrack->info.barPhaseBeats));
        publishedDuration.store (newTrack->info.durationSeconds);
        publishedPosition.store (0.0);
    }
    else
    {
        publishedBpm.store (0.0);
        publishedFirstBeat.store (0.0);
        publishedBarPhase.store (0);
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

void Deck::setTrimDb (float db) noexcept
{
    trimDb.store (juce::jlimit (-maxTrimDb, maxTrimDb, db), std::memory_order_relaxed);
}

void Deck::setGainDb (float db) noexcept
{
    gainDb.store (juce::jlimit (minGainDb, maxGainDb, db), std::memory_order_relaxed);
}

void Deck::setFilterAmount (float bipolar) noexcept
{
    filterAmount.store (juce::jlimit (-DeckFilter::maxAmount, DeckFilter::maxAmount, bipolar),
                        std::memory_order_relaxed);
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

void Deck::setScrubbing (bool shouldScrub) noexcept
{
    scrubbing.store (shouldScrub, std::memory_order_relaxed);
    if (! shouldScrub)
        scrubAccumulator.store (0.0, std::memory_order_relaxed);
}

void Deck::scrubBy (double seconds) noexcept
{
    scrubAccumulator.store (scrubAccumulator.load (std::memory_order_relaxed) + seconds,
                            std::memory_order_relaxed);
}

void Deck::setLoop (bool active, double startSeconds, double endSeconds) noexcept
{
    loopStart.store (std::max (0.0, startSeconds), std::memory_order_relaxed);
    loopEnd.store (std::max (startSeconds + 0.05, endSeconds), std::memory_order_relaxed);
    loopActive.store (active, std::memory_order_relaxed);
}

void Deck::setCuePoint (int index, double seconds) noexcept
{
    if (index >= 0 && index < numCuePoints)
        cuePoints[index].store (seconds, std::memory_order_relaxed);
}

double Deck::getCuePoint (int index) const noexcept
{
    return (index >= 0 && index < numCuePoints) ? cuePoints[index].load (std::memory_order_relaxed) : -1.0;
}

std::shared_ptr<const Deck::LoadedTrack> Deck::getTrack() const
{
    // The live pointer, not the last thing the deck ever held: after an eject the deck
    // holds nothing, and anything that asks it whether a track is loaded has to hear
    // that. keepAlive only keeps the audio thread's tracks alive.
    if (liveTrack.load (std::memory_order_acquire) == nullptr)
        return nullptr;

    return keepAlive.empty() ? nullptr : keepAlive.back();
}

void Deck::clearKeepAlive()
{
    keepAlive.clear();
}


namespace
{
// The five numbers an IIR::Coefficients holds, normalised by a0 the way JUCE normalises
// them when it builds one from the six-value array its makers return.
inline void writeBiquad (juce::dsp::IIR::Coefficients<float>& target,
                         double b0, double b1, double b2,
                         double a0, double a1, double a2) noexcept
{
    auto& c = target.coefficients;

    if (c.size() != 5 || std::abs (a0) < 1.0e-12)
        return;

    const double scale = 1.0 / a0;
    c.setUnchecked (0, static_cast<float> (b0 * scale));
    c.setUnchecked (1, static_cast<float> (b1 * scale));
    c.setUnchecked (2, static_cast<float> (b2 * scale));
    c.setUnchecked (3, static_cast<float> (a1 * scale));
    c.setUnchecked (4, static_cast<float> (a2 * scale));
}

// JUCE's own shelf gain: the square root of the linear gain, with its floor.
inline double shelfGain (double gain) noexcept
{
    return std::sqrt (juce::Decibels::gainWithLowerBound (gain, -300.0));
}
}

void Deck::writeLowShelfCoefficients (juce::dsp::IIR::Coefficients<float>& target,
                                      double sampleRate, double frequency,
                                      double q, double gain) noexcept
{
    const double A = shelfGain (gain);
    const double aminus1 = A - 1.0;
    const double aplus1 = A + 1.0;
    const double omega = 2.0 * juce::MathConstants<double>::pi * juce::jmax (frequency, 2.0) / sampleRate;
    const double coso = std::cos (omega);
    const double beta = std::sin (omega) * std::sqrt (A) / q;
    const double aminus1TimesCoso = aminus1 * coso;

    writeBiquad (target,
                 A * (aplus1 - aminus1TimesCoso + beta),
                 A * 2.0 * (aminus1 - aplus1 * coso),
                 A * (aplus1 - aminus1TimesCoso - beta),
                 aplus1 + aminus1TimesCoso + beta,
                 -2.0 * (aminus1 + aplus1 * coso),
                 aplus1 + aminus1TimesCoso - beta);
}

void Deck::writeHighShelfCoefficients (juce::dsp::IIR::Coefficients<float>& target,
                                       double sampleRate, double frequency,
                                       double q, double gain) noexcept
{
    const double A = shelfGain (gain);
    const double aminus1 = A - 1.0;
    const double aplus1 = A + 1.0;
    const double omega = 2.0 * juce::MathConstants<double>::pi * juce::jmax (frequency, 2.0) / sampleRate;
    const double coso = std::cos (omega);
    const double beta = std::sin (omega) * std::sqrt (A) / q;
    const double aminus1TimesCoso = aminus1 * coso;

    writeBiquad (target,
                 A * (aplus1 + aminus1TimesCoso + beta),
                 A * -2.0 * (aminus1 + aplus1 * coso),
                 A * (aplus1 + aminus1TimesCoso - beta),
                 aplus1 - aminus1TimesCoso + beta,
                 2.0 * (aminus1 - aplus1 * coso),
                 aplus1 - aminus1TimesCoso - beta);
}

void Deck::writePeakCoefficients (juce::dsp::IIR::Coefficients<float>& target,
                                  double sampleRate, double frequency,
                                  double q, double gain) noexcept
{
    const double A = shelfGain (gain);
    const double omega = 2.0 * juce::MathConstants<double>::pi * juce::jmax (frequency, 2.0) / sampleRate;
    const double alpha = std::sin (omega) / (q * 2.0);
    const double c2 = -2.0 * std::cos (omega);

    writeBiquad (target,
                 1.0 + alpha * A,
                 c2,
                 1.0 - alpha * A,
                 1.0 + alpha / A,
                 c2,
                 1.0 - alpha / A);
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

            // Written in place: the coefficient object was created in prepare and is never
            // replaced, so a knob moving costs no allocation on the audio thread.
            switch (band)
            {
                case 0:
                    writeLowShelfCoefficients (*filter.coefficients, engineSampleRate, eqLowHz, 0.7, linear);
                    break;
                case 1:
                    writePeakCoefficients (*filter.coefficients, engineSampleRate, eqMidHz, eqMidQ, linear);
                    break;
                default:
                    writeHighShelfCoefficients (*filter.coefficients, engineSampleRate, eqHighHz, 0.7, linear);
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

    const auto* track = liveTrack.load (std::memory_order_acquire);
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

    const bool isScrubbing = scrubbing.load (std::memory_order_relaxed);
    const double scrubDelta = scrubAccumulator.exchange (0.0, std::memory_order_relaxed);

    const double nudge = nudgeRequest.exchange (0.0, std::memory_order_relaxed);
    if (nudge != 0.0)
        positionSamples = juce::jlimit (0.0, static_cast<double> (sourceLength - 2),
                                        positionSamples + nudge * sourceRate);

    gainSmoother.setTargetValue (juce::Decibels::decibelsToGain (gainDb.load (std::memory_order_relaxed)));
    trimSmoother.setTargetValue (juce::Decibels::decibelsToGain (trimDb.load (std::memory_order_relaxed)));

    for (int band = 0; band < numEqBands; ++band)
        eqSmoother[band].setTargetValue (eqDb[band].load (std::memory_order_relaxed));

    filter.setAmount (filterAmount.load (std::memory_order_relaxed));

    if (! playing.load (std::memory_order_relaxed) && ! isScrubbing)
    {
        gainSmoother.skip (numSamples);
        trimSmoother.skip (numSamples);
        for (auto& smoother : eqSmoother)
            smoother.skip (numSamples);
        // A seek while paused must still move the published position, or the UI and
        // the tests read a stale playhead.
        publishedPosition.store (positionSamples / sourceRate, std::memory_order_relaxed);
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

            // Four-point cubic, not a straight line between two samples. A 44.1 kHz file
            // on a 48 kHz device interpolates every single sample, and linear
            // interpolation is a dull low-pass with aliasing folded in on top: the file
            // stops sounding like itself. Three extra reads per sample is the whole cost.
            const int i0 = juce::jmax (0, index - 1);
            const int i2 = juce::jmin (sourceLength - 1, index + 1);
            const int i3 = juce::jmin (sourceLength - 1, index + 2);

            const auto cubic = [frac] (float xm1, float x0, float x1, float x2)
            {
                const float c0 = x0;
                const float c1 = 0.5f * (x1 - xm1);
                const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
                const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
                return ((c3 * frac + c2) * frac + c1) * frac + c0;
            };

            const float l = cubic (source.getSample (0, i0), source.getSample (0, index),
                                   source.getSample (0, i2), source.getSample (0, i3));

            float r = l;
            if (sourceChannels > 1)
                r = cubic (source.getSample (1, i0), source.getSample (1, index),
                           source.getSample (1, i2), source.getSample (1, i3));

            left[i] = l;
            if (right != nullptr)
                right[i] = r;

            positionSamples += sourceStep;

            // Wrap inside the sample loop so a loop is sample-accurate and periodic.
            if (loopActive.load (std::memory_order_relaxed))
            {
                const double start = loopStart.load (std::memory_order_relaxed) * sourceRate;
                const double end = loopEnd.load (std::memory_order_relaxed) * sourceRate;
                if (end > start + 1.0 && positionSamples >= end)
                    positionSamples -= (end - start);
            }
        }
    };

    // While the jog is held, the read position follows the wheel and the rate is
    // bypassed, so the audio scrubs with the hand.

    if (needsStretch && ! isScrubbing)
    {
        // The reader has to supply the stretch with exactly rate x the output frames
        // on average. Asking for ceil() + 2 every block supplies about 0.8% too much
        // at 256-frame blocks, and the deck's read position then runs that much fast:
        // half a beat over a thirty second mix, so two beat-matched tracks drift apart
        // as the transition runs. The fraction is carried instead, which keeps the
        // long-run rate exact and never undershoots by more than a frame.
        stretchPullRemainder += numSamples * playbackRate;

        const double wantedFrames = std::ceil (stretchPullRemainder);
        const int inputFrames = juce::jmin (stretchInput.getNumSamples(), static_cast<int> (wantedFrames));

        if (static_cast<double> (inputFrames) >= wantedFrames)
            stretchPullRemainder -= static_cast<double> (inputFrames);
        else
            stretchPullRemainder = 0.0;   // clamped by the buffer: start again, do not run away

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
    else if (isScrubbing)
    {
        // The wheel moves the playhead by exactly what the hand asked for, then the
        // block plays from there. A jump-scrub: no pitch change, position exact.
        positionSamples = juce::jlimit (0.0, static_cast<double> (sourceLength - 1),
                                        positionSamples + scrubDelta * sourceRate);
        // While a hand is on the platter the clock does not move the playhead, only
        // the hand does: the block is read from where the wheel is and the position is
        // put back afterwards. Without this the deck ran on at normal speed under the
        // scratch, which is playback with jumps, not scratching.
        const double held = positionSamples;
        readSource (numSamples, outL, outR);
        positionSamples = juce::jlimit (0.0, static_cast<double> (sourceLength - 1), held);
    }
    else
    {
        readSource (numSamples, outL, outR);
    }

    // Loop wrap, applied after the block so a loop never runs past its end.
    if (loopActive.load (std::memory_order_relaxed))
    {
        const double start = loopStart.load (std::memory_order_relaxed) * sourceRate;
        const double end = loopEnd.load (std::memory_order_relaxed) * sourceRate;

        if (end > start + 1.0 && positionSamples >= end)
        {
            const double span = end - start;
            while (positionSamples >= end)
                positionSamples -= span;
        }
    }

    // EQ, coefficient refresh every 64 samples, then channel gain.
    float peak = 0.0f;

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

        // Trim sits in front of the EQ, so lifting a quiet file does not change
        // how the EQ bites.
        const float trim = trimSmoother.getNextValue();
        left *= trim;
        right *= trim;

        for (int band = 0; band < numEqBands; ++band)
        {
            left = eqFilters[band][0].processSample (left);
            right = eqFilters[band][1].processSample (right);
        }

        // The performance filter sits after the EQ and in front of the fader, so the
        // meter shows what the filter lets through.
        filter.processSample (left, right);

        const float gain = gainSmoother.getNextValue();
        outL[i] = left * gain;
        if (outR != nullptr)
            outR[i] = right * gain;

        peak = juce::jmax (peak, std::abs (outL[i]), std::abs (outR != nullptr ? outR[i] : outL[i]));
    }

    publishedPeak.store (peak, std::memory_order_relaxed);
    publishedPosition.store (positionSamples / sourceRate, std::memory_order_relaxed);
}

} // namespace blendy
