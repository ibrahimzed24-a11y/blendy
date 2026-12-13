#pragma once

#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace ry::dsp
{

/**
 * Beat-synced stereo ping-pong style delay with feedback tanh limiter & HPF damping.
 */
class BeatDelay
{
public:
    void prepare (const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate;
        const size_t maxSamples = static_cast<size_t> (sampleRate * 4.0) + 16;
        bufferL.assign (maxSamples, 0.0f);
        bufferR.assign (maxSamples, 0.0f);
        bufferMaskSize = maxSamples;

        delaySamplesSmooth.reset (sampleRate, 0.05);
        wetSmooth.reset (sampleRate, 0.02);
        feedbackSmooth.reset (sampleRate, 0.02);

        delaySamplesSmooth.setCurrentAndTargetValue (static_cast<float> (sampleRate * 0.25));
        wetSmooth.setCurrentAndTargetValue (0.0f);
        feedbackSmooth.setCurrentAndTargetValue (0.35f);

        // 250 Hz 1-pole HPF in feedback path
        const double w = 2.0 * juce::MathConstants<double>::pi * 250.0 / sampleRate;
        hpfCoeff = static_cast<float> (w / (1.0 + w));
        reset();
    }

    void reset() noexcept
    {
        std::fill (bufferL.begin(), bufferL.end(), 0.0f);
        std::fill (bufferR.begin(), bufferR.end(), 0.0f);
        writeIndex = 0;
        lpStateL = 0.0f;
        lpStateR = 0.0f;
    }

    void setTargets (double bpm, float subdivisionBeats, float targetWet, float targetFeedback) noexcept
    {
        const double beatSec = 60.0 / std::clamp (bpm, 40.0, 240.0);
        const float targetSamples = static_cast<float> (beatSec * subdivisionBeats * sampleRate);
        const float maxAllowed = static_cast<float> (bufferMaskSize - 8);

        delaySamplesSmooth.setTargetValue (std::clamp (targetSamples, 64.0f, maxAllowed));
        wetSmooth.setTargetValue (std::clamp (targetWet, 0.0f, 1.0f));
        feedbackSmooth.setTargetValue (std::clamp (targetFeedback, 0.0f, 0.90f));
    }

    void process (juce::AudioBuffer<float>& buffer) noexcept
    {
        if (bufferMaskSize < 16 || buffer.getNumChannels() == 0)
            return;

        const int numChannels = buffer.getNumChannels();
        const int numSamples = buffer.getNumSamples();
        float* chL = buffer.getWritePointer (0);
        float* chR = (numChannels > 1) ? buffer.getWritePointer (1) : chL;

        for (int i = 0; i < numSamples; ++i)
        {
            const float dSamples = delaySamplesSmooth.getNextValue();
            const float wet = wetSmooth.getNextValue();
            const float fb = feedbackSmooth.getNextValue();

            const float inL = chL[i];
            const float inR = chR[i];

            const float delayedL = readLinear (bufferL, dSamples);
            const float delayedR = readLinear (bufferR, dSamples * 0.995f); // Subtle stereo spread

            // High-pass feedback to keep low-end clean
            lpStateL += hpfCoeff * (delayedL - lpStateL);
            lpStateR += hpfCoeff * (delayedR - lpStateR);
            const float hpL = delayedL - lpStateL;
            const float hpR = delayedR - lpStateR;

            // Ping-pong cross-feedback with soft saturation safety
            bufferL[writeIndex] = std::tanh (inL + hpR * fb);
            bufferR[writeIndex] = std::tanh (inR + hpL * fb);

            writeIndex = (writeIndex + 1) % bufferMaskSize;

            if (wet > 0.0005f)
            {
                chL[i] = inL + delayedL * wet;
                if (numChannels > 1)
                    chR[i] = inR + delayedR * wet;
            }
        }
    }

private:
    float readLinear (const std::vector<float>& buf, float delaySamples) const noexcept
    {
        double readPos = static_cast<double> (writeIndex) - static_cast<double> (delaySamples);
        while (readPos < 0.0)
            readPos += static_cast<double> (bufferMaskSize);

        const size_t idx0 = static_cast<size_t> (readPos) % bufferMaskSize;
        const size_t idx1 = (idx0 + 1) % bufferMaskSize;
        const float frac = static_cast<float> (readPos - std::floor (readPos));
        return buf[idx0] + frac * (buf[idx1] - buf[idx0]);
    }

    double sampleRate { 44100.0 };
    std::vector<float> bufferL, bufferR;
    size_t bufferMaskSize { 0 };
    size_t writeIndex { 0 };
    float hpfCoeff { 0.03f };
    float lpStateL { 0.0f }, lpStateR { 0.0f };

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> delaySamplesSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> feedbackSmooth;
};

} // namespace ry::dsp
