#pragma once

#include <juce_dsp/juce_dsp.h>
#include <algorithm>

namespace ry::dsp
{

/**
 * Dual zero-delay-feedback State Variable Filter (HPF + LPF) with parameter smoothing.
 */
class DJFilter
{
public:
    void prepare (const juce::dsp::ProcessSpec& spec) noexcept
    {
        hpf.prepare (spec);
        lpf.prepare (spec);
        hpf.setType (juce::dsp::StateVariableTPTFilterType::highpass);
        lpf.setType (juce::dsp::StateVariableTPTFilterType::lowpass);

        hpfCutoff.reset (spec.sampleRate, 0.02);
        lpfCutoff.reset (spec.sampleRate, 0.02);
        resonance.reset (spec.sampleRate, 0.02);

        hpfCutoff.setCurrentAndTargetValue (20.0f);
        lpfCutoff.setCurrentAndTargetValue (20000.0f);
        resonance.setCurrentAndTargetValue (0.707f);
    }

    void reset() noexcept
    {
        hpf.reset();
        lpf.reset();
    }

    void setTargets (float targetHpfHz, float targetLpfHz, float targetResonance) noexcept
    {
        hpfCutoff.setTargetValue (std::clamp (targetHpfHz, 20.0f, 18000.0f));
        lpfCutoff.setTargetValue (std::clamp (targetLpfHz, 120.0f, 20000.0f));
        resonance.setTargetValue (std::clamp (targetResonance, 0.5f, 4.0f));
    }

    void process (juce::AudioBuffer<float>& buffer) noexcept
    {
        const int numChannels = buffer.getNumChannels();
        const int numSamples = buffer.getNumSamples();

        for (int i = 0; i < numSamples; ++i)
        {
            const float hp = hpfCutoff.getNextValue();
            const float lp = lpfCutoff.getNextValue();
            const float q  = resonance.getNextValue();

            const bool useHpf = (hp > 22.0f);
            const bool useLpf = (lp < 19800.0f);

            if (! useHpf && ! useLpf)
                continue;

            hpf.setCutoffFrequency (hp);
            hpf.setResonance (q);
            lpf.setCutoffFrequency (lp);
            lpf.setResonance (q);

            for (int ch = 0; ch < numChannels; ++ch)
            {
                float x = buffer.getSample (ch, i);
                if (useHpf) x = hpf.processSample (ch, x);
                if (useLpf) x = lpf.processSample (ch, x);
                buffer.setSample (ch, i, x);
            }
        }
    }

private:
    juce::dsp::StateVariableTPTFilter<float> hpf;
    juce::dsp::StateVariableTPTFilter<float> lpf;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> hpfCutoff;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lpfCutoff;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> resonance;
};

} // namespace ry::dsp
