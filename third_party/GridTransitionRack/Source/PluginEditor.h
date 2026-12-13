#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class CyberKnobLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider& slider) override;
};

class GridTransitionAudioProcessorEditor : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    explicit GridTransitionAudioProcessorEditor (GridTransitionAudioProcessor&);
    ~GridTransitionAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void updateModeButtonStyles();

    GridTransitionAudioProcessor& audioProcessor;
    CyberKnobLookAndFeel knobLaf;

    juce::Slider macroSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> macroAttachment;

    juce::ComboBox gridBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> gridAttachment;

    juce::TextButton triggerButton { "TRIGGER DROP" };
    juce::ToggleButton tapeStopButton { "TAPE STOP" };
    juce::TextButton advancedToggle { "ADVANCED" };

    std::array<juce::TextButton, 5> modeButtons;
    const juce::StringArray modeNames { "FILTER WASH", "ECHO OUT", "TAPE DROP", "BASS SWAP", "CLUB TENSION" };

    // Advanced drawer sliders
    juce::Slider filterDepthSlider, delayDepthSlider, reverbDepthSlider, widthDepthSlider;
    juce::Label filterLabel, delayLabel, reverbLabel, widthLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterAtt, delayAtt, reverbAtt, widthAtt;

    bool showAdvanced { false };
    float liveProgress { 0.0f };
    double liveBpm { 128.0 };
    bool liveAutoActive { false };
    bool liveWaiting { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GridTransitionAudioProcessorEditor)
};
