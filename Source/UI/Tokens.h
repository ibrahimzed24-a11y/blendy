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
// (gate-31-up.vercel.app/_next/static/css/6e329bc8d5e2b340.css, the
// :root[data-theme="dark"] block that wins). Its values:
//   --bg #0E1013  --panel #16191E  --raise #1F242B  --recess #0B0E12
//   --well #12161B --inset #101317  --hi #1F242B  --sh #070809
//   --ink #F2F5FA --ink2 #8A93A3  --accent #4FC8F0  --onacc #0B1016
//   --wave #DCE6FA  --line rgba(255,255,255,.07)  --line2 rgba(255,255,255,.14)
//   --warn #E8A13A  --bad #E2557B  --ok #35C08A  --r 10px  --shadow none
// The theme has no drop shadows: depth is a surface step and a hairline border.
inline const juce::Colour surfaceBase      { 0xff0e1013 };   // --bg
inline const juce::Colour surfacePanel     { 0xff16191e };   // --panel / --bg2
inline const juce::Colour surfaceRaised    { 0xff1f242b };   // --raise / --hi
inline const juce::Colour surfaceWell      { 0xff12161b };   // --well
inline const juce::Colour surfaceRecess    { 0xff0b0e12 };   // --recess
inline const juce::Colour surfaceInset     { 0xff101317 };   // --inset
inline const juce::Colour surfaceOverlay   { 0xf20b0e12 };   // the drop veil
inline const juce::Colour surfaceControl   { 0xff1f242b };   // a control's own face

inline const juce::Colour lineHairline     { 0x12ffffff };   // --line, white at 7%
inline const juce::Colour lineStrong       { 0x24ffffff };   // --line2, white at 14%
inline const juce::Colour lineHighlight    { 0xff1f242b };   // --hi

inline const juce::Colour textPrimary      { 0xfff2f5fa };   // --ink
inline const juce::Colour textSecondary    { 0xff8a93a3 };   // --ink2
inline const juce::Colour textTertiary     { 0xff5f6874 };   // one step under --ink2
inline const juce::Colour textInverse      { 0xff0b1016 };   // --onacc

// The accent is spent on active state only: PLAY, SYNC, the live pad, the playhead.
inline const juce::Colour accentSignal     { 0xff4fc8f0 };   // --accent
inline const juce::Colour accentDim        { 0xff2b7e97 };   // --accent, sunk into the ground

// The library's selected row is the accent filled and printed in the inverse ink,
// which is how Gate 31 marks the active control.
inline const juce::Colour accentSelection  { 0xff4fc8f0 };

inline const juce::Colour stateWarn        { 0xffe8a13a };   // --warn
inline const juce::Colour stateError       { 0xffe2557b };   // --bad
inline const juce::Colour stateOk          { 0xff35c08a };   // --ok

inline const juce::Colour waveUnplayed     { 0xff2c3440 };   // peaks not yet played, on --well
inline const juce::Colour wavePlayed       { 0xffdce6fa };   // --wave
inline const juce::Colour waveGrid         { 0x1affffff };
inline const juce::Colour waveGridDownbeat { 0x33ffffff };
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
inline constexpr float radiusTiny = 6.0f;
inline constexpr float radiusSmall = 8.0f;
inline constexpr float radiusMedium = 10.0f;
inline constexpr float radiusPanel = 10.0f;
inline constexpr float radiusWell = 8.0f;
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
inline juce::Font numericSm() { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain)); }
}

// Gate 31's dark theme has no shadows at all: a surface is told apart by the step it
// sits on and by a hairline border. Anything drawn with a shadow reads as a second
// outline, which is exactly what a doubled control looks like.
namespace surfaces
{
inline void panel (juce::Graphics& g, juce::Rectangle<int> bounds, float radius,
                   juce::Colour fill = colour::surfacePanel)
{
    const auto r = bounds.toFloat();

    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (colour::lineHairline);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

inline void well (juce::Graphics& g, juce::Rectangle<int> bounds, float radius)
{
    const auto r = bounds.toFloat();

    g.setColour (colour::surfaceWell);
    g.fillRoundedRectangle (r, radius);
    g.setColour (colour::lineStrong);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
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
