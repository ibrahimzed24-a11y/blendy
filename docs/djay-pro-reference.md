# The djay Pro reference

The user sent a screenshot of djay Pro on 16 December 2026 and said it is now the
reference for what Blendy has to look like and do, not a side note. This file
records what is in that screenshot so the interface and library work does not have
to rediscover it. It is a specification of what to build, not a claim that any of
it exists in Blendy today.

Order of work is unchanged: the three blocking items (armed timing, cue path,
per-mode measurement) come first. The section-labelled waveform and the bar
numbering run on the same beat and phrase engine as the timing fix, so that work
is the foundation of this, not a detour from it.

## What the screenshot shows

**Top bar.** Product name, a trial button, battery and clock, an audio-device icon,
and a "Two Decks" selector.

**Each deck, left to right.**

- Track title, artist, key, a KEY button, tempo in BPM, remaining time as a
  negative clock (-04:13.26 on deck A), and a gain figure (-2, -6).
- A full-width overview waveform at the top, coloured by section, with the section
  names and the bar count of each section printed inside the colour band:
  deck A reads Intro 4, Intro 8, Groove 8, Buildup 8, Drop 8, Groove 4, Outro 8,
  Outro 4; deck B reads Intro 4, Intro 4, Buildup 4, Drop 4, Break 4, Buildup 4,
  Drop 4, Outro 3.
- A scrolling detailed waveform below it, with bar numbers printed down the left
  edge (14, 15, 16 visible) and MIX IN / MIX OUT markers under it.
- A jog wheel with the tempo in large figures inside it, the word Groove, and a
  groove offset number (-2 on A, -6 on B).
- SYNC showing the tempo and the offset it applied: 140.0 with 0.0% on deck A,
  140.0 with +11.1% on deck B.
- Sixteen pads per deck in two banks of eight, Cue and Loop.
- A three-band EQ as vertical knobs (HIGH, MID, LOW) with its own on/off button, a
  separate FILTER knob with its own on/off, and a channel level meter beside them.
- A loop row: previous, Set, next, a length box showing 4, a LOOP button, and a
  PHRASE toggle with in and out.
- A key display in Camelot notation: 1A on deck A, 2A on deck B.

**Mixer.** A crossfader, with the MIX IN and MIX OUT markers belonging to each
deck's waveform.

**Library.**

- Left rail: a star row, a Spotlight list, Featured Tracks, then saved playlists
  (Electronic Essentials, Hip Hop / R&B Vibes, Dance Anthems, EDM Bangers, House
  Club Hits, Nu Disco Classics, Melodic House Picks, Techno Peak Time, Drum & Bass
  Underground, Ibiza Global Radio), with an icon strip for the app's sections.
- Main list header: the playlist name and its track count ("EDM Bangers 21 Songs"),
  a search field, and sort and filter controls.
- Columns: a play/favourite column, a small waveform per row, Title, Artist, BPM,
  Key, Time, Genre, Label. Key is shown in Camelot codes (1A, 2A, 4A, 6A, 7A, 8A).
- A Preview panel on the left of the list with its own small waveform for the
  selected track.

## What this means for Blendy, in build order

1. **Beat and phrase engine.** Bars are four beats from a downbeat, phrases are
   groups of bars, and every label and bar number on the waveform comes from that
   grid. Blendy today anchors the grid on the first detected beat and quantises a
   transition to the next beat. It has no downbeat estimate and no phrase grouping.
   The armed-timing fix makes the grid hold against the audio clock; downbeats and
   phrases are the next layer, and section labels depend on them.
2. **Section labels.** Segments with a name and a bar count, drawn in the overview
   waveform and repeated on the detailed waveform. That needs a segmenter over
   energy and spectral change, snapped to phrase boundaries, not a hand-set list.
3. **Bar numbering on the detailed waveform.** Numbers down the edge at the bar
   lines, locked to the same grid through zoom.
4. **Deck furniture**: Camelot key, SYNC with the applied offset, jog with tempo
   and groove, loop length with Set and PHRASE, 16 pads in Cue and Loop banks,
   EQ and filter with their own enables, channel meters, MIX IN / MIX OUT markers.
5. **Library**: playlists down the left, the column set above, a preview waveform,
   search, sort and filter. This part belongs to the library owner, not to the
   queue and audio lane.

## Honest position against the gate

None of the interface work above changes the release gate. The gate is still: the
armed transition starts on its beat with a zero fallback count, the cue path is
proved by a recorded headphone bus, and every transition mode is measured in the
recording. The section labels and bar numbers are the first pieces of this
reference that touch the same engine, and they come after those three.
