#include "UI/BlendyLookAndFeel.h"

#include <cmath>

namespace blendy
{

using namespace tokens;

BlendyLookAndFeel::BlendyLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, colour::surfaceBase);

    // An open dropdown is the same pill language: a panel in --bg2, the row under the
    // pointer a step lighter, and the selected row ticked in the accent.
    setColour (juce::PopupMenu::backgroundColourId, colour::surfacePanel);
    setColour (juce::PopupMenu::textColourId, colour::textPrimary);
    setColour (juce::PopupMenu::headerTextColourId, colour::textSecondary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colour::surfaceRaised);
    setColour (juce::PopupMenu::highlightedTextColourId, colour::accentSignal);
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
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
    const float diameter = juce::jmin (area.getWidth(), area.getHeight());
    const auto well = juce::Rectangle<float> (diameter, diameter).withCentre (area.getCentre());
    const auto centre = well.getCentre();
    const float radius = diameter * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // A real mixer knob: a recessed circular well with a printed scale around it, a raised
    // cap inside the well, and a pointer that reads against the scale. At fourteen pixels
    // the well and the cap were invisible and the control read as a tick.
    g.setColour (colour::surfaceRecess.withAlpha (0.85f));
    g.fillEllipse (well);
    g.setColour (colour::lineHighlight.withAlpha (0.22f));
    g.drawEllipse (well.reduced (0.5f), 1.0f);

    // The printed scale: eleven marks over the knob's throw, the centre one longer.
    {
        const int marks = 11;
        for (int i = 0; i < marks; ++i)
        {
            const float t = static_cast<float> (i) / (marks - 1);
            const float a = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
            const bool centreMark = (i == (marks - 1) / 2);
            const float inner = radius * (centreMark ? 0.70f : 0.78f);
            const float outer = radius * 0.92f;

            g.setColour (centreMark ? colour::textSecondary.withAlpha (0.8f)
                                    : colour::lineHighlight.withAlpha (0.35f));
            g.drawLine (centre.x + std::sin (a) * inner, centre.y - std::cos (a) * inner,
                        centre.x + std::sin (a) * outer, centre.y - std::cos (a) * outer,
                        centreMark ? 1.6f : 1.0f);
        }
    }

    // The cap: raised, lit on its top edge, shadowed under it, so it sits inside the well.
    const auto cap = juce::Rectangle<float> (radius * 1.28f, radius * 1.28f).withCentre (centre);
    g.setColour (colour::surfaceRaised);
    g.fillEllipse (cap);
    g.setColour (colour::lineHighlight.withAlpha (0.75f));
    g.drawEllipse (cap.reduced (0.5f), 1.0f);
    g.setColour (colour::surfaceRecess.withAlpha (0.5f));
    g.drawEllipse (cap.reduced (1.5f), 1.0f);

    juce::Path pointer;
    pointer.startNewSubPath (centre.x, centre.y - radius * 0.10f);
    pointer.lineTo (centre.x, centre.y - radius * 0.58f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle, centre.x, centre.y));
    g.setColour (slider.isEnabled() ? colour::accentSignal : colour::textTertiary);
    g.strokePath (pointer, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved,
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

        // A channel fader in a deck card is short: a 24 by 14 cap on a 40 px slot is a box
        // with a tab under it, which reads as an empty placeholder rather than a fader. A
        // smaller cap with two grip lines reads as something you push.
        const bool tight = area.getHeight() < 60.0f;
        const auto cap = juce::Rectangle<float> (tight ? 16.0f : 24.0f, tight ? 10.0f : 14.0f)
                             .withCentre ({ static_cast<float> (area.getCentreX()), sliderPos });
        g.setColour (colour::surfaceRaised);
        g.fillRect (cap);
        g.setColour (colour::lineStrong);
        g.drawRect (cap, 1.0f);

        g.setColour (colour::lineHighlight.withAlpha (0.7f));

        for (int line = 0; line < 2; ++line)
        {
            const float y = cap.getCentreY() + (line == 0 ? -1.5f : 1.5f);
            g.fillRect (juce::Rectangle<float> (cap.getWidth() - 6.0f, 1.0f)
                            .withCentre ({ cap.getCentreX(), y }));
        }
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
                        .withCentre ({ static_cast<float> (slot.getCentreX()), static_cast<float> (slot.getCentreY()) }));

        const auto cap = juce::Rectangle<float> (28.0f, 16.0f)
                             .withCentre ({ sliderPos, static_cast<float> (area.getCentreY()) });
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

    // Every control is a pill: radius half its height, --bg2 fill, a lit edge along the
    // top, a --sh edge along the bottom, and a soft shadow under it.
    const float radius = juce::jmin (bounds.getHeight() * 0.5f, 18.0f);

    juce::Colour fill = backgroundColour;

    if (button.getToggleState())
    {
        // A toggled button is a raised pill, unless the thing it represents has a colour of
        // its own. A hot cue pad that marks a section carries that section's colour, and
        // overriding it here was why every set pad drew the same grey: the tint was set on
        // the button and then thrown away by this line.
        const auto tint = button.getProperties().getWithDefault ("tint", juce::var());

        fill = tint.isVoid() ? colour::surfaceRaised
                             : juce::Colour (static_cast<juce::int64> (tint));
    }
    else if (shouldDrawButtonAsDown)
        fill = backgroundColour.darker (0.12f);
    else if (shouldDrawButtonAsHighlighted)
        fill = backgroundColour.brighter (0.06f);

    juce::DropShadow (colour::surfaceWell.withAlpha (0.55f), 8, { 0, 3 })
        .drawForRectangle (g, button.getLocalBounds());

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, radius);

    // A lit edge above, a shadowed edge below: the pill reads as pressed out of the panel.
    g.setColour (colour::lineHighlight);
    g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);
    g.setColour (colour::lineStrong.withAlpha (0.85f));
    g.drawRoundedRectangle (bounds.reduced (1.5f), radius - 1.0f, 1.0f);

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
        // An active pill is one step lighter and says so in the accent, the way A OUT and
        // HIGH-PASS do. It is never a saturated block.
        textColour = colour::accentSignal;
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
    const float radius = juce::jmin (bounds.getHeight() * 0.5f, 18.0f);

    g.setColour (colour::surfacePanel);
    g.fillRoundedRectangle (bounds, radius);
    g.setColour (colour::lineHighlight);
    g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);

    // One edge, not two. The second stroke read as a focus ring drawn round every box, and
    // in the status bar it made the output device look permanently selected.
    //
    // And a chevron, because without one a box that opens a list looks exactly like a box
    // you type into, which is what the learn target looked like beside the search field.
    {
        const float cx = bounds.getRight() - 14.0f;
        const float cy = bounds.getCentreY();
        juce::Path chevron;
        chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
        chevron.lineTo (cx, cy + 2.0f);
        chevron.lineTo (cx + 4.0f, cy - 2.0f);

        g.setColour (box.findColour (juce::ComboBox::arrowColourId)
                         .withAlpha (box.isEnabled() ? 1.0f : 0.4f));
        g.strokePath (chevron, juce::PathStrokeType (1.4f));
    }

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

void BlendyLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    const auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat();

    juce::DropShadow (colour::surfaceWell.withAlpha (0.6f), 18, { 0, 8 })
        .drawForRectangle (g, { 0, 0, width, height });

    g.setColour (colour::surfacePanel);
    g.fillRoundedRectangle (bounds, metrics::radiusMedium);
    g.setColour (colour::lineHighlight);
    g.drawRoundedRectangle (bounds.reduced (0.5f), metrics::radiusMedium, 1.0f);
}

void BlendyLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                                           bool isSeparator, bool isActive, bool isHighlighted,
                                           bool isTicked, bool hasSubMenu, const juce::String& text,
                                           const juce::String& shortcutKeyText,
                                           const juce::Drawable* icon, const juce::Colour* textColour)
{
    if (isSeparator)
    {
        g.setColour (colour::lineHairline);
        g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }

    auto row = area.reduced (6, 2);

    if (isHighlighted)
    {
        g.setColour (colour::surfaceRaised);
        g.fillRoundedRectangle (row.toFloat(), metrics::radiusTiny);
    }

    auto textArea = row.reduced (10, 0);

    if (isTicked)
    {
        // The tick: a small path in the accent at the left of the row.
        const auto tick = textArea.removeFromLeft (20).toFloat();
        textArea.removeFromLeft (4);
        juce::Path path;
        path.startNewSubPath (tick.getX() + 2.0f, tick.getCentreY());
        path.lineTo (tick.getCentreX() - 1.0f, tick.getBottom() - 4.0f);
        path.lineTo (tick.getRight() - 2.0f, tick.getY() + 4.0f);
        g.setColour (colour::accentSignal);
        g.strokePath (path, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
    }

    if (hasSubMenu)
        textArea.removeFromRight (14);

    juce::Colour ink = colour::textPrimary;

    if (textColour != nullptr)
        ink = *textColour;
    else if (! isActive)
        ink = colour::textTertiary;
    else if (isHighlighted)
        ink = colour::accentSignal;

    g.setColour (ink);
    g.setFont (type::body());
    g.drawText (text, textArea, juce::Justification::centredLeft, true);

    if (shortcutKeyText.isNotEmpty())
    {
        g.setColour (colour::textTertiary);
        g.setFont (type::label());
        g.drawText (shortcutKeyText, row.reduced (10, 0), juce::Justification::centredRight, true);
    }

    juce::ignoreUnused (icon);
}

} // namespace blendy
