#pragma once

#include <juce_graphics/juce_graphics.h>

/**
    DESIGN.md tokens as code. This is the only place a colour, size, radius,
    spacing step or duration exists in C++; every UI file cites these and nothing
    else. Adding a token means adding it to DESIGN.md in the same commit.
*/
namespace blendy::tokens
{

namespace colour
{
// Near-black, from his own reference: the ground is almost the colour of the screen off,
// the panels are a step above it, and the separation is carried by a lit top edge and a
// dark bottom edge rather than by fill contrast. On a black ground a shadow is invisible,
// so the edges do the work a shadow does on the old periwinkle.
inline const juce::Colour surfaceBase      { 0xff0a0b0d };   // the ground
inline const juce::Colour surfacePanel     { 0xff14161a };   // panels, cards, pills at rest
inline const juce::Colour surfaceRaised    { 0xff20242b };   // an active pill or a row card
inline const juce::Colour surfaceWell      { 0xff0d0f12 };   // a well cut into a panel
inline const juce::Colour surfaceInset     { 0xff11141a };   // the lane a row card sits on
inline const juce::Colour surfaceRecess    { 0xff07080a };   // the deepest step
inline const juce::Colour surfaceOverlay   { 0xe614161a };
inline const juce::Colour surfaceControl   { 0xff181c22 };   // a lane's own fill

// A raised pill is lit along its top edge and shadowed along its bottom one.
inline const juce::Colour lineHighlight    { 0xff2f353f };   // the light edge
inline const juce::Colour lineHairline     { 0x22ffffff };   // white at 13%, dividers
inline const juce::Colour lineStrong       { 0xff04050a };   // the dark edge
inline const juce::Colour stripe           { 0x2a2b3340 };   // the lane stripes

inline const juce::Colour textPrimary      { 0xfff4f6f9 };
inline const juce::Colour textSecondary    { 0xffaab2bf };
inline const juce::Colour textTertiary     { 0xff737c8a };
inline const juce::Colour textInverse      { 0xff0a0b0d };   // text on the accent fill

// The accent marks state, never fills a block: active labels, the playhead, the tick on
// a knob, the handle on a fader.
inline const juce::Colour accentSignal     { 0xff4fc8f0 };   // --accent
inline const juce::Colour accentDim        { 0xff2b8fae };

// The plugin family. Colour here means "which plugin", and nothing else uses it.
inline const juce::Colour pluginFilter     { 0xff4fc8f0 };   // cyan, Filter Sweep
inline const juce::Colour pluginBass       { 0xff8b7bf0 };   // violet, Bass Swap
inline const juce::Colour pluginEcho       { 0xfff2795b };   // coral, Echo Out
inline const juce::Colour pluginReverb     { 0xffe8c34a };   // yellow, Reverb Wash

inline const juce::Colour stateWarn        { 0xffe8c34a };
inline const juce::Colour stateError       { 0xfff2795b };
inline const juce::Colour stateOk          { 0xff4fc8f0 };

inline const juce::Colour waveUnplayed     { 0xff4a5364 };   // the body of an unplayed bar
inline const juce::Colour wavePlayed       { 0xffe6ecf7 };   // the played part
inline const juce::Colour waveBody         { 0xff4fc8f0 };   // the bar body, cyan
inline const juce::Colour bandBass         { 0xffe8443a };   // red, the low band
inline const juce::Colour bandMid          { 0xff3ecf6b };   // green, the mid band
inline const juce::Colour bandHigh         { 0xff3f7bff };   // blue, the high band
inline const juce::Colour wavePeakCoral    { 0xfff2795b };
inline const juce::Colour wavePeakBlue     { 0xff5b8cf2 };
// The section palette. The one place on the screen allowed to be colourful, so a
// structure can be read at a glance; ordered so that neighbours never sit close in hue.
inline const juce::Colour sectionCyan      { 0xff4fc8f0 };
inline const juce::Colour sectionViolet    { 0xff8b7bf0 };
inline const juce::Colour sectionCoral     { 0xfff2795b };
inline const juce::Colour sectionAmber     { 0xffe8c34a };
inline const juce::Colour sectionGreen     { 0xff59d39b };
inline const juce::Colour sectionMagenta   { 0xffe86bc0 };
inline const juce::Colour sectionBlue      { 0xff5b8cf2 };
inline const juce::Colour sectionNeutral   { 0xff9fafcb };

inline const juce::Colour waveGrid         { 0x33ffffff };
inline const juce::Colour waveGridDownbeat { 0x66ffffff };
inline const juce::Colour focusRing        { accentSignal };

/** One colour per key, taken from the Camelot wheel rather than invented: the hue runs
    with the number, so 8A sits between 7A and 9A the way it does on the wheel and a
    neighbour on the wheel is a neighbour on the screen. The two modes share a hue and
    differ in weight, so 8A and 8B read as the same number in the two modes rather than as
    two unrelated colours. Brightness stays high enough to read on the near-black ground:
    nothing here is darker than 0.72, and the code is printed in the ground colour inside
    the pill so the letters never fight the fill. */
inline juce::Colour keyColour (const juce::String& camelot)
{
    if (camelot.length() < 2)
        return textTertiary;

    const int number = juce::jlimit (1, 12, camelot.getIntValue());
    const bool minor = camelot.endsWithIgnoreCase ("A");
    const float hue = static_cast<float> (number - 1) / 12.0f;

    return juce::Colour::fromHSV (hue, minor ? 0.62f : 0.82f, minor ? 0.78f : 0.96f, 1.0f);
}

}

namespace metrics
{
inline constexpr int windowMinWidth = 1180;
inline constexpr int windowMinHeight = 800;
inline constexpr int topBar = 48;
inline constexpr int statusBar = 28;
// The rack is a mixer column, not a third deck: narrow enough that the two decks
// read as the pair they are, wide enough for the crossfader's throw.
inline constexpr int mixerWidth = 208;
inline constexpr int deckMinWidth = 420;
// Enough for the compact deck layout: waveform, jog, transport, loops, pads and
// the EQ row all at their smaller sizes, with nothing clipped at the bottom.
inline constexpr int deckMinHeight = 360;
// The reference gives the library nearly half the window, so it is allowed to take
// that much and the decks are laid out to fit what is left.

// The library's share of the window, which is what the reference gives it.
// The deck block is laid out from the bottom of the window up (see
// MainComponent::resized): the library gets what the two strips, the two cards and the
// mixer row leave, in whole rows, and never less than its own floor.
inline constexpr int libraryRow = 32;
inline constexpr int libraryHeader = 28;
inline constexpr int libraryChip = 52;          // one order chip in the library strip
inline constexpr int libraryCombo = 96;         // key filter
inline constexpr int libraryComboWide = 104;    // bpm filter
inline constexpr int libraryNewCrate = 74;      // "+ CRATE"
inline constexpr int libraryCrateChip = 26;     // a row's crate button
inline constexpr int libraryRail = 156;         // the playlist rail down the left
inline constexpr int libraryRailRow = 26;       // one playlist in the rail
inline constexpr int libraryRailCaption = 18;   // the PLAYLISTS caption above it
inline constexpr int deckHeader = 48;
inline constexpr int waveformMin = 120;
inline constexpr int transport = 56;
inline constexpr int eqBlock = 104;
inline constexpr int controlMin = 44;
inline constexpr int hairline = 1;
inline constexpr int highlight = 2;

inline constexpr int space1 = 4;
inline constexpr int space2 = 8;
inline constexpr int space3 = 12;
inline constexpr int space4 = 16;
inline constexpr int space5 = 24;
inline constexpr int space6 = 32;

// Gate 31's radii: --r is 10 for a panel, 8 for a button, 16 for a pad. Curves are the
// interface's shape language, not a decoration on it.
inline constexpr float radiusTiny = 8.0f;
inline constexpr float radiusSmall = 14.0f;    // a chip
inline constexpr float radiusMedium = 18.0f;   // a card
inline constexpr float radiusPanel = 22.0f;    // a panel
inline constexpr float radiusWell = 14.0f;
inline constexpr float radiusPad = 16.0f;
inline constexpr float radiusPill = 999.0f;
}

namespace type
{
// A scale with real steps, not four sizes a pixel apart. He read the old one as
// "very difficult visually": the most-used size was ten pixels, the deck title was
// fifteen, and every control carried the same weight, so nothing led the eye.
// The steps are 26 / 17 / 14 / 11, and the readouts sit on their own track.
inline juce::Font display()   { return juce::Font (juce::FontOptions (30.0f, juce::Font::plain)); }
inline juce::Font title()     { return juce::Font (juce::FontOptions (20.0f, juce::Font::plain)); }
inline juce::Font body()      { return juce::Font (juce::FontOptions (14.0f, juce::Font::plain)); }
inline juce::Font label()     { return juce::Font (juce::FontOptions (11.0f, juce::Font::bold)); }
inline juce::Font numericLg() { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 30.0f, juce::Font::plain)); }
inline juce::Font numericSm() { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain)); }
}

