#include "UI/FxView.h"

#include "Audio/DeckEcho.h"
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
} // namespace

FxView::FxView()
{
    titleLabel.setText ("ECHO", juce::dontSendNotification);
    titleLabel.setFont (type::label());
    titleLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    addAndMakeVisible (titleLabel);

    captionLabel.setText ("BEAT-SYNCED, ON THE MASTER, BEFORE THE LIMITER", juce::dontSendNotification);
    captionLabel.setFont (type::label());
    captionLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    addAndMakeVisible (captionLabel);

    divisionKnob.setRange (0.0, DeckEcho::numDivisions - 1.0, 1.0);
    divisionKnob.setValue (division, juce::dontSendNotification);
    divisionKnob.setDoubleClickReturnValue (true, 1.0);
    divisionKnob.onValueChange = [this]
    {
        division = juce::jlimit (0, DeckEcho::numDivisions - 1, juce::roundToInt (divisionKnob.getValue()));
        refreshReadouts();

        if (onDivisionChanged != nullptr)
            onDivisionChanged (division);
    };
    addAndMakeVisible (divisionKnob);

    mixKnob.setRange (0.0, 1.0, 0.01);
    mixKnob.setValue (0.0, juce::dontSendNotification);
    mixKnob.setDoubleClickReturnValue (true, 0.0);
    mixKnob.onValueChange = [this]
    {
        mix = static_cast<float> (mixKnob.getValue());
        refreshReadouts();

        if (onMixChanged != nullptr)
            onMixChanged (mix);
    };
    addAndMakeVisible (mixKnob);

    for (auto* label : { &divisionLabel, &mixLabel, &divisionValue, &mixValue })
    {
        label->setFont (type::label());
        label->setColour (juce::Label::textColourId, colour::textSecondary);
        label->setJustificationType (juce::Justification::centred);
        addAndMakeVisible (*label);
    }

    divisionLabel.setText ("DIVISION", juce::dontSendNotification);
    mixLabel.setText ("MIX", juce::dontSendNotification);

    for (auto* label : { &divisionValue, &mixValue })
        label->setFont (type::numericSm());

    refreshReadouts();
}

FxView::~FxView() = default;

void FxView::setDivision (int index)
{
    division = juce::jlimit (0, DeckEcho::numDivisions - 1, index);
    divisionKnob.setValue (division, juce::dontSendNotification);
    refreshReadouts();
}

void FxView::setMix (float newMix)
{
    mix = juce::jlimit (0.0f, 1.0f, newMix);
    mixKnob.setValue (mix, juce::dontSendNotification);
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
    // The division and the time it works out to, so he can see the echo land on the
    // beat without counting.
    juce::String divisionText = DeckEcho::divisionName (division);

    if (delaySeconds > 0.0)
        divisionText << "  " << juce::String (juce::roundToInt (delaySeconds * 1000.0)) << " MS";

    divisionValue.setText (divisionText, juce::dontSendNotification);
    mixValue.setText (juce::String (juce::roundToInt (mix * 100.0f)) + "%", juce::dontSendNotification);
    mixValue.setColour (juce::Label::textColourId, mix > 0.0f ? colour::textPrimary : colour::textSecondary);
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

    // The rest of the panel carries what the knobs are actually doing, as three
    // readouts in the same language, so the tab is a control strip and not a void.
    auto body = getLocalBounds().reduced (metrics::space3);
    auto readouts = body.withTrimmedLeft (2 * cellWidth + metrics::space4 + metrics::space6);

    struct Block { const char* caption; juce::String value; };
    const Block blocks[3] = {
        { "DELAY MS", delaySeconds > 0.0 ? juce::String (juce::roundToInt (delaySeconds * 1000.0))
                                         : juce::String ("--") },
        { "TEMPO BPM", tempo > 0.0 ? juce::String (tempo, 1) : juce::String ("--") },
        { "TAIL S", juce::String (2.3, 1) }
    };

    constexpr int blockWidth = 132;
    const int blockGap = metrics::space5;
    const int blockHeight = 14 + 26;

    for (int i = 0; i < 3; ++i)
    {
        auto block = juce::Rectangle<int> (readouts.getX() + i * (blockWidth + blockGap),
                                           readouts.getY() + (readouts.getHeight() - blockHeight) / 2,
                                           blockWidth, blockHeight);

        g.setFont (type::label());
        g.setColour (colour::textTertiary);
        g.drawText (blocks[i].caption, block.removeFromTop (14), juce::Justification::centredLeft, false);

        g.setFont (type::numericLg());
        g.setColour (blocks[i].value == "--" ? colour::textTertiary : colour::textPrimary);
        g.drawText (blocks[i].value, block, juce::Justification::centredLeft, false);

        if (i < 2)
        {
            const float x = static_cast<float> (readouts.getX() + (i + 1) * (blockWidth + blockGap)
                                                - blockGap / 2);
            g.setColour (colour::lineHairline);
            g.fillRect (juce::Rectangle<float> (x, static_cast<float> (readouts.getY() + metrics::space3),
                                                1.0f, static_cast<float> (readouts.getHeight() - metrics::space3 * 2)));
        }
    }
}

void FxView::resized()
{
    auto bounds = getLocalBounds().reduced (metrics::space3);

    auto titleRow = bounds.removeFromTop (16);
    titleLabel.setBounds (titleRow.removeFromLeft (60));
    captionLabel.setBounds (titleRow);

    bounds.removeFromTop (metrics::space3);

    // The knobs sit in the middle of the panel's height rather than at its top, so
    // the tab does not read as a strip of controls above a void.
    auto knobRow = bounds.withSizeKeepingCentre (bounds.getWidth(), labelHeight + knobSize + valueHeight);

    auto cell = [this] (juce::Rectangle<int> area, juce::Slider& knob, juce::Label& label, juce::Label& value)
    {
        label.setBounds (area.removeFromTop (labelHeight));
        value.setBounds (area.removeFromBottom (valueHeight));
        knob.setBounds (area.withSizeKeepingCentre (knobSize, knobSize));
    };

    cell (knobRow.removeFromLeft (cellWidth), divisionKnob, divisionLabel, divisionValue);
    knobRow.removeFromLeft (metrics::space4);
    cell (knobRow.removeFromLeft (cellWidth), mixKnob, mixLabel, mixValue);
}

} // namespace blendy
