#include "UI/BlendyLookAndFeel.h"

namespace blendy
{

using namespace tokens;

BlendyLookAndFeel::BlendyLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, colour::surfaceBase);
    setColour (juce::Label::textColourId, colour::textPrimary);
    setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    setColour (juce::TextButton::textColourOffId, colour::textSecondary);
    setColour (juce::TextButton::textColourOnId, colour::textInverse);
    // A toggle that does not set its own "on" colour is outlined in this one, and its
    // label wears it too. Left at the inherited default the outline and the word were
    // both the same dark grey as the button, so the selected transition length read as
    // an empty box: every length button showed its number except the one in force.
    setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
    setColour (juce::ComboBox::backgroundColourId, colour::surfaceRaised);
    setColour (juce::ComboBox::textColourId, colour::textPrimary);
    setColour (juce::ComboBox::outlineColourId, colour::lineStrong);
    setColour (juce::ComboBox::arrowColourId, colour::textSecondary);
    setColour (juce::PopupMenu::backgroundColourId, colour::surfacePanel);
    setColour (juce::PopupMenu::textColourId, colour::textPrimary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colour::accentSignal);
    setColour (juce::PopupMenu::highlightedTextColourId, colour::textInverse);
    setColour (juce::Slider::textBoxTextColourId, colour::textPrimary);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::FileChooserDialogBox::titleTextColourId, colour::textPrimary);
}

void BlendyLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                          float sliderPos, float rotaryStartAngle,
                                          float rotaryEndAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
    const float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto circle = juce::Rectangle<float> (diameter, diameter).withCentre (bounds.getCentre());
    const float radius = diameter * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    g.setColour (colour::surfaceRaised);
    g.fillEllipse (circle);
    g.setColour (colour::lineStrong);
    g.drawEllipse (circle, 1.0f);

    // Value arc from 12 o'clock.
    juce::Path arc;
    const float midAngle = (rotaryStartAngle + rotaryEndAngle) * 0.5f;
    arc.addCentredArc (circle.getCentreX(), circle.getCentreY(), radius - 3.0f, radius - 3.0f,
                       0.0f, midAngle, angle, true);
    g.setColour (slider.isEnabled() ? colour::accentSignal : colour::textTertiary);
    g.strokePath (arc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    // Pointer.
    const auto centre = circle.getCentre();
    juce::Path pointer;
    pointer.startNewSubPath (centre.x, centre.y - radius * 0.35f);
    pointer.lineTo (centre.x, centre.y - radius * 0.88f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle, centre.x, centre.y));
    g.setColour (colour::textPrimary);
    g.strokePath (pointer, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
}

void BlendyLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                          float sliderPos, float minSliderPos, float maxSliderPos,
                                          juce::Slider::SliderStyle style, juce::Slider& slider)
{
    juce::ignoreUnused (minSliderPos, maxSliderPos);

    const bool vertical = (style == juce::Slider::LinearVertical);
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();

    if (vertical)
    {
        const auto slot = juce::Rectangle<float> (4.0f, area.getHeight()).withCentre (area.getCentre());
        g.setColour (colour::surfaceWell);
        g.fillRect (slot);
        g.setColour (colour::lineStrong);
        g.drawRect (slot, 1.0f);

        const auto cap = juce::Rectangle<float> (24.0f, 14.0f)
                             .withCentre ({ area.getCentreX(), sliderPos });
        g.setColour (colour::surfaceRaised);
        g.fillRect (cap);
        g.setColour (colour::lineStrong);
        g.drawRect (cap, 1.0f);
    }
    else
    {
        const auto slot = juce::Rectangle<float> (area.getWidth(), 4.0f).withCentre (area.getCentre());
        g.setColour (colour::surfaceWell);
        g.fillRect (slot);
        g.setColour (colour::lineStrong);
        g.drawRect (slot, 1.0f);

        // Centre detent.
        g.setColour (colour::lineStrong);
        g.fillRect (juce::Rectangle<float> (1.0f, slot.getHeight() + 6.0f)
                        .withCentre ({ slot.getCentreX(), slot.getCentreY() }));

        const auto cap = juce::Rectangle<float> (28.0f, 16.0f)
                             .withCentre ({ sliderPos, area.getCentreY() });
        g.setColour (colour::surfaceRaised);
        g.fillRect (cap);
        g.setColour (colour::lineStrong);
        g.drawRect (cap, 1.0f);

        juce::ignoreUnused (slider);
    }
}

void BlendyLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                              const juce::Colour& backgroundColour,
                                              bool shouldDrawButtonAsHighlighted,
                                              bool shouldDrawButtonAsDown)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const auto radius = metrics::radiusSmall;

    juce::Colour fill = backgroundColour;
    const auto onColour = button.findColour (juce::TextButton::buttonOnColourId);

    // Colour is spent on almost nothing, the way Gate 31 spends it: only a control that
    // is actually running something (PLAY while the deck plays, RECORD while it records)
    // fills with the accent. Everything else is a dark chip with a hairline border, and
    // an active one is marked with a 2 px accent underline.
    const bool loudWhenOn = onColour == colour::accentSignal
                            && static_cast<bool> (button.getProperties().getWithDefault ("loud", false));

    if (button.getToggleState())
        fill = loudWhenOn ? onColour : colour::surfaceRaised;
    else if (shouldDrawButtonAsDown)
        fill = backgroundColour.darker (0.25f);
    else if (shouldDrawButtonAsHighlighted)
        fill = backgroundColour.brighter (0.08f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, radius);

    // One border, and no straight highlight across the top: on a rounded button that
    // line sticks out past the curve and reads as a second, ghosted control.
    g.setColour (colour::lineStrong);
    g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);

    if (button.getToggleState() && ! loudWhenOn)
    {
        g.setColour (colour::accentSignal);
        g.fillRect (bounds.withTrimmedLeft (3.0f).withTrimmedRight (3.0f)
                          .removeFromBottom (2.0f));
    }

    if (button.hasKeyboardFocus (true))
    {
        g.setColour (colour::focusRing);
        g.drawRoundedRectangle (bounds.reduced (2.0f), radius, 2.0f);
    }
}

void BlendyLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                        bool, bool)
{
    auto textColour = button.findColour (button.getToggleState()
                                             ? juce::TextButton::textColourOnId
                                             : juce::TextButton::textColourOffId);

    if (button.getToggleState())
    {
        const auto onColour = button.findColour (juce::TextButton::buttonOnColourId);
        const bool loudWhenOn = onColour == colour::accentSignal
                                && static_cast<bool> (button.getProperties().getWithDefault ("loud", false));

        // A filled toggle is filled in the accent, so its label has to be the dark
        // inverse or the word disappears into the fill. A quiet toggle keeps light text
        // on its dark chip.
        textColour = loudWhenOn ? colour::textInverse : colour::textPrimary;
    }

    g.setColour (textColour);
    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (2, 0),
                      juce::Justification::centred, 1, 0.9f);
}

juce::Font BlendyLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    juce::ignoreUnused (buttonHeight);
    return type::label();
}

void BlendyLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                      int, int, int, int, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat();
    g.setColour (colour::surfaceRaised);
    g.fillRoundedRectangle (bounds, metrics::radiusSmall);
    g.setColour (colour::lineStrong);
    g.drawRoundedRectangle (bounds.reduced (0.5f), metrics::radiusSmall, 1.0f);

    if (box.hasKeyboardFocus (true))
    {
        g.setColour (colour::focusRing);
        g.drawRoundedRectangle (bounds.reduced (2.0f), metrics::radiusSmall, 2.0f);
    }
}

juce::Font BlendyLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return type::label();
}

} // namespace blendy