// The component language of the photos: soft pills on a striped ground, panels that are
// one step lighter than the ground with a lit top edge and a shadow under them, and
// lanes that carry fine vertical stripes.
namespace surfaces
{
inline void panel (juce::Graphics& g, juce::Rectangle<int> bounds, float radius,
                   juce::Colour fill = colour::surfacePanel)
{
    const auto r = bounds.toFloat();

    juce::DropShadow (colour::surfaceRecess.withAlpha (0.55f), 18, { 0, 7 })
        .drawForRectangle (g, bounds);

    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);

    // A raised slab: lit along the top edge, shadowed along the bottom one.
    g.setColour (colour::lineHighlight.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    g.setColour (colour::surfaceRecess.withAlpha (0.45f));
    g.drawRoundedRectangle (r.reduced (1.5f), radius - 1.0f, 1.0f);
}

/** The lane texture: 1 px vertical stripes over whatever the lane already holds. */
inline void stripes (juce::Graphics& g, juce::Rectangle<int> bounds, float radius,
                     int spacing = 7, juce::Colour ink = colour::stripe)
{
    if (bounds.getWidth() < 8 || bounds.getHeight() < 4)
        return;

    juce::Path clip;
    clip.addRoundedRectangle (bounds.toFloat(), radius);

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (clip);

    g.setColour (ink);

    for (int x = bounds.getX() + spacing; x < bounds.getRight(); x += spacing)
        g.fillRect (juce::Rectangle<int> (x, bounds.getY(), 1, bounds.getHeight()));
}

inline void well (juce::Graphics& g, juce::Rectangle<int> bounds, float radius)
{
    const auto r = bounds.toFloat();

    g.setColour (colour::surfaceWell);
    g.fillRoundedRectangle (r, radius);

    // The inverse of a panel: shadowed along the top, lit along the bottom, so it
    // reads as cut into the surface rather than laid on it.
    g.setColour (colour::surfaceRecess.withAlpha (0.9f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    g.setColour (colour::lineHighlight.withAlpha (0.3f));
    g.drawRoundedRectangle (r.reduced (1.5f), radius - 1.0f, 1.0f);
}

/** A plugin chip: a pill with a 3 px edge in the plugin's own colour. */
inline void pluginChip (juce::Graphics& g, juce::Rectangle<int> bounds, juce::Colour tint,
                        const juce::String& title, const juce::String& detail)
{
    const auto r = bounds.toFloat();
    const float radius = juce::jmin (r.getHeight() * 0.5f, 18.0f);

    g.setColour (colour::surfacePanel);
    g.fillRoundedRectangle (r, radius);

    juce::Path clip;
    clip.addRoundedRectangle (r, radius);

    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (clip);
        g.setColour (tint);
        g.fillRect (juce::Rectangle<float> (r.getX(), r.getY(), 3.0f, r.getHeight()));
    }

    auto text = bounds.reduced (12, 4);
    g.setColour (colour::textPrimary);
    g.setFont (type::body());
    g.drawText (title, text.removeFromTop (text.getHeight() / 2), juce::Justification::centredLeft, true);
    g.setColour (colour::textSecondary);
    g.setFont (type::label());
    g.drawText (detail, text, juce::Justification::centredLeft, true);
}
} // namespace surfaces

namespace motion
{
inline constexpr int fastMs = 120;
inline constexpr int baseMs = 180;
inline constexpr int slowMs = 320;
}

/** One colour per section name, in one place: the waveform band, the section meter
    and that section's cue marks all read from here, so a section cannot be one
    colour on the waveform and another on the pad. */
namespace section
{
// Derived from the dark palette rather than introduced: the accent's cyan for the
// groove, the warning amber for the build, the good green for the drop, and two steps of
// the same blue for the ends. They sit on the near-black well, so they carry enough
// light to be read as colour and not as shadow.
inline const juce::Colour intro  { 0xff3e8fd0 };
inline const juce::Colour build  { 0xffd08a3c };
inline const juce::Colour groove { 0xff35c08a };
inline const juce::Colour drop   { 0xffa468d8 };
inline const juce::Colour bridge { 0xff5a6a82 };
inline const juce::Colour outro  { 0xff4e7aa8 };
}

inline juce::Colour sectionColour (const juce::String& name)
{
    if (name == "Intro")  return section::intro;
    if (name == "Build")  return section::build;
    if (name == "Groove") return section::groove;
    if (name == "Drop")   return section::drop;
    if (name == "Break")  return section::bridge;
    if (name == "Outro")  return section::outro;

    return colour::textTertiary;
}

} // namespace blendy::tokens
