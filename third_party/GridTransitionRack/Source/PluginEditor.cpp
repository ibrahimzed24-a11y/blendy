#include "PluginEditor.h"

namespace
{
const juce::Colour bgColour      { 0xff0a0a10 };
const juce::Colour panelColour   { 0xff14141f };
const juce::Colour cyanAccent    { 0xff00f0ff };
const juce::Colour magentaAccent { 0xffe024c3 };
const juce::Colour textPrimary   { 0xfff2f4f8 };
const juce::Colour textMuted     { 0xff8a8fa8 };
}

void CyberKnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                             float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                             juce::Slider&)
{
    const float radius = static_cast<float> (juce::jmin (width, height)) * 0.42f;
    const float cx = static_cast<float> (x) + static_cast<float> (width) * 0.5f;
    const float cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Outer track
    juce::Path track;
    track.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (juce::Colour (0xff232336));
    g.strokePath (track, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active neon arc
    if (sliderPos > 0.001f)
    {
        juce::Path activeArc;
        activeArc.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, angle, true);
        g.setGradientFill (juce::ColourGradient (cyanAccent, cx - radius, cy, magentaAccent, cx + radius, cy, false));
        g.strokePath (activeArc, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Inner dial
    const float innerR = radius * 0.74f;
    g.setColour (panelColour);
    g.fillEllipse (cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f);
    g.setColour (cyanAccent.withAlpha (0.35f));
    g.drawEllipse (cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f, 1.5f);

    // Pointer
    juce::Path pointer;
    pointer.addRoundedRectangle (-2.5f, -innerR * 0.85f, 5.0f, innerR * 0.35f, 2.0f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
    g.setColour (textPrimary);
    g.fillPath (pointer);
}

GridTransitionAudioProcessorEditor::GridTransitionAudioProcessorEditor (GridTransitionAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (620, 440);

    macroSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    macroSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    macroSlider.setLookAndFeel (&knobLaf);
    addAndMakeVisible (macroSlider);
    macroAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "macro", macroSlider);

    gridBox.addItem ("4 BEATS", 1);
    gridBox.addItem ("8 BEATS", 2);
    gridBox.addItem ("16 BEATS", 3);
    addAndMakeVisible (gridBox);
    gridAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "gridBeats", gridBox);

    triggerButton.setColour (juce::TextButton::buttonColourId, cyanAccent.withAlpha (0.18f));
    triggerButton.setColour (juce::TextButton::textColourOffId, cyanAccent);
    triggerButton.onClick = [this] { audioProcessor.requestQuantizedTrigger(); };
    addAndMakeVisible (triggerButton);

    tapeStopButton.setColour (juce::ToggleButton::textColourId, magentaAccent);
    addAndMakeVisible (tapeStopButton);

    advancedToggle.setColour (juce::TextButton::buttonColourId, panelColour);
    advancedToggle.setColour (juce::TextButton::textColourOffId, textMuted);
    advancedToggle.onClick = [this]
    {
        showAdvanced = ! showAdvanced;
        setSize (620, showAdvanced ? 560 : 440);
        resized();
    };
    addAndMakeVisible (advancedToggle);

    for (size_t i = 0; i < modeButtons.size(); ++i)
    {
        modeButtons[i].setButtonText (modeNames[static_cast<int> (i)]);
        modeButtons[i].onClick = [this, i]
        {
            if (auto* param = audioProcessor.apvts.getParameter ("mode"))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (static_cast<float> (i) / 4.0f);
                param->endChangeGesture();
            }
            updateModeButtonStyles();
        };
        addAndMakeVisible (modeButtons[i]);
    }

    auto setupAdvSlider = [this] (juce::Slider& s, juce::Label& l, const juce::String& name,
                                  const juce::String& paramId,
                                  std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& att)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 20);
        addChildComponent (s);
        l.setText (name, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, textMuted);
        addChildComponent (l);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (audioProcessor.apvts, paramId, s);
    };

    setupAdvSlider (filterDepthSlider, filterLabel, "Filter", "filterDepth", filterAtt);
    setupAdvSlider (delayDepthSlider,  delayLabel,  "Delay",  "delayDepth",  delayAtt);
    setupAdvSlider (reverbDepthSlider, reverbLabel, "Reverb", "reverbDepth", reverbAtt);
    setupAdvSlider (widthDepthSlider,  widthLabel,  "Width",  "widthDepth",  widthAtt);

    updateModeButtonStyles();
    startTimerHz (30);
}

