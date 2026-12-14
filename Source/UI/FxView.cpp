#include "UI/FxView.h"

#include "Audio/DeckEcho.h"
#include "Audio/MasterReverb.h"
#include "UI/Tokens.h"

#include <cmath>

namespace blendy
{

using namespace tokens;

namespace
{
constexpr int cellWidth = 92;
constexpr int knobSize = 44;
constexpr int labelHeight = 12;
constexpr int valueHeight = 14;
constexpr int titleHeight = 16;
constexpr int readoutWidth = 88;
constexpr int readoutGap = 16;
constexpr int groupGap = 32;
// The tap button and its tempo caption sit inside the echo group, beside the
// division they set the tempo for.
constexpr int tapBlockWidth = metrics::space2 + 44 + 44;
constexpr int knobRowHeight = labelHeight + knobSize + valueHeight;

int groupWidth (int knobs, int readouts)
{
    return knobs * cellWidth + (knobs - 1) * metrics::space4
           + (readouts > 0 ? metrics::space6 + readouts * (readoutWidth + readoutGap) - readoutGap : 0);
}

juce::String percent (float value)
{
    return juce::String (juce::roundToInt (value * 100.0f)) + "%";
}
} // namespace

FxView::FxView()
{
    auto setUpKnob = [this] (juce::Slider& knob, juce::Label& label, juce::Label& value,
                             const juce::String& text, double minimum, double maximum, double interval,
                             double initial)
    {
        knob.setRange (minimum, maximum, interval);
        knob.setValue (initial, juce::dontSendNotification);
        knob.setDoubleClickReturnValue (true, initial);
        addAndMakeVisible (knob);

        label.setText (text, juce::dontSendNotification);
        label.setFont (type::label());
        label.setColour (juce::Label::textColourId, colour::textSecondary);
        label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (label);

        value.setFont (type::numericSm());
        value.setColour (juce::Label::textColourId, colour::textSecondary);
        value.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (value);
    };

    setUpKnob (divisionKnob, divisionLabel, divisionValue, "DIVISION",
               0.0, DeckEcho::numDivisions - 1.0, 1.0, division);
    setUpKnob (echoMixKnob, echoMixLabel, echoMixValue, "MIX", 0.0, 1.0, 0.01, 0.0);
    setUpKnob (feedbackKnob, feedbackLabel, feedbackValue, "FEEDBACK",
               0.0, DeckEcho::maxFeedback, 0.01, feedback);
    setUpKnob (decayKnob, decayLabel, decayValue, "DECAY",
               MasterReverb::minDecaySeconds, MasterReverb::maxDecaySeconds, 0.1, decay);
    setUpKnob (reverbMixKnob, reverbMixLabel, reverbMixValue, "MIX", 0.0, 1.0, 0.01, 0.0);

    divisionKnob.onValueChange = [this]
    {
        division = juce::jlimit (0, DeckEcho::numDivisions - 1, juce::roundToInt (divisionKnob.getValue()));
        refreshReadouts();

        if (onDivisionChanged != nullptr)
            onDivisionChanged (division);
    };

    echoMixKnob.onValueChange = [this]
    {
        echoMix = static_cast<float> (echoMixKnob.getValue());
        refreshReadouts();

        if (onEchoMixChanged != nullptr)
            onEchoMixChanged (echoMix);
    };

    feedbackKnob.onValueChange = [this]
    {
        feedback = static_cast<float> (feedbackKnob.getValue());
        refreshReadouts();

        if (onFeedbackChanged != nullptr)
            onFeedbackChanged (feedback);
    };

    decayKnob.onValueChange = [this]
    {
        decay = static_cast<float> (decayKnob.getValue());
        refreshReadouts();

        if (onDecayChanged != nullptr)
            onDecayChanged (decay);
    };

    reverbMixKnob.onValueChange = [this]
    {
        reverbMix = static_cast<float> (reverbMixKnob.getValue());
        refreshReadouts();

        if (onReverbMixChanged != nullptr)
            onReverbMixChanged (reverbMix);
    };

    // The choice that applies to both effects: whether the headphones get them too.
    cueFxButton.setClickingTogglesState (true);
    cueFxButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    cueFxButton.setColour (juce::TextButton::buttonOnColourId, colour::accentDim);
    cueFxButton.onStateChange = [this]
    {
        const bool on = cueFxButton.getToggleState();
        setCueFx (on);

        if (onCueFxToggled != nullptr)
            onCueFxToggled (on);
    };
    addAndMakeVisible (cueFxButton);

    tapButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    tapButton.onClick = [this]
    {
        // Alt-click clears what the taps set, so a tapped tempo is not a one-way door.
        if (juce::ModifierKeys::getCurrentModifiers().isAltDown())
        {
            if (onTapCleared != nullptr)
                onTapCleared();
        }
        else if (onTap != nullptr)
        {
            onTap();
        }
    };
    addAndMakeVisible (tapButton);

    tapCaption.setFont (type::label());
    tapCaption.setColour (juce::Label::textColourId, colour::textTertiary);
    tapCaption.setJustificationType (juce::Justification::centred);
    tapCaption.setText ("FOLLOWS DECK", juce::dontSendNotification);
    addAndMakeVisible (tapCaption);

    cueFxCaption.setFont (type::label());
    cueFxCaption.setColour (juce::Label::textColourId, colour::textTertiary);
    cueFxCaption.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (cueFxCaption);

    setCueFx (false);
    refreshReadouts();
}

FxView::~FxView() = default;

void FxView::setTapTempo (double bpm, bool active)
{
    tapCaption.setText (active && bpm > 0.0 ? juce::String (bpm, 1) + " BPM" : juce::String ("FOLLOWS DECK"),
                        juce::dontSendNotification);
    tapCaption.setColour (juce::Label::textColourId, active ? colour::textSecondary : colour::textTertiary);
}

void FxView::setCueFx (bool on)
{
    cueFxButton.setToggleState (on, juce::dontSendNotification);
    cueFxCaption.setText (on ? "HEADPHONES TOO" : "MASTER ONLY", juce::dontSendNotification);
    cueFxCaption.setColour (juce::Label::textColourId, on ? colour::textSecondary : colour::textTertiary);
}

void FxView::setDivision (int index)
{
    division = juce::jlimit (0, DeckEcho::numDivisions - 1, index);
    divisionKnob.setValue (division, juce::dontSendNotification);
    refreshReadouts();
}

void FxView::setEchoMix (float newMix)
{
    echoMix = juce::jlimit (0.0f, 1.0f, newMix);
    echoMixKnob.setValue (echoMix, juce::dontSendNotification);
    refreshReadouts();
}

void FxView::setFeedback (float newFeedback)
{
    feedback = juce::jlimit (0.0f, DeckEcho::maxFeedback, newFeedback);
    feedbackKnob.setValue (feedback, juce::dontSendNotification);
    refreshReadouts();
}

void FxView::setDecaySeconds (float seconds)
{
    decay = juce::jlimit (MasterReverb::minDecaySeconds, MasterReverb::maxDecaySeconds, seconds);
    decayKnob.setValue (decay, juce::dontSendNotification);
    refreshReadouts();
}

void FxView::setReverbMix (float newMix)
{
    reverbMix = juce::jlimit (0.0f, 1.0f, newMix);
    reverbMixKnob.setValue (reverbMix, juce::dontSendNotification);
    refreshReadouts();
}

void FxView::setDelaySeconds (double seconds)
{
    if (std::abs (seconds - delaySeconds) < 0.0005)
        return;

    delaySeconds = seconds;
    refreshReadouts();
}

void FxView::setTempo (double bpm)
{
    if (std::abs (bpm - tempo) < 0.05)
        return;

    tempo = bpm;
    repaint();
}

void FxView::refreshReadouts()
{
    juce::String divisionText = DeckEcho::divisionName (division);

    if (delaySeconds > 0.0)
        divisionText << "  " << juce::String (juce::roundToInt (delaySeconds * 1000.0)) << " MS";

    divisionValue.setText (divisionText, juce::dontSendNotification);
    echoMixValue.setText (percent (echoMix), juce::dontSendNotification);
    feedbackValue.setText (percent (feedback), juce::dontSendNotification);
    echoMixValue.setColour (juce::Label::textColourId, echoMix > 0.0f ? colour::textPrimary : colour::textSecondary);

    decayValue.setText (juce::String (decay, 1) + " S", juce::dontSendNotification);
    reverbMixValue.setText (percent (reverbMix), juce::dontSendNotification);
    reverbMixValue.setColour (juce::Label::textColourId,
                              reverbMix > 0.0f ? colour::textPrimary : colour::textSecondary);
}

void FxView::paintGroup (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title,
                         const juce::String& caption, const juce::StringArray& captions,
                         const juce::StringArray& values)
{
    auto header = area.removeFromTop (titleHeight);

    g.setFont (type::label());
    g.setColour (colour::textSecondary);
    g.drawText (title, header.removeFromLeft (62), juce::Justification::centredLeft, false);
    g.setColour (colour::textTertiary);
    g.drawText (caption, header, juce::Justification::centredLeft, true);

    // The readouts sit level with the knobs and immediately after them: the group is
    // exactly knobs plus readouts wide, so anchoring them to its right edge puts them
    // where they belong whichever number of knobs the group has.
    const int blockWidth = captions.size() * (readoutWidth + readoutGap) - readoutGap;
    auto readouts = area.withSizeKeepingCentre (blockWidth, 14 + 26)
                        .withX (area.getRight() - blockWidth);

    for (int i = 0; i < captions.size(); ++i)
    {
        auto block = readouts.removeFromLeft (readoutWidth + readoutGap).withTrimmedRight (readoutGap);

        g.setFont (type::label());
        g.setColour (colour::textTertiary);
        g.drawText (captions[i], block.removeFromTop (14), juce::Justification::centredLeft, false);

        g.setFont (type::numericLg());
        g.setColour (values[i] == "--" ? colour::textTertiary : colour::textPrimary);
        g.drawText (values[i], block, juce::Justification::centredLeft, false);

        if (i < captions.size() - 1)
        {
            const float x = static_cast<float> (readouts.getX() - readoutGap / 2);
            g.setColour (colour::lineHairline);
            g.fillRect (juce::Rectangle<float> (x, static_cast<float> (area.getY() + metrics::space2),
                                                1.0f, static_cast<float> (area.getHeight() - metrics::space4)));
        }
    }
}

void FxView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds();

