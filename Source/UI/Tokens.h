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
inline const juce::Colour surfaceBase      { 0xff0a0b0d };
inline const juce::Colour surfacePanel     { 0xff111316 };
inline const juce::Colour surfaceRaised    { 0xff171a1e };
inline const juce::Colour surfaceWell      { 0xff050607 };
inline const juce::Colour surfaceOverlay   { 0xe60a0b0d };

inline const juce::Colour lineHairline     { 0xff23262b };
inline const juce::Colour lineStrong       { 0xff33373d };
inline const juce::Colour lineHighlight    { 0xff2a2e34 };

inline const juce::Colour textPrimary      { 0xffeceef1 };
inline const juce::Colour textSecondary    { 0xff9ba2ab };
inline const juce::Colour textTertiary     { 0xff646b74 };
inline const juce::Colour textInverse      { 0xff0a0b0d };

// The reference's accent is cyan, and it spends it on active state only: SYNC and
// PLAY are filled, everything else stays dark. Lime was the whole interface shouting.
inline const juce::Colour accentSignal     { 0xff2fd8e6 };
inline const juce::Colour accentDim        { 0xff1b8e99 };

// The library's selected row, straight from the reference's amber highlight.
inline const juce::Colour accentSelection  { 0xffffc400 };

inline const juce::Colour stateWarn        { 0xfff0b429 };
inline const juce::Colour stateError       { 0xffff5c46 };

inline const juce::Colour waveUnplayed     { 0xff39404a };
inline const juce::Colour wavePlayed       { accentSignal };
inline const juce::Colour waveGrid         { 0x1aecEEf1 };
inline const juce::Colour waveGridDownbeat { 0x3decEEf1 };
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
inline constexpr float libraryShare = 0.455f;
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

inline constexpr float radiusSmall = 2.0f;
inline constexpr float radiusMedium = 3.0f;
}

namespace type
{
// A scale with real steps, not four sizes a pixel apart. He read the old one as
// "very difficult visually": the most-used size was ten pixels, the deck title was
// fifteen, and every control carried the same weight, so nothing led the eye.
// The steps are 26 / 17 / 14 / 11, and the readouts sit on their own track.
inline juce::Font display()   { return juce::Font (juce::FontOptions (26.0f)); }
inline juce::Font title()     { return juce::Font (juce::FontOptions (17.0f)); }
inline juce::Font body()      { return juce::Font (juce::FontOptions (14.0f)); }
inline juce::Font label()     { return juce::Font (juce::FontOptions (11.0f)); }
inline juce::Font numericLg() { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 24.0f, juce::Font::plain)); }
inline juce::Font numericSm() { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain)); }
}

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
