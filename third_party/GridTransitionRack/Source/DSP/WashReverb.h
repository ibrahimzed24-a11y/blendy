#pragma once

#include <juce_dsp/juce_dsp.h>
#include <algorithm>

namespace ry::dsp
{

/**
 * Clean club wash reverb: applies HPF at 280 Hz on wet path only so kick/sub stay tight.
 */
class WashReverb
{
public:
    void prepare (const juce::dsp::ProcessSpec& spec)
    {
        reverb.prepare (spec);
        wetHpf.prepare (spec);
        wetHpf.setType (juce::dsp::StateVariableTPTFilterType::highpass);
        wetHpf.setCutoffFrequency (280.0f);
        wetHpf.setResonance (0.707f);

        wetBuffer.setSize (static_cast<int> (spec.numChannels), static_cast<int> (spec.maximumBlockSize));
        wetSmooth.reset (spec.sampleRate, 0.025);
        wetSmooth.setCurrentAndTargetValue (0.0f);

        juce::dsp::Reverb::Parameters params;
        params.roomSize = 0.86f;
        params.damping = 0.35f;
        params.width = 1.0f;
        params.wetLevel = 1.0f;
        params.dryLevel = 0.0f;
        params.freezeMode = 0.0f;
        reverb.setParameters (params);
    }

    void reset() noexcept
    {
        reverb.reset();
        wetHpf.reset();
        wetBuffer.clear();
    }

    void setTarget (float targetWet) noexcept
    {
        wetSmooth.setTargetValue (std::clamp (targetWet, 0.0f, 1.0f));
    }

    void process (juce::AudioBuffer<float>& buffer) noexcept
    {
        const int numChannels = buffer.getNumChannels();
        const int numSamples = buffer.getNumSamples();

        if (wetSmooth.getCurrentValue() < 0.0005f && wetSmooth.getTargetValue() < 0.0005f)
            return;

        if (wetBuffer.getNumSamples() < numSamples || wetBuffer.getNumChannels() < numChannels)
            return;

        for (int ch = 0; ch < numChannels; ++ch)
            wetBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);

        juce::dsp::AudioBlock<float> wetBlock (wetBuffer.getArrayOfWritePointers(),
                                               static_cast<size_t> (numChannels),
                                               static_cast<size_t> (numSamples));
        juce::dsp::ProcessContextReplacing<float> context (wetBlock);
        reverb.process (context);
        wetHpf.process (context);

        for (int i = 0; i < numSamples; ++i)
        {
            const float w = wetSmooth.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float dry = buffer.getSample (ch, i);
                const float wet = wetBuffer.getSample (ch, i);
                buffer.setSample (ch, i, dry + wet * w);
            }
        }
    }

private:
    juce::dsp::Reverb reverb;
    juce::dsp::StateVariableTPTFilter<float> wetHpf;
    juce::AudioBuffer<float> wetBuffer;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetSmooth;
};

} // namespace ry::dsp
