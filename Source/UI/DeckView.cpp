#include "UI/DeckView.h"

#include "UI/Tokens.h"

namespace blendy
{

using namespace tokens;

DeckView::DeckView (int deckIndex, const juce::String& deckName)
    : index (deckIndex), name (deckName)
{
    setOpaque (false);

    titleLabel.setText ("NO TRACK", juce::dontSendNotification);
    titleLabel.setFont (type::title());
    titleLabel.setColour (juce::Label::textColourId, colour::textPrimary);
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (titleLabel);

    bpmLabel.setText ("--", juce::dontSendNotification);
    bpmLabel.setFont (type::numericLg());
    bpmLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    bpmLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (bpmLabel);

    keyLabel.setText ("--", juce::dontSendNotification);
    keyLabel.setFont (type::numericSm());
    keyLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    keyLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (keyLabel);

    stateLabel.setFont (type::label());
    stateLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    stateLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (stateLabel);

    addAndMakeVisible (waveform);

    loadButton.onClick = [this] { if (onLoad != nullptr) onLoad(); };
    playButton.onClick = [this] { if (onPlayPause != nullptr) onPlayPause (! playButton.getToggleState()); };
    syncButton.onClick = [this] { if (onSync != nullptr) onSync(); };

    playButton.setClickingTogglesState (true);
    syncButton.setClickingTogglesState (false);

    for (auto* button : { &loadButton, &playButton, &syncButton })
    {
        button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        addAndMakeVisible (*button);
    }

    auto setUpKnob = [this] (juce::Slider& slider, juce::Label& label, juce::Label& value, const juce::String& text)
    {
        slider.setRange (-12.0, 12.0, 0.1);
        slider.setValue (0.0, juce::dontSendNotification);
        slider.setDoubleClickReturnValue (true, 0.0);
        slider.setColour (juce::Slider::rotarySliderFillColourId, colour::accentSignal);
        addAndMakeVisible (slider);

        label.setText (text, juce::dontSendNotification);
        label.setFont (type::label());
        label.setColour (juce::Label::textColourId, colour::textSecondary);
        label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (label);

        value.setText ("0.0", juce::dontSendNotification);
        value.setFont (type::numericSm());
        value.setColour (juce::Label::textColourId, colour::textSecondary);
        value.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (value);
    };

    setUpKnob (eqLow, eqLowLabel, eqLowValue, "LOW");
    setUpKnob (eqMid, eqMidLabel, eqMidValue, "MID");
    setUpKnob (eqHigh, eqHighLabel, eqHighValue, "HIGH");

    eqLow.onValueChange = [this] { if (onEqChanged) onEqChanged (0, static_cast<float> (eqLow.getValue())); };
    eqMid.onValueChange = [this] { if (onEqChanged) onEqChanged (1, static_cast<float> (eqMid.getValue())); };
    eqHigh.onValueChange = [this] { if (onEqChanged) onEqChanged (2, static_cast<float> (eqHigh.getValue())); };

    levelLabel.setText ("LEVEL", juce::dontSendNotification);
    levelLabel.setFont (type::label());
    levelLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    levelLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (levelLabel);

    levelValue.setText ("0.0", juce::dontSendNotification);
    levelValue.setFont (type::numericSm());
    levelValue.setColour (juce::Label::textColourId, colour::textSecondary);
    levelValue.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (levelValue);

    channelFader.setRange (-60.0, 6.0, 0.1);
    channelFader.setValue (0.0, juce::dontSendNotification);
    channelFader.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (channelFader);
    channelFader.onValueChange = [this]
    {
        const auto value = static_cast<float> (channelFader.getValue());
        levelValue.setText (juce::String (value, 1), juce::dontSendNotification);
        if (onGainChanged) onGainChanged (value);
    };

    waveform.setPositionProvider ([this]() -> double
    {
        return deck != nullptr ? deck->getPositionSeconds() : 0.0;
    });

    setAnalysing (false, 0.0f, {});
}

DeckView::~DeckView() = default;

void DeckView::setTrackInfo (const TrackInfo& info, std::shared_ptr<const std::vector<float>> peaksMin,
                             std::shared_ptr<const std::vector<float>> peaksMax)
{
    titleLabel.setText (info.title.isNotEmpty() ? info.title : "NO TRACK", juce::dontSendNotification);
    bpmLabel.setText (info.bpmText(), juce::dontSendNotification);
    keyLabel.setText (info.keyText(), juce::dontSendNotification);
    stateLabel.setText ({}, juce::dontSendNotification);
    analysing = false;

    waveform.setPeaks (std::move (peaksMin), std::move (peaksMax));
    waveform.setTiming (info.bpm, info.firstBeatSeconds, info.durationSeconds);
    playButton.setEnabled (true);
    syncButton.setEnabled (info.bpm > 0.0);

    repaint();
}

void DeckView::setAnalysing (bool isAnalysing, float progress, const juce::String& message)
{
    analysing = isAnalysing;
    analyseProgress = progress;

    stateLabel.setText (isAnalysing ? "ANALYSING  " + juce::String (juce::roundToInt (progress * 100.0f)) + "%"
                                    : message,
                        juce::dontSendNotification);
    stateLabel.setColour (juce::Label::textColourId, colour::textTertiary);

    playButton.setEnabled (! isAnalysing);
    syncButton.setEnabled (! isAnalysing && bpmLabel.getText() != "--");
    repaint();
}

void DeckView::setError (const juce::String& message)
{
    analysing = false;
    stateLabel.setText (message, juce::dontSendNotification);
    stateLabel.setColour (juce::Label::textColourId, colour::stateError);
    waveform.setErrorMessage (message);
    playButton.setEnabled (false);
    syncButton.setEnabled (false);
    repaint();
}

void DeckView::setPlayingState (bool isPlaying)
{
    playButton.setToggleState (isPlaying, juce::dontSendNotification);
    playButton.setButtonText (isPlaying ? "PAUSE" : "PLAY");
}

void DeckView::setRate (double rate)
{
    bpmLabel.setColour (juce::Label::textColourId,
                        std::abs (rate - 1.0) > 0.0005 ? colour::accentSignal : colour::textSecondary);
}

void DeckView::setSyncEnabled (bool canSync)
{
    syncButton.setEnabled (canSync);
}

void DeckView::refreshFromDeck()
{
    if (analysing)
        stateLabel.setText ("ANALYSING  " + juce::String (juce::roundToInt (analyseProgress * 100.0f)) + "%",
                            juce::dontSendNotification);

    waveform.repaint();
}

void DeckView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    g.setColour (colour::surfacePanel);
    g.fillRoundedRectangle (bounds, metrics::radiusMedium);

