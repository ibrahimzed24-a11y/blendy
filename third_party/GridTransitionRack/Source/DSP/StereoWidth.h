#pragma once

#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>

namespace ry::dsp
{

/**
 * Mid/Side Stereo Width processor with optional 120 Hz Mono-Bass crossover.
 */
class StereoWidth
{
public:
    void prepare (const juce::dsp::ProcessSpec& spec) noexcept
    {
        widthSmooth.reset (spec.sampleRate, 0.02);
        widthSmooth.setCurrentAndTargetValue (1.0f);

        // Simple 1-pole LP/HP coefficient for 120 Hz mono-bass split
        const double fc = 120.0;
        const double w = 2.0 * juce::MathConstants<double>::pi * fc / spec.sampleRate;
        lpCoeff = static_cast<float> (w / (1.0 + w));
        reset();
    }

    void reset() noexcept
    {
        lowSideState = 0.0f;
    }

    void setTarget (float targetWidth, bool enableMonoBass) noexcept
    {
        widthSmooth.setTargetValue (std::clamp (targetWidth, 0.0f, 1.5f));
        monoBass = enableMonoBass;
    }

    void process (juce::AudioBuffer<float>& buffer) noexcept
    {
        if (buffer.getNumChannels() < 2)
            return;

        float* left  = buffer.getWritePointer (0);
        float* right = buffer.getWritePointer (1);
        const int numSamples = buffer.getNumSamples();

        for (int i = 0; i < numSamples; ++i)
        {
            const float w = widthSmooth.getNextValue();
            const float l = left[i];
            const float r = right[i];

            const float mid  = 0.5f * (l + r);
            float side = 0.5f * (l - r);

            if (monoBass)
            {
                lowSideState += lpCoeff * (side - lowSideState);
                side -= lowSideState; // High-pass the Side channel above ~120 Hz
            }

            side *= w;
            left[i]  = mid + side;
            right[i] = mid - side;
        }
    }

private:
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> widthSmooth;
    float lpCoeff { 0.02f };
    float lowSideState { 0.0f };
    bool monoBass { false };
};

} // namespace ry::dsp
