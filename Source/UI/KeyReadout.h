#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "UI/Tokens.h"

namespace blendy::keyreadout
{

/**
    Draws a key the way the deck header draws it: "G# min   1A", right aligned.

    The accidental is its own run, larger and lifted, because at eleven pixels in the
    default monospaced face the two crossbars of a sharp sit about three pixels apart
    and collapse into an F - which is exactly what the deck read back to him on a real
    track ("GF min" for G sharp minor, Camelot 1A). Shrinking the label to make the
    glyph fit would make every other character harder to read; the sharp gets its own
    size instead.
*/
inline void paint (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& name,
                   const juce::String& camelot, juce::Colour nameColour, juce::Colour codeColour)
{
    if (bounds.isEmpty())
        return;

    // The Camelot code carries the key's own colour, the same one the library row uses,
    // so the deck and the list agree about a key at a glance.
    const auto keyInk = camelot.length() >= 2 ? tokens::colour::keyColour (camelot) : codeColour;

    if (name.isEmpty() || name == "--")
    {
        g.setColour (codeColour);
        g.setFont (tokens::type::numericSm());
        g.drawText ("--", bounds, juce::Justification::centredRight, false);
        return;
    }

    const auto root = name.substring (0, 1);
    const bool hasAccidental = name.length() > 1 && name[1] == '#';
    const auto accidental = hasAccidental ? juce::String ("#") : juce::String();
    const auto tail = name.substring (hasAccidental ? 2 : 1);

    const auto small = tokens::type::numericSm();

    // A larger size for the sharp alone. Fourteen pixels puts its crossbars five
    // apart, which survives a photograph of a screen.
    const auto sharp = juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                                      14.0f, juce::Font::plain));

    // The box is not always wide enough for the name and the code together: at forty-four
    // pixels "A min 8A" was drawn as "min 8A", with the root clipped off the left edge.
    // When the whole thing does not fit, the code is what a DJ mixes by, so the code is
    // what is drawn.
    const auto fullWidth = small.getStringWidthFloat (name) + 8.0f + small.getStringWidthFloat (camelot);

    if (fullWidth > static_cast<float> (bounds.getWidth()))
    {
        g.setColour (keyInk);
        g.setFont (small);
        g.drawText (camelot, bounds, juce::Justification::centredRight, false);
        return;
    }

    const float rootWidth = small.getStringWidthFloat (root);
    const float sharpWidth = hasAccidental ? sharp.getStringWidthFloat (accidental) + 1.0f : 0.0f;
    const float tailWidth = small.getStringWidthFloat (tail);
    const float gap = 8.0f;
    const float codeWidth = small.getStringWidthFloat (camelot);

    float x = static_cast<float> (bounds.getRight()) - (rootWidth + sharpWidth + tailWidth + gap + codeWidth);

    const auto line = bounds.toFloat().withHeight (static_cast<float> (bounds.getHeight()));
    const float baselineY = line.getCentreY() + small.getAscent() * 0.5f - 1.0f;

    g.setColour (nameColour);
    g.setFont (small);
    g.drawSingleLineText (root, juce::roundToInt (x), juce::roundToInt (baselineY));

    x += rootWidth;

    if (hasAccidental)
    {
        // Lifted a pixel so the larger glyph sits on the same baseline as the letter
        // beside it instead of hanging below it.
        g.setFont (sharp);
        g.drawSingleLineText (accidental, juce::roundToInt (x), juce::roundToInt (baselineY - 1.0f));
        x += sharpWidth;
    }

    g.setFont (small);
    g.drawSingleLineText (tail, juce::roundToInt (x), juce::roundToInt (baselineY));
    x += tailWidth + gap;

    g.setColour (keyInk);
    g.drawSingleLineText (camelot, juce::roundToInt (x), juce::roundToInt (baselineY));
}

} // namespace blendy::keyreadout