    g.setColour (colour::surfacePanel);
    g.fillRoundedRectangle (bounds.toFloat(), metrics::radiusMedium);
    g.setColour (colour::lineHighlight);
    g.fillRect (bounds.toFloat().withHeight (2.0f));
    g.setColour (colour::lineHairline);
    g.drawRoundedRectangle (bounds.toFloat().reduced (0.5f), metrics::radiusMedium, 1.0f);

    auto body = getLocalBounds().reduced (metrics::space3);
    const int echoWidth = groupWidth (3, 1) + tapBlockWidth;
    const int reverbWidth = groupWidth (2, 1);

    auto echoArea = body.removeFromLeft (echoWidth);
    body.removeFromLeft (groupGap);

    paintGroup (g, echoArea, "ECHO", "BEAT-SYNCED, BEFORE THE LIMITER",
                { "DELAY MS" },
                { delaySeconds > 0.0 ? juce::String (juce::roundToInt (delaySeconds * 1000.0))
                                     : juce::String ("--") });

    paintGroup (g, body.removeFromRight (reverbWidth), "REVERB",
                "ON THE MASTER", { "TAIL S" }, { juce::String (decay, 1) });
}

void FxView::resized()
{
    auto body = getLocalBounds().reduced (metrics::space3);
    const int echoWidth = groupWidth (3, 1) + tapBlockWidth;
    const int reverbWidth = groupWidth (2, 1);

    // The shared toggle takes the strip between the groups, measured before either
    // group is cut out of the body.
    auto middle = body.withTrimmedLeft (echoWidth).withTrimmedRight (reverbWidth);

    // The two groups anchor to the two ends of the panel, so the space between them
    // is a gap rather than a void at one end.
    auto echoArea = body.removeFromLeft (echoWidth);
    auto reverbArea = body.removeFromRight (reverbWidth);

    auto placeKnobs = [this] (juce::Rectangle<int> area, juce::Slider& first, juce::Label& firstLabel,
                              juce::Label& firstValue, juce::Slider& second, juce::Label& secondLabel,
                              juce::Label& secondValue, juce::Slider* third = nullptr,
                              juce::Label* thirdLabel = nullptr, juce::Label* thirdValue = nullptr)
    {
        area.removeFromTop (titleHeight);
        auto row = area.withSizeKeepingCentre (area.getWidth(), knobRowHeight);

        auto cell = [this] (juce::Rectangle<int> cellArea, juce::Slider& knob, juce::Label& label,
                            juce::Label& value)
        {
            label.setBounds (cellArea.removeFromTop (labelHeight));
            value.setBounds (cellArea.removeFromBottom (valueHeight));
            knob.setBounds (cellArea.withSizeKeepingCentre (knobSize, knobSize));
        };

        cell (row.removeFromLeft (cellWidth), first, firstLabel, firstValue);

        if (&first == &divisionKnob)
        {
            // The tap button sits beside the division it sets the tempo for.
            row.removeFromLeft (metrics::space2);
            tapButton.setBounds (row.removeFromLeft (44).withSizeKeepingCentre (44, 22));
            tapCaption.setBounds (row.removeFromLeft (44));
        }

        row.removeFromLeft (metrics::space4);
        cell (row.removeFromLeft (cellWidth), second, secondLabel, secondValue);

        if (third != nullptr && thirdLabel != nullptr && thirdValue != nullptr)
        {
            row.removeFromLeft (metrics::space4);
            cell (row.removeFromLeft (cellWidth), *third, *thirdLabel, *thirdValue);
        }
    };

    placeKnobs (echoArea, divisionKnob, divisionLabel, divisionValue, echoMixKnob, echoMixLabel, echoMixValue,
                &feedbackKnob, &feedbackLabel, &feedbackValue);
    placeKnobs (reverbArea, decayKnob, decayLabel, decayValue, reverbMixKnob, reverbMixLabel, reverbMixValue);

    // The shared choice sits between the two groups, where it reads as applying to
    // both of them.
    auto toggle = middle.withSizeKeepingCentre (juce::jmin (middle.getWidth(), 96), 24 + 14);

    cueFxButton.setBounds (toggle.removeFromTop (24).withSizeKeepingCentre (juce::jmin (toggle.getWidth(), 76), 24));
    toggle.removeFromTop (metrics::space1);
    cueFxCaption.setBounds (toggle);
}

} // namespace blendy
