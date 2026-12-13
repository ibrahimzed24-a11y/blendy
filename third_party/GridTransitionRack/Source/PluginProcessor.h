#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

#include "Sync/DawTransportSync.h"
#include "Engine/MacroCurveMapper.h"
#include "DSP/DJFilter.h"
#include "DSP/StereoWidth.h"
#include "DSP/BeatDelay.h"
#include "DSP/WashReverb.h"
#include "DSP/TapeStop.h"

class GridTransitionAudioProcessor : public juce::AudioProcessor
{
public:
    GridTransitionAudioProcessor();
    ~GridTransitionAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    void requestQuantizedTrigger() noexcept;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Lock-free telemetry for UI
    std::atomic<float> uiMacroProgress { 0.0f };
    std::atomic<double> uiCurrentBpm { 128.0 };
    std::atomic<bool> uiAutoActive { false };
    std::atomic<bool> uiWaitingQuantize { false };

private:
    std::atomic<bool> pendingTriggerRequest { false };

    ry::sync::DawTransportSync transportSync;
    ry::dsp::DJFilter djFilter;
    ry::dsp::StereoWidth stereoWidth;
    ry::dsp::BeatDelay beatDelay;
    ry::dsp::WashReverb washReverb;
    ry::dsp::TapeStop tapeStop;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GridTransitionAudioProcessor)
};
