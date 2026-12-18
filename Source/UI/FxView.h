#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace blendy
{

/**
    The FX tab: the master echo and the master reverb, in the same cell, label and
    readout language as the deck knobs.

    It draws the settings and nothing else. Both effects live in the engine, on the
    summed master in front of the limiter, so the harness can measure them without a
    window.
*/
class FxView final : public juce::Component
{
public:
    FxView();
    ~FxView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void setDivision (int index);
    void setEchoMix (float mix);
    void setFeedback (float feedback);
    void setDecaySeconds (float seconds);
    void setReverbMix (float mix);

    /** The delay the echo is running at, and the tempo it follows. */
    void setDelaySeconds (double seconds);
    void setTempo (double bpm);

    /** Whether the headphones hear the effects too. */
    void setCueFx (bool on);

    /** The controls pressed the way a mouse presses them, for the proofs. */
    void clickCueFx() { cueFxButton.triggerClick(); }
    void clickTap() { tapButton.triggerClick(); }

    /** What the tap readout says, so a proof can check the number a person reads. */
    juce::String tapCaptionText() const { return tapCaption.getText(); }
    void turnEchoMix (double mix) { echoMixKnob.setValue (mix, juce::sendNotificationSync); }

    /** The tempo a tap sequence produced, and whether it is in force. */
    void setTapTempo (double bpm, bool active);

    std::function<void (int)> onDivisionChanged;
    std::function<void (float)> onEchoMixChanged;
    std::function<void (float)> onFeedbackChanged;
    std::function<void (float)> onDecayChanged;
    std::function<void (float)> onReverbMixChanged;
    std::function<void (bool)> onCueFxToggled;
    std::function<void()> onTap;
    std::function<void()> onTapCleared;

private:
    void refreshReadouts();
    void paintGroup (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title,
                     const juce::String& caption, const juce::StringArray& captions,
                     const juce::StringArray& values);

    juce::Slider divisionKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider echoMixKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider feedbackKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider decayKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider reverbMixKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };

    juce::Label divisionLabel, divisionValue, echoMixLabel, echoMixValue;
    juce::Label feedbackLabel, feedbackValue;
    juce::Label decayLabel, decayValue, reverbMixLabel, reverbMixValue;
    juce::TextButton cueFxButton { "CUE FX" };
    juce::TextButton tapButton { "TAP" };
    juce::Label tapCaption;
    juce::Label cueFxCaption;

    int division = 1;
    float echoMix = 0.0f;
    float feedback = 0.45f;
    float decay = 1.8f;
    float reverbMix = 0.0f;
    double delaySeconds = 0.0;
    double tempo = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxView)
};

} // namespace blendy