GridTransitionAudioProcessorEditor::~GridTransitionAudioProcessorEditor()
{
    macroSlider.setLookAndFeel (nullptr);
    stopTimer();
}

void GridTransitionAudioProcessorEditor::updateModeButtonStyles()
{
    const int currentMode = static_cast<int> (audioProcessor.apvts.getRawParameterValue ("mode")->load());
    for (size_t i = 0; i < modeButtons.size(); ++i)
    {
        const bool selected = (static_cast<int> (i) == currentMode);
        modeButtons[i].setColour (juce::TextButton::buttonColourId, selected ? cyanAccent.withAlpha (0.25f) : panelColour);
        modeButtons[i].setColour (juce::TextButton::textColourOffId, selected ? cyanAccent : textMuted);
    }
}

void GridTransitionAudioProcessorEditor::timerCallback()
{
    liveProgress = audioProcessor.uiMacroProgress.load (std::memory_order_relaxed);
    liveBpm = audioProcessor.uiCurrentBpm.load (std::memory_order_relaxed);
    liveAutoActive = audioProcessor.uiAutoActive.load (std::memory_order_relaxed);
    liveWaiting = audioProcessor.uiWaitingQuantize.load (std::memory_order_relaxed);

    if (liveAutoActive)
        triggerButton.setButtonText ("BUILDING...");
    else if (liveWaiting)
        triggerButton.setButtonText ("QUANTIZING...");
    else
        triggerButton.setButtonText ("TRIGGER DROP");

    repaint();
}

void GridTransitionAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (bgColour);

    // Header bar
    g.setColour (panelColour);
    g.fillRoundedRectangle (16.0f, 16.0f, static_cast<float> (getWidth() - 32), 52.0f, 10.0f);

    g.setColour (textPrimary);
    g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    g.drawText ("GRID TRANSITION & DROP RACK", 28, 22, 300, 22, juce::Justification::centredLeft);

    g.setColour (cyanAccent);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("SYNCED: " + juce::String (liveBpm, 1) + " BPM", 28, 44, 200, 16, juce::Justification::centredLeft);

    // Live beat progress bar
    const float barX = 24.0f;
    const float barY = 312.0f;
    const float barW = static_cast<float> (getWidth() - 48);
    g.setColour (panelColour);
    g.fillRoundedRectangle (barX, barY, barW, 10.0f, 5.0f);

    if (liveProgress > 0.001f)
    {
        g.setGradientFill (juce::ColourGradient (cyanAccent, barX, barY, magentaAccent, barX + barW, barY, false));
        g.fillRoundedRectangle (barX, barY, barW * liveProgress, 10.0f, 5.0f);
    }

    // Center percentage readout
    g.setColour (textPrimary);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    const int pct = static_cast<int> (std::round (liveProgress * 100.0f));
    g.drawText (juce::String (pct) + "%", getWidth() / 2 - 40, 272, 80, 20, juce::Justification::centred);
}

void GridTransitionAudioProcessorEditor::resized()
{
    gridBox.setBounds (getWidth() - 280, 26, 110, 32);
    triggerButton.setBounds (getWidth() - 160, 26, 132, 32);

    macroSlider.setBounds (getWidth() / 2 - 105, 84, 210, 210);

    tapeStopButton.setBounds (24, 170, 115, 32);
    advancedToggle.setBounds (getWidth() - 139, 170, 115, 32);

    const int btnW = (getWidth() - 48 - 32) / 5;
    for (int i = 0; i < 5; ++i)
        modeButtons[static_cast<size_t> (i)].setBounds (24 + i * (btnW + 8), 344, btnW, 38);

    const bool vis = showAdvanced;
    filterDepthSlider.setVisible (vis); filterLabel.setVisible (vis);
    delayDepthSlider.setVisible (vis);  delayLabel.setVisible (vis);
    reverbDepthSlider.setVisible (vis); reverbLabel.setVisible (vis);
    widthDepthSlider.setVisible (vis);  widthLabel.setVisible (vis);

    if (vis)
    {
        auto placeRow = [] (int y, juce::Label& l, juce::Slider& s)
        {
            l.setBounds (24, y, 70, 24);
            s.setBounds (100, y, 496, 24);
        };
        placeRow (404, filterLabel, filterDepthSlider);
        placeRow (438, delayLabel,  delayDepthSlider);
        placeRow (472, reverbLabel, reverbDepthSlider);
        placeRow (506, widthLabel,  widthDepthSlider);
    }
}