    g.setColour (colour::lineHighlight);
    g.fillRect (bounds.withHeight (2.0f));

    g.setColour (colour::lineHairline);
    g.drawRoundedRectangle (bounds.reduced (0.5f), metrics::radiusMedium, 1.0f);

    // Deck letter, quiet, top-left of the panel edge.
    g.setColour (colour::textTertiary);
    g.setFont (type::label());
    g.drawText (name, getLocalBounds().reduced (metrics::space3).removeFromTop (metrics::deckHeader)
                          .removeFromLeft (48),
                juce::Justification::centredLeft, false);

    if (dragHighlight)
    {
        g.setColour (colour::surfaceOverlay);
        g.fillRoundedRectangle (bounds, metrics::radiusMedium);
        g.setColour (colour::accentSignal);
        g.drawRoundedRectangle (bounds.reduced (3.0f), metrics::radiusMedium, 2.0f);
        g.setFont (type::label());
        g.drawText ("DROP TO LOAD", getLocalBounds(), juce::Justification::centred, false);
    }
}

void DeckView::paintHeader (juce::Graphics&, juce::Rectangle<int>) {}

void DeckView::resized()
{
    auto bounds = getLocalBounds().reduced (metrics::space3);

    auto header = bounds.removeFromTop (metrics::deckHeader);
    header.removeFromLeft (52);   // gutter for the deck letter drawn in paint()
    auto meta = header.removeFromRight (120);
    bpmLabel.setBounds (meta.removeFromTop (24));
    keyLabel.setBounds (meta);

    titleLabel.setBounds (header);
    stateLabel.setBounds (bounds.removeFromTop (14));

    bounds.removeFromTop (metrics::space1);

    auto waveformArea = bounds.removeFromTop (juce::jmax (metrics::waveformMin, bounds.getHeight() - 64 - 88 - metrics::space3 * 2));
    waveform.setBounds (waveformArea);

    bounds.removeFromTop (metrics::space3);

    auto transportRow = bounds.removeFromTop (64);
    const int buttonWidth = juce::jmin (104, (transportRow.getWidth() - metrics::space3 * 2) / 3);
    loadButton.setBounds (transportRow.removeFromLeft (buttonWidth).withSizeKeepingCentre (buttonWidth, 48));
    transportRow.removeFromLeft (metrics::space3);
    playButton.setBounds (transportRow.removeFromLeft (buttonWidth).withSizeKeepingCentre (buttonWidth, 48));
    transportRow.removeFromLeft (metrics::space3);
    syncButton.setBounds (transportRow.removeFromLeft (buttonWidth).withSizeKeepingCentre (buttonWidth, 48));

    bounds.removeFromTop (metrics::space3);

    auto eqRow = bounds.removeFromTop (88);
    auto faderArea = eqRow.removeFromRight (56);

    const int cellWidth = eqRow.getWidth() / 3;
    auto placeKnob = [&eqRow, cellWidth] (juce::Slider& slider, juce::Label& label, juce::Label& value)
    {
        auto cell = eqRow.removeFromLeft (cellWidth);
        label.setBounds (cell.removeFromTop (12));
        value.setBounds (cell.removeFromBottom (14));
        auto knobArea = cell.withSizeKeepingCentre (44, 44);
        slider.setBounds (knobArea);
    };

    placeKnob (eqLow, eqLowLabel, eqLowValue);
    placeKnob (eqMid, eqMidLabel, eqMidValue);
    placeKnob (eqHigh, eqHighLabel, eqHighValue);

    levelLabel.setBounds (faderArea.removeFromTop (12));
    levelValue.setBounds (faderArea.removeFromBottom (14));
    channelFader.setBounds (faderArea);
}

bool DeckView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& file : files)
        if (file.endsWithIgnoreCase (".wav") || file.endsWithIgnoreCase (".mp3")
            || file.endsWithIgnoreCase (".flac") || file.endsWithIgnoreCase (".aiff")
            || file.endsWithIgnoreCase (".aif") || file.endsWithIgnoreCase (".ogg")
            || file.endsWithIgnoreCase (".m4a"))
            return true;

    return false;
}

void DeckView::fileDragEnter (const juce::StringArray&, int, int)
{
    dragHighlight = true;
    repaint();
}

void DeckView::fileDragExit (const juce::StringArray&)
{
    dragHighlight = false;
    repaint();
}

void DeckView::filesDropped (const juce::StringArray& files, int, int)
{
    dragHighlight = false;
    repaint();

    if (files.isEmpty() || onFileDropped == nullptr)
        return;

    onFileDropped (juce::File (files[0]));
}

} // namespace blendy
