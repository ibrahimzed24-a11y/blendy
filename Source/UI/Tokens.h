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
// The dark theme of Gate 31, taken from its own stylesheet
// (Gate-31-Up/src/app/globals.css, :root[data-theme="dark"]), so the two products
// look like one family and a change is made in one place. Gate 31's dark values:
//   --bg #5F6F94  --bg2 #6A7AA0  --hi #7585AB  --sh #46547A  --inset #55648A
//   --ink #F2F5FA --ink2 #C3CDE3 --accent #4FC8F0 --onacc #14213D --dctl #232B3E
//   --wave #DCE6FA
inline const juce::Colour surfaceBase      { 0xff5f6f94 };   // --bg
inline const juce::Colour surfacePanel     { 0xff6a7aa0 };   // --bg2
inline const juce::Colour surfaceRaised    { 0xff7585ab };   // --hi
inline const juce::Colour surfaceWell      { 0xff46547a };   // --sh, the inset wells
inline const juce::Colour surfaceOverlay   { 0xe655648a };   // --inset, for overlays
inline const juce::Colour surfaceControl   { 0xff232b3e };   // --dctl, dark controls

inline const juce::Colour lineHairline     { 0xff46547a };   // --sh
inline const juce::Colour lineStrong       { 0xff3a4767 };
inline const juce::Colour lineHighlight    { 0xff7585ab };   // --hi, the lit edge

inline const juce::Colour textPrimary      { 0xfff2f5fa };   // --ink
inline const juce::Colour textSecondary    { 0xffc3cde3 };   // --ink2
inline const juce::Colour textTertiary     { 0xffa3b2cc };   // --ink2, one step down
inline const juce::Colour textInverse      { 0xff14213d };   // --onacc

// The accent is spent on active state only: PLAY, SYNC, the live pad, the playhead.
inline const juce::Colour accentSignal     { 0xff4fc8f0 };   // --accent
inline const juce::Colour accentDim        { 0xff2b8fae };   // --accent, sunk into the ground

// The library's selected row, from Gate 31's own highlight.
inline const juce::Colour accentSelection  { 0xffffc400 };

inline const juce::Colour stateWarn        { 0xffffd479 };   // Gate 31's CHECK amber
inline const juce::Colour stateError       { 0xffffb4b4 };   // Gate 31's NOT SURE red

inline const juce::Colour waveUnplayed     { 0xff55648a };   // --inset
inline const juce::Colour wavePlayed       { 0xffdce6fa };   // --wave
inline const juce::Colour waveGrid         { 0x33f2f5fa };
inline const juce::Colour waveGridDownbeat { 0x66f2f5fa };
inline const juce::Colour focusRing        { accentSignal };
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
inline constexpr int libraryMinHeight = 170;
inline constexpr int libraryMaxHeight = 470;
// The library's share of the window, which is what the reference gives it.
// The two full-width waveforms cost height the library used to take, and the deck
// cards under them still have to hold transport, pads and EQ: the library now asks for
// three tenths of the window and gives way entirely when the decks would go under.
inline constexpr float libraryShare = 0.30f;
inline constexpr int libraryMinHeightFloor = 150;
// Two strips, two deck cards, the mixer row and the gaps between them: the height the
// deck block cannot go below, whatever the library wants.
inline constexpr int deckBlockFloor = 470;
inline constexpr int libraryRow = 38;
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

// Gate 31's radii: 22 for a panel, 16 for a big control, 14 for a well, 12 for a
// button. Curves are the interface's shape language, not a decoration on it.
inline constexpr float radiusTiny = 8.0f;
inline constexpr float radiusSmall = 12.0f;
inline constexpr float radiusMedium = 16.0f;
inline constexpr float radiusPanel = 22.0f;
inline constexpr float radiusWell = 14.0f;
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
inline juce::Font numericSm() { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain)); }
}

// Gate 31 builds its depth out of two shadows, a dark one down-right and a light one
// up-left, over a filled surface. Same recipe here so panels read as raised objects.
namespace surfaces
{
inline void shadowedPanel (juce::Graphics& g, juce::Rectangle<int> bounds, float radius,
                           juce::Colour fill = colour::surfacePanel)
{
    const auto r = bounds.toFloat();

    juce::DropShadow (colour::surfaceBase.withAlpha (0.55f), 18, { 8, 8 })
        .drawForRectangle (g, bounds);
    juce::DropShadow (colour::surfaceRaised.withAlpha (0.28f), 14, { -6, -6 })
        .drawForRectangle (g, bounds);

    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (colour::lineHighlight.withAlpha (0.45f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

inline void insetWell (juce::Graphics& g, juce::Rectangle<int> bounds, float radius)
{
    g.setColour (colour::surfaceWell);
    g.fillRoundedRectangle (bounds.toFloat(), radius);
    g.setColour (colour::surfaceControl.withAlpha (0.45f));
    g.drawRoundedRectangle (bounds.toFloat().reduced (0.5f), radius, 1.0f);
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
inline const juce::Colour intro  { 0xff2f6f9f };
inline const juce::Colour build  { 0xffb06a2c };
inline const juce::Colour groove { 0xff2f8f7a };
inline const juce::Colour drop   { 0xff8a4fb0 };
inline const juce::Colour bridge { 0xff4a5568 };
inline const juce::Colour outro  { 0xff3f5f7f };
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
