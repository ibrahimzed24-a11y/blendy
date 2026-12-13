#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace blendy
{

/**
    The FX tab: the master echo's two controls, in the same cell, label and
    readout language as the deck knobs.

    It draws the settings and nothing else. The echo itself is in DeckEcho, on the
    summed master in front of the limiter, so the harness can test it without a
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
    void setMix (float mix);

    /** The delay the echo is running at, for the division readout. */
    void setDelaySeconds (double seconds);

    /** The tempo the echo is following, so the readout can name it. */
    void setTempo (double bpm);

    std::function<void (int)> onDivisionChanged;
    std::function<void (float)> onMixChanged;

private:
    void refreshReadouts();

    juce::Slider divisionKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider mixKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Label divisionLabel, divisionValue, mixLabel, mixValue;
    juce::Label titleLabel, captionLabel;

    int division = 1;
    float mix = 0.0f;
    double delaySeconds = 0.0;
    double tempo = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxView)
};

} // namespace blendy
