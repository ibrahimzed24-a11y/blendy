#include "Audio/DeckEcho.h"

#include <algorithm>
#include <cmath>

namespace blendy
{

namespace
{
constexpr double maxDelaySeconds = 2.9;
constexpr double minDelaySeconds = 0.005;
constexpr double delayFadeSeconds = 0.03;
constexpr double mixSmoothingSeconds = 0.02;
constexpr double pi = 3.14159265358979323846;
constexpr double divisionBeats[DeckEcho::numDivisions] = { 1.0, 0.5, 0.75, 2.0 };
constexpr const char* divisionNames[DeckEcho::numDivisions] = { "1/4", "1/8", "1/8.", "1/2" };
} // namespace

void DeckEcho::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;

    const int size = static_cast<int> (maxDelaySeconds * sampleRate) + 4;
    bufferL.assign (static_cast<size_t> (size), 0.0f);
    bufferR.assign (static_cast<size_t> (size), 0.0f);

    dampCoefficient = static_cast<float> (1.0 - std::exp (-2.0 * pi * dampingHz / sampleRate));
    fadeStep = static_cast<float> (1.0 / (delayFadeSeconds * sampleRate));

    reset();
}

void DeckEcho::reset() noexcept
{
    std::fill (bufferL.begin(), bufferL.end(), 0.0f);
    std::fill (bufferR.begin(), bufferR.end(), 0.0f);
    writeIndex = 0;
    dampL = dampR = 0.0f;
    mixCurrent = mixTarget;
    delaySamplesCurrent = delaySamplesTarget;
    delaySamplesPrevious = delaySamplesTarget;
    fadeProgress = 1.0f;
}

void DeckEcho::setTempo (double bpm) noexcept
{
    tempo = bpm > 0.0 ? bpm : 0.0;
    updateDelaySamples();
}

void DeckEcho::setDivision (int index) noexcept
{
    division = index < 0 ? 0 : (index >= numDivisions ? numDivisions - 1 : index);
    updateDelaySamples();
}

void DeckEcho::setMix (float mix) noexcept
{
    mixTarget = mix < 0.0f ? 0.0f : (mix > maxMix ? maxMix : mix);
}

void DeckEcho::setFeedback (float feedback) noexcept
{
    feedbackTarget = feedback < 0.0f ? 0.0f : (feedback > maxFeedback ? maxFeedback : feedback);
}

double DeckEcho::beatsForDivision (int index) noexcept
{
    return divisionBeats[index < 0 ? 0 : (index >= numDivisions ? numDivisions - 1 : index)];
}

juce::String DeckEcho::divisionName (int index)
{
    return divisionNames[index < 0 ? 0 : (index >= numDivisions ? numDivisions - 1 : index)];
}

double DeckEcho::getDelaySeconds() const noexcept
{
    return delaySamplesTarget / sampleRate;
}

void DeckEcho::updateDelaySamples() noexcept
{
    // No tempo yet: keep whatever the last tempo asked for, so a deck with no
    // analysis does not silently drop to a different delay.
    if (tempo <= 0.0)
        return;

    const double seconds = beatsForDivision (division) * 60.0 / tempo;
    const double clamped = seconds < minDelaySeconds ? minDelaySeconds
                                                     : (seconds > maxDelaySeconds ? maxDelaySeconds : seconds);

    const double newTarget = clamped * sampleRate;

    if (newTarget != delaySamplesTarget)
    {
        // The head that is audible becomes the outgoing one; the new time fades in.
        delaySamplesPrevious = delaySamplesCurrent;
        delaySamplesTarget = newTarget;
        delaySamplesCurrent = newTarget;
        fadeProgress = 0.0f;
    }
}

void DeckEcho::processSample (float& left, float& right) noexcept
{
    process (left, right, true, 0.0f);
}

void DeckEcho::processSendSample (float& left, float& right, float sendAmount) noexcept
{
    process (left, right, false, sendAmount);
}

void DeckEcho::process (float& left, float& right, bool crossfade, float sendAmount) noexcept
{
    if (mixCurrent != mixTarget)
    {
        const float step = static_cast<float> (1.0 / (mixSmoothingSeconds * sampleRate));
        const float delta = mixTarget - mixCurrent;
        mixCurrent = std::abs (delta) <= step ? mixTarget : mixCurrent + (delta > 0.0f ? step : -step);
    }

    if (fadeProgress < 1.0f)
        fadeProgress = juce::jmin (1.0f, fadeProgress + fadeStep);

    const int size = static_cast<int> (bufferL.size());

    if (size < 4)
        return;

    // Two heads: the one that was audible, and the one taking over. Equal-power
    // crossfade, so a division change neither clicks nor dips.
    auto readHead = [this, size] (double delaySamples, float& outL, float& outR)
    {
        double readPosition = static_cast<double> (writeIndex) - delaySamples;

        while (readPosition < 0.0)
            readPosition += size;

        const int readIndex = static_cast<int> (readPosition);
        const float frac = static_cast<float> (readPosition - readIndex);
        const int nextIndex = (readIndex + 1) % size;

        outL = bufferL[static_cast<size_t> (readIndex)]
               + (bufferL[static_cast<size_t> (nextIndex)] - bufferL[static_cast<size_t> (readIndex)]) * frac;
        outR = bufferR[static_cast<size_t> (readIndex)]
               + (bufferR[static_cast<size_t> (nextIndex)] - bufferR[static_cast<size_t> (readIndex)]) * frac;
    };

    float wetL = 0.0f, wetR = 0.0f;

    if (fadeProgress >= 1.0f)
    {
        readHead (delaySamplesCurrent, wetL, wetR);
    }
    else
    {
        float previousL = 0.0f, previousR = 0.0f;
        float currentL = 0.0f, currentR = 0.0f;

        readHead (delaySamplesPrevious, previousL, previousR);
        readHead (delaySamplesCurrent, currentL, currentR);

        const float angle = fadeProgress * 1.5707963f;   // quarter turn, equal power
        const float gainOut = std::cos (angle);
        const float gainIn = std::sin (angle);

        wetL = previousL * gainOut + currentL * gainIn;
        wetR = previousR * gainOut + currentR * gainIn;
    }

    // Damp the repeats, so a long tail gets darker instead of brighter.
    dampL += dampCoefficient * (wetL - dampL);
    dampR += dampCoefficient * (wetR - dampR);

    const float dryL = left;
    const float dryR = right;

    bufferL[static_cast<size_t> (writeIndex)] = dryL + dampL * feedbackTarget;
    bufferR[static_cast<size_t> (writeIndex)] = dryR + dampR * feedbackTarget;

    writeIndex = (writeIndex + 1) % size;

    if (crossfade)
    {
        left = dryL * (1.0f - mixCurrent) + wetL * mixCurrent;
        right = dryR * (1.0f - mixCurrent) + wetR * mixCurrent;
    }
    else
    {
        left = dryL + wetL * sendAmount;
        right = dryR + wetR * sendAmount;
    }
}

} // namespace blendy
