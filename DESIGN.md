# DESIGN.md

Blendy's faceplate. Every visual decision in this app cites a token from this file. If a value is not a token here, it does not ship: add the token here and to `Source/UI/Tokens.h` in the same commit.

The product is judged as a photograph before it is judged as software.

---

## 1. Visual theme and atmosphere

Blendy is **near-black**, from his own reference: the ground is almost the colour of a switched-off screen, panels sit one step above it, every control is a pill pressed out of the panel with a lit top edge and a dark bottom edge, and lanes are recessed into it with fine vertical stripes.

- **The ground is his call.** On 29 December he answered the question himself: black, like his reference (`ايوه خليها سودة زي الماركر`, Telegram 295904313). The periwinkle of Gate 31 is gone from this product, and the token below is the only place the ground is defined.
- **On a black ground the edge does the work a shadow does.** A shadow under a pill is invisible against near-black, so separation comes from the lit top edge, the dark bottom edge and the fill step. A control that relies on its shadow to read is a bug.
- **Everything is a pill.** Radius is half the control's height, the fill is `color.surface.panel`, the top edge is lit, the bottom edge is dark, and a soft black shadow sits under it. A flat rectangle is a bug.
- **Active is one step lighter**, never a saturated block: `--hi` fill with accent text, or accent text on `--bg2`.
- **Lanes are recessed and striped.** The waveform wells and the library list sit on `--inset` with 1 px `--sh` stripes every 6-7 px. This texture is the most recognisable thing in the reference and every lane carries it.
- **Colour means one of two things**: the accent marks state (a playing deck, the playhead, the tick on a knob, the active label), and the plugin family marks identity (cyan Filter Sweep, violet Bass Swap, coral Echo Out, yellow Reverb Wash). Nothing else is coloured.
- **Numbers are monospaced**, one size up from the labels: BPM, clock, tempo percent, key, durations, bar numbers.
- **Group captions carry the family letter**: `A · TIME`, `A · CUES`, `DECK A · WAVEFORM`.

---

## 2. Colour palette

Semantic roles only. Hex values exist once, here, and once in `Source/UI/Tokens.h`.

| Token | Value | Source | Role |
| --- | --- | --- | --- |
| `color.surface.base` | `#0A0B0D` | his reference, 29 Dec | The ground behind everything |
| `color.surface.panel` | `#14161A` | a step above the ground | Panels, cards, pills at rest |
| `color.surface.raised` | `#20242B` | two steps above | The active pill, a row under the pointer |
| `color.surface.well` | `#0D0F12` | a step under the panel | A recessed well, the stripes |
| `color.surface.inset` | `#11141A` | derived | The base of a lane, a row card |
| `color.surface.recess` | `#07080A` | derived | One step under a lane |
| `color.surface.control` | `#181C22` | derived | A lane's own fill where it is not striped |
| `color.line.highlight` | `#2F353F` | the lit edge | The lit top edge of a pill |
| `color.line.strong` | `#04050A` | the dark edge | The dark bottom edge |
| `color.line.hairline` | white 13% | derived | Dividers |
| `color.text.primary` | `#F4F6F9` | 18:1 on the ground | Titles, values, active labels |
| `color.text.secondary` | `#AAB2BF` | 8:1 on the ground | Labels, meta lines, captions |
| `color.text.tertiary` | `#737C8A` | 4.5:1 on the ground | Disabled, placeholders, empty state |
| `color.text.inverse` | `#0A0B0D` | the ground | Text on the accent fill |
| `color.accent.signal` | `#4FC8F0` | unchanged | Active label, playhead, knob tick, focus |
| `color.accent.dim` | `#2B8FAE` | derived | Accent at rest |
| `color.plugin.filter` | `#4FC8F0` | plugin family | Filter Sweep |
| `color.plugin.bass` | `#8B7BF0` | plugin family | Bass Swap |
| `color.plugin.echo` | `#F2795B` | plugin family | Echo Out |
| `color.plugin.reverb` | `#E8C34A` | plugin family | Reverb Wash |
| `color.state.warn` | `#E8C34A` | unchanged | Analysis unsure, device unavailable |
| `color.state.error` | `#F2795B` | unchanged | Decode or device failure |
| `color.wave.played` | `#E6ECF7` | derived from white | The played part of a bar |
| `color.wave.unplayed` | `#4A5364` | derived | The unplayed part, dim on black |
| `color.wave.body` | `#4FC8F0` | `color.accent.signal` | The body of a waveform bar |
| `color.wave.peak.coral` | `#F2795B` | plugin coral | The coral tip of a bar |
| `color.wave.peak.blue` | `#5B8CF2` | derived | The blue tail of a bar |

Rules:

- The accent never fills a block larger than a label or a 3 px edge.
- Plugin colour appears only on a plugin chip's edge and its lane bar.
- No colour carries meaning alone: every state that changes colour also changes text or shape.

---

## 3. Typography

Two families, both system-installed. Nothing is downloaded.

| Token | Family | Size / line | Weight | Tracking | Case | Use |
| --- | --- | --- | --- | --- | --- | --- |
| `type.display` | `font.ui` | 30 / 34 | 400 | +0.10 em | uppercase | The BLENDY wordmark, once per window |
| `type.title` | `font.ui` | 20 / 24 | 400 | 0 | sentence | Track name in a waveform strip |
| `type.body` | `font.ui` | 14 / 19 | 400 | 0 | sentence | Status line, library rows, dialog copy |
| `type.label` | `font.ui` | 11 / 14 | 700 | +0.22 em | uppercase | Every control label: LOW, MID, HIGH, BPM, KEY, SYNC |
| `type.numeric.lg` | `font.numeric` | 30 / 34 | 400 | 0 | uppercase | BPM readout, elapsed time |
| `type.numeric.sm` | `font.numeric` | 12 / 16 | 400 | 0 | uppercase | Tempo percent, key code, mix points |

The scale has four steps: 30 leads, 20 names, 14 reads, 11 labels. Gate 31 uses the
same order (a 20 px wordmark, 14 px body, 11 px tracked labels, monospaced numerals
at 34 and 28), which is why the numbers here sit on the large end.

- `font.ui` is the system sans through the JUCE default (SF Pro on macOS, Segoe on Windows).
- `font.numeric` is the system monospace.
- Numerals are tabular in every readout so values do not jump as they change.
- Maximum three type sizes visible in any one deck card: `type.title`, `type.label`, `type.numeric.lg`.

---

## 4. Layout and spacing

The window is a fixed frame around a resizable plate. Nothing scrolls, nothing overflows.

The screen reads **top to bottom**:

1. **Waveform A**, full window width.
2. **Waveform B**, full window width, directly under A.
3. **Deck A and deck B**, side by side: transport, jog, pads, EQ, faders.
4. **The mixer row**, a slim strip: crossfader, master, cue mix, phones, split.
5. **The library**, full width, at the bottom.

There is no middle column. The transition panel that used to stand between the decks is gone from the window; what it held lives in Settings (section 20).

| Token | Value | Use |
| --- | --- | --- |
| `size.window.min` | 1180 x 800 | Minimum window; nothing may clip or overflow below this |
| `size.window.default` | 1440 x 900 | The size every screenshot is judged at |
| `size.topbar` | 48 | Wordmark, record, MIDI, SETTINGS, master BPM |
| `size.statusbar` | 28 | Device name, sample rate, buffer, messages |
| `size.strip.min` | 104 | Waveform strip floor |
| `size.strip.max` | 224 | Waveform strip ceiling: past this the cards need the height more |
| `size.deck.card.min` | 170 | Deck card floor: transport, loops, pads, EQ all legible |
| `size.mixer.row` | 44 to 60 | The crossfader and output controls, one row |
| `deck.block.floor` | 470 | Two strips, two cards, the mixer row and the gaps: what the library may not eat into |
| `size.library.min` | 150 | Library panel height floor |
| `size.library.max` | 470 | Library panel height ceiling |
| `size.library.share` | 0.30 | The library's ask before the deck floor is applied |
| `size.library.header` | 24 | Tabs, count, search field |
| `size.library.row` | 38 | One library row |
| `size.waveform.min` | 104 | Waveform well height inside a strip |
| `size.transport` | 28 to 40 | Play / sync / load row |
| `size.eq` | 42 to 64 | Gain trim, five knobs, fader and meter |
| `size.meter` | 10 | Deck level meter, beside the channel fader |
| `size.control.min` | 44 | Smallest interactive target, either axis |
| `size.hairline` | 1 | Dividers and panel edges |
| `size.highlight` | 2 | Lit edge of a raised surface |
| `space.1` | 4 | Inside a control |
| `space.2` | 8 | Between related controls |
| `space.3` | 12 | Panel padding |
| `space.4` | 16 | Between groups |
| `space.5` | 24 | Panel to panel |
| `space.6` | 32 | Window edge padding |
| `radius.tiny` | 6 | Chips, small readouts |
| `radius.sm` | 8 | Buttons |
| `radius.md` | 10 | Wells, big buttons |
| `radius.well` | 8 | Inset wells |
| `radius.panel` | 10 | Deck cards, waveform strips, mixer row |
| `radius.pill` | 999 | Knobs are circles |

Layout rules:

- The two waveforms stack, each the full width of the window, above the two deck cards. They are the largest thing on screen and they grow first: the strip height is what is left after the cards and the mixer row have their minimums.
- The deck cards sit side by side under the waveforms and mirror each other: deck B's jog and pitch fader are on its outer (right) edge, deck A's on its left, so the two inner edges stay symmetric.
- Vertical order inside a card, top to bottom: header row (track name, grid cluster, beat jump pair), transport row, loop row (four length pads, a BEAT/BARS toggle that renames them to the same lengths in bars, LOOP, then the looper's IN, OUT, half and double), two pad rows (cues, loop lengths), EQ row with the fader and meter. The header and the loop row carry the new controls because both rows were full at the smallest window; nothing already on the card was hidden to make room.
- The mixer row holds the crossfader and the output controls, and nothing else: cue mix, phones and split live at its right end.
- Everything aligns to the 8 px grid. A control that cannot sit on the grid is not drawn.
- The library takes three tenths of the window, but never so much that the deck block falls under `deck.block.floor`; it snaps to whole rows, so the list never ends in half a row.
- Nothing is drawn under the library: the deck block ends where it starts.

---

## 5. Depth and elevation

Depth is a surface step, a lit top edge, a shadowed bottom edge and a soft shadow under the object.

| Token | Treatment | Use |
| --- | --- | --- |
| `elevation.0` | `color.surface.base`, no border | The ground |
| `elevation.1` | `color.surface.panel`, radius 22, 1 px lit edge, soft shadow | Panels, cards, waveform strips |
| `elevation.2` | `color.surface.panel`, radius half the height, lit top edge, `--sh` bottom edge, soft shadow | Every control: pills, chips, dropdowns |
| `elevation.3` | `color.surface.raised`, same edges | An active pill |
| `elevation.well` | `color.surface.inset` fill, radius 14, 1 px `--sh` border, stripes | Waveform lanes, the library list, the crossfade lane |

- `tokens::surfaces::panel()`, `well()`, `stripes()` and `pluginChip()` are the only places these are drawn.
- A pressed control loses its shadow and moves its label 1 px down.

---

## 6. Components

Each component is specified by tokens only.

**Key readout.** The detected key is shown as name plus Camelot code, `A min  8A`, in `type.numeric.sm` at `color.text.secondary`. When the analysis could not separate two candidates, the readout carries a trailing `*` and the status bar spells both out on load: `A MIN  8A  OR  A MAJ  11B`. The `*` is the only marker; there is no tooltip and no popover. A key that is one answer never shows the marker.

**Queue panel.** The second tab of the bottom panel, same surface, same padding, same row height as the library. Its header carries `ADD`, `REMOVE`, `UP`, `DOWN`, `CLEAR` and `START` / `STOP` on the left, and `BARS` with `4`, `8`, `16` on the right. A row holds the position, the title, BPM, key, and the rule that row will use (`15 S` or `CUE MARKER`), with `TEMPO!` or `KEY!` after it in `color.state.warn` when the plan cannot run or will clash. The playing row is `color.accent.signal` on `color.surface.raised`, the next row says `NEXT` in `color.text.secondary`, played rows drop to `color.text.tertiary`. An empty queue says so in one line; it never shows an empty box.

**Bottom panel tabs.** `LIBRARY` and `QUEUE` sit in a 150 px rail to the left of the bottom panel, stacked, each `size.library.header` tall, with the active one on `color.accent.dim`. The panel itself keeps its full height and its own header: the tabs never overlap the import button or the search field.

**Library panel.** `elevation.1`, `radius.md`, `space.3` padding, docked full width at the bottom. Header row `space.5` tall: `IMPORT FOLDER` at `size.control.min` height less padding, the count in `type.label` at `color.text.tertiary`, and the search field `220` wide on the right at `elevation.well`. Below it a scrolling list of rows `size.library.row` tall, separated by a `size.hairline` `color.line.hairline` rule. A row holds, left to right: the row number in `type.numeric.sm` at `color.text.tertiary`, the overview waveform `size.library.thumb` wide drawn from the cached peaks in `color.wave.unplayed`, the title in `type.body` at `color.text.primary` with its folder at `color.text.tertiary`, then BPM, key and length in `type.numeric.sm`, then the `A` and `B` load buttons. A row under the pointer takes `color.surface.raised`; a row being dragged is the drag image, never a highlight. A missing file draws its title in `color.state.error` with `MISSING` after it. An empty library says so in one line at `color.text.tertiary`: it never shows an empty box.

**Deck panel.** `elevation.1`, `radius.md`, `space.3` padding, min width `size.deck.min`. Contains header, waveform, transport, EQ.

**Deck header.** Height `size.deck.header`. Left: track name at `type.title` in `color.text.primary`, one line, ellipsised in the middle so both ends of a long name survive. Right: BPM at `type.numeric.lg` and key at `type.numeric.sm`, both in `color.text.secondary`, right-aligned and tabular.

**Deck transport and EQ.** The transport row carries four controls of equal width: `LOAD`, `PLAY`, `SYNC` and `PFL`. `PFL` is a toggle: when it is on the deck's post-EQ, post-trim signal goes to the headphones and its button takes `color.accent.dim`. The EQ row is four cells and a fader: `GAIN` trim first, then `LOW`, `MID`, `HIGH`, each a 44 px knob with its label above and its value below, then the channel fader, then a `size.meter` wide level meter. The meter fills from the bottom in `color.accent.signal`, turns `color.state.warn` above -1 dBFS, and holds a falling peak line in `color.text.secondary`.

**Master limiter.** A ceiling of -0.3 dBFS on the summed master, which is the buffer the device plays and the recorder writes. It is not a control: there is no knob, no meter and no bypass in the interface, because a DJ who turns the limiter off mid-set has no way back to a known level. It works from the signal 1.5 ms ahead of the output, which is its whole latency, and that latency is on the master path only: the headphone bus is not delayed.

**Cue section.** In the mixer row, at its right end beside the crossfader: `CUE MIX` and `PHONES`, two 40 px knobs with labels above, and `SPLIT` as a toggle to their right. `SPLIT` is on by default: on a machine with one stereo output the master goes to the left channel and the headphone mix to the right, which is the only way to cue without a second interface. With four or more outputs the master takes 1/2 and the headphones 3/4, and the switch does nothing visible.

**Waveform well.** `elevation.well`, `radius.md`, min height `size.waveform.min`. Unplayed peaks in `color.wave.unplayed`, played peaks in `color.wave.played`, beat lines `color.wave.grid`, bar lines `color.wave.grid.downbeat`, playhead a 1 px `color.accent.signal` line. No glow, no gradient, no scrolling in milestone one.

**Transport button.** Min `size.control.min` square, `elevation.2`, `radius.sm`, label at `type.label` in `color.text.secondary`. Active state: fill `color.accent.signal`, label `color.text.inverse`. Armed state: 1 px `color.accent.signal` outline, label `color.accent.signal`.

**EQ knob.** Circle of `size.eq / 3 - space.2`, `color.surface.raised` fill, 1 px `color.line.strong` ring, a 2 px pointer from centre to rim in `color.text.primary`, an arc in `color.accent.signal` from 12 o'clock to the current value. Label above at `type.label` in `color.text.secondary`, value below at `type.numeric.sm`. Hit target is the full 44 px cell, not the circle.

**Channel fader.** Vertical slot 4 px wide in `color.surface.well` with `color.line.strong` edges, cap 24 x 14 in `color.surface.raised` with a 1 px `color.line.highlight` top edge. Hit target 44 px wide.

**Crossfader.** Horizontal slot `size.mixer - 2 * space.3` wide, 4 px tall, same treatment as the channel fader, cap 28 x 16. Centre detent drawn as a 1 px `color.line.strong` tick. Hit target 44 px tall.

**Transition button.** Full mixer width, 56 px tall, `elevation.2` at rest with label `TRANSITION` at `type.label`. Armed: 1 px accent outline. Running: accent fill, label `color.text.inverse`, and the progress bar underneath fills with `color.accent.dim`.

**Progress bar.** 4 px tall, track `color.surface.well`, fill `color.accent.dim`, no animation of its own: its value is the engine's progress, sampled every frame.

**Status bar.** `type.numeric.sm` in `color.text.tertiary`, left: device and buffer, right: last message. Errors take `color.state.error` and stay until replaced.

---

## 7. Motion

| Token | Value | Use |
| --- | --- | --- |
| `motion.fast` | 120 ms | Button state change, hover, knob pointer |
| `motion.base` | 180 ms | Panel state fade, empty-to-loaded crossfade |
| `motion.slow` | 320 ms | Indeterminate analysis shimmer period |
| `easing.standard` | cubic-bezier(0.2, 0, 0, 1) | Everything that eases |

- Nothing bounces, nothing overshoots, nothing springs.
- The waveform playhead and the transition progress bar are not animated: they are drawn from the engine's sample position every frame, so they are exact.
- A change that would animate for more than `motion.base` is a change of view, not of state, and is not in milestone one.
- Reduced motion: when the system asks for it, `motion.base` and `motion.slow` become 0 ms and the analysis shimmer becomes a static 40% bar. The engine's own timing is unaffected.

---

## 8. States

Every view and every deck has four states designed, not one.

**Empty deck.** Waveform well empty, centred `DROP A TRACK OR PRESS LOAD` at `type.label` in `color.text.tertiary`, BPM and key read `--`. The LOAD button is the only accent-outlined control.

**Loading deck.** `ANALYSING` at `type.label` plus a percentage at `type.numeric.sm`, and a 2 px bar across the waveform well filling with `color.accent.dim`; after analysis completes the track name, BPM and key fade in over `motion.base`. The transport is disabled until the deck is ready.

**Error deck.** The waveform well shows `CANNOT PLAY <file name>` at `type.label` in `color.state.error`, then the reason at `type.body` in `color.text.secondary`, and the LOAD button stays enabled for a retry. The status bar repeats the error once.

**Disabled control.** Label `color.text.tertiary`, surface unchanged, no accent, and the cursor does not change. Disabled controls are never hidden: the user must see what exists.

**Focus.** A 2 px `color.focus.ring` ring offset 2 px outside the control, drawn on top of everything, for keyboard focus only (not for mouse clicks).

**No device.** The status bar shows `NO AUDIO DEVICE` in `color.state.warn`; decks still load and analyse, the transport is disabled, and the message names the device the app tried to open.

---

## 9. Accessibility

- **Contrast:** `color.text.primary` on `color.surface.base` is 15.6:1, `color.text.secondary` on `color.surface.panel` is 6.8:1, `color.accent.signal` on `color.surface.well` is 14.9:1. `color.text.tertiary` is 3.4:1 and is used only for non-essential copy, never for a value the user must read.
- **Targets:** every interactive control is at least `size.control.min` (44 px) on its smallest side, including knobs, faders and the crossfader, whose visual is smaller than its hit area.
- **Keyboard:** Tab and Shift-Tab move focus in reading order (deck A header, deck A transport, deck A EQ, mixer, deck B transport, deck B EQ). Space toggles play on the focused deck, `S` syncs it, `T` arms the transition, `L` loads into the focused deck, arrow keys move a focused knob or fader by one step and Shift-arrow by ten.
- **Not colour alone:** active, armed, disabled and error states each change text or shape as well as colour, as specified in section 8.
- **No horizontal overflow** at `size.window.min`; long track names ellipsise rather than push the layout.
- **Reduced motion** is honoured as described in section 7.
- **Readouts are text, not images:** BPM, key, tempo and progress are drawn as text so they can be read by eye at a glance and by accessibility tooling later.

---

## 10. v2 surfaces: section waveform and section meter

These are specified now so the v1 faceplate leaves room for them, not so they get built now.

**Section colours.** The accent stays reserved for the playhead and active controls, so sections use a separate muted tape palette. These six are the only additional hues in the product, they appear only inside the waveform and on cue pads, and never on a control.

| Token | Value | Section |
| --- | --- | --- |
| `color.section.intro` | `#2F6F9F` | Intro |
| `color.section.build` | `#B06A2C` | Build |
| `color.section.groove` | `#2F8F7A` | Groove |
| `color.section.drop` | `#8A4FB0` | Drop |
| `color.section.bridge` | `#4A5568` | Break |
| `color.section.outro` | `#3F5F7F` | Outro |

`blendy::tokens::sectionColour (name)` in `Source/UI/Tokens.h` is the only place the mapping exists: the waveform band, the section meter, the cue marks and the cue pads all read it, so a section cannot be one colour in one place and another in another.

**Section waveform.** A `size.sectionband` (4 px) band across the top of the waveform well, segmented by section, at full opacity; plus a 12% wash of the same colour behind that section's peaks. Peaks keep their own tokens (`color.wave.unplayed`, `color.wave.played`), so played and unplayed are still readable over a section wash. Beat and bar lines stay above the wash. The playhead stays `color.accent.signal` and is drawn last.

**Section meter.** Directly under the deck header: current section name at `type.label` in `color.text.secondary` with its section colour as a `size.hairline` left edge, and the bar count at `type.numeric.sm` in `color.text.primary` (`4 BARS`, `1 BAR`, `NOW`). Below the text, a `size.sectionmeter` (3 px) bar divided into four segments, filled left to right as the bars count down, in the section colour at 60% opacity. No animation: it is redrawn from the beat clock.

**States.** No sections analysed: the band and meter are absent and the waveform shows only peaks, never a grey placeholder band. Analysing: the band fills left to right at `motion.slow` behind the waveform. Failed: absent, with one line in the status bar.

**Built.** The band, the wash, the meter and the section name are in v1 now, not held back for v2: `DeckView::refreshSectionMeter()` reads the deck's own clock, and the meter's state is printed by the load path (`{"sectionMeter": ...}`) so a proof checks it as data. The meter is absent in the compact deck layout, where the row is too short to hold a label and a bar without clipping the label.

**Cue marks are section-coloured.** The analysis generates a pad on each section's first downbeat, longest sections first when there are more sections than pads, and fills the remaining pads from the sixteen-beat grid. A cue that marks a section is drawn in that section's colour on both waveforms and on its pad, and the pad reads `3 GROOVE`; a cue he sets by hand keeps `color.accent.dim`, because it belongs to no section. `tools/autocue_check.py` measures each section cue against that section's own downbeat, and `tools/cuemarks_check.py` checks each mark's colour against the section its pad names.

## 11. v2 surface: stem strips

Four strips, `size.stemstrip` (72 px) wide, on the inner edge of each deck panel, one per stem: `DRUMS`, `BASS`, `VOCALS`, `OTHER`. Four, not the three this section first specified: he asked for drums, bass, vocals and other in the v2 order, and the separators that do four stems output exactly that set.

Separation runs once per track, offline, and is cached under the app's data folder keyed by the file's own content hash and the separator's version, so a track is never separated twice and the cache cannot go stale against a newer separator. The deck plays the full mix while separation runs and swaps to the stems when they arrive; nothing about separation happens on the audio thread.

- Each strip: label at `type.label` in `color.text.secondary`, a `size.control.min`-tall fader in the same treatment as the channel fader, a 4 px level meter in `color.accent.dim`, and a mute toggle 44 x 24 that fills `color.surface.raised` when muted with the label in `color.text.tertiary`.
- **States.** `separating`: the strip is drawn at 40% opacity with the percentage at `type.numeric.sm`, and the deck is not playable. `ready`: normal. `unavailable`: the three strips collapse to one line, `STEMS UNAVAILABLE`, at `type.label` in `color.text.tertiary`, and the deck plays the full mix.
- **Where the channel fader goes.** In v2 the channel fader moves into the stem strip block as a fourth, wider strip; the v1 layout already places the fader in that column, so nothing moves on screen, a strip is added beside it.

## 12. v2 surface: cue pads

Eight pads in a 4 x 2 grid, `size.cuepad` (44 px) each, `space.2` apart, under the transport row.

- Empty pad: `elevation.well`, label `--` at `type.label` in `color.text.tertiary`.
- Set pad: `elevation.2` with a `size.hairline` outline in `color.accent.signal`, the cue number at `type.numeric.sm` in `color.text.primary`, and the section name at `type.label` in `color.text.secondary`. A section cue also carries a `size.sectionband`-wide left edge in its section colour.
- Active pad (while held or while its cue is playing): fill `color.accent.signal`, all text `color.text.inverse`.
- Section cues are distinguishable without colour, because every pad carries its section name in text.

## 13. How v1 reserves room for v2

The v1 faceplate does not draw empty space. It reserves room through the grid:

- The deck panel's height budget is header, waveform, transport, EQ, with the waveform allowed to grow. Adding the cue pad row in v2 takes height from the waveform down to its `size.waveform.min`; no panel is resized and nothing is hidden.
- The channel fader already occupies the `size.stemstrip` column on the deck's inner edge. v2 adds strips beside it in the same column, so the mixer and the outer edges never move.
- The section band and meter are absent in v1 and appear in space the header and waveform already own, so no layout shifts.

## 14. What is never on screen

No account, no sign-in, no cloud, no streaming, no "upgrade", no trial banner, no telemetry notice, no update check. Blendy is a local application with a zero budget, and no control, label, badge or empty state may suggest a network feature that does not exist. The only network-adjacent thing in the product is nothing.

## Token map to code

`Source/UI/Tokens.h` is the only place these values exist in C++. Every entry is named after the token above, with dots replaced by underscores.

| Token group | C++ namespace |
| --- | --- |
| `color.*` | `blendy::tokens::color` |
| `type.*` | `blendy::tokens::type` |
| `size.*`, `space.*`, `radius.*` | `blendy::tokens::metrics` |
| `elevation.*` | `blendy::tokens::elevation` |
| `motion.*`, `easing.*` | `blendy::tokens::motion` |
| `color.section.*` | `blendy::tokens::section` |

## 15. The mix-out marker

A track whose ending he does not trust can be handed over at a point he picks. The marker is stored as cue 8 of that track, so it survives a reload with the other cues, and it is drawn in two places and set from one control.

**On the strip.** A `size.hairline` x 2 px vertical line in `color.state.warn` at the marker position, full strip height, with an 8 x 6 px triangle flag at its top. Cues are 1 px and 5 px tall in `color.accent.dim`, so the marker reads as a different kind of mark at a glance and not as a ninth cue. It is drawn above the cues and below the playhead, and only on the deck that holds the queued track.

**On the queue row.** The rule column reads `MIX OUT 3:44` in `color.state.warn` in place of the bar length, so the row says which rule it will use rather than leaving him to infer it. The row that has no transition after it reads `LAST` in `color.text.tertiary` instead of a rule and carries no clash marks.

**The control.** `MIX OUT` in the queue header, the same 78 x 22 as the other header buttons, `color.surface.raised`, and filled `color.accent.dim` when the current row carries a marker. It marks the current row at the playhead of whichever deck holds that track. If neither deck holds it, the status line says to load it first; the button never silently does nothing.

**States.** No marker: the row shows the bar length, the strip shows nothing, and the queue plans from the bars. Marker set: the row and the strip both show it, and the queue plans from the marker to the end of the track. Cleared: alt-click cue 8, the same pad that holds it, and both marks go.

## 16. The filter knob

One knob per deck, in the knob row under the cue pads, after `HIGH` and before the channel fader. The row divides into five cells instead of four, so nothing else moves and the fader stays in its column.

- Knob: `size.control` (44 px), rotary, bipolar, no text box of its own.
- Label: `FILTER` at `type.label` in `color.text.secondary`, above the knob.
- Readout: `type.numeric.sm` in `color.text.secondary`, below the knob, one of `OFF`, `LP 1.2K`, `LP 240`, `HP 1.8K`. It says which way the knob is working as well as how far, because the same travel means a different corner either side of the centre.
- No colour change, no glow, no mode indicator: the readout carries the state. A filter that lights up is a filter he has to look at.

## 17. The FX tab

The bottom panel gains a third tab, `FX`, beside `LIBRARY` and `QUEUE`. The tab rail already exists, so nothing on the faceplate moves and the transition well keeps its height.

**The panel state line moves out of the queue tab.** It sits in the panel's own header strip, `size.libraryheader` tall, above whichever tab is open, at `type.label` in `color.text.secondary`. It reads `AUTO-MIX  4 TRACKS  NEXT: 9.1 S  KEY CLASH  TRANSITION 36%` while a queue runs, and the queue count and next transition otherwise. The queue tab keeps its buttons and its rows; only the text moved, because a state line that disappears when he opens another tab is a state line he cannot trust mid-set.

**The FX body** holds two groups side by side, `space.6` apart, each with a title row (`ECHO`, `REVERB` at `type.label` in `color.text.secondary`, then a caption at `type.label` in `color.text.tertiary`), two knob cells in the deck's own language (label above at `type.label`, a `size.control` (44 px) knob, readout below at `type.numeric.sm`), and readouts to the right of the knobs.

| Group | Knobs | Readouts |
| --- | --- | --- |
| `ECHO` | `DIVISION` (stepped `1/4`, `1/8`, `1/8.`, `1/2`, with the delay time under it) with a `TAP` button and its tempo caption beside it, `MIX` and `FEEDBACK` | `DELAY MS` |
| `REVERB` | `DECAY` (0.3 to 8.0 s) and `MIX` | `TAIL S` |

The two groups are separated by the same `size.hairline` rule the readouts use, so the panel reads as one strip of two effects rather than two islands. `FEEDBACK` carries its own percentage under it rather than a panel readout, because it is a setting and not a measurement, and the echo's single panel readout is the figure he cannot work out from the knobs: the delay in milliseconds. The tempo the echo is following lives in the `TAP` caption, as `FOLLOWS DECK` or the tapped `128.0 BPM`, so there is one place that answers "what tempo is the echo on" rather than two that could disagree.

**The shared choice sits between the groups**, centred in the gap: a `CUE FX` toggle (76 x 24, `color.surface.raised`, filled `color.accent.dim` when on) with a caption under it at `type.label` in `color.text.tertiary`, reading `HEADPHONES TOO` when on and `MASTER ONLY` when off. It belongs to both effects, so it sits between them rather than inside either group, and its state is a word rather than only a fill, because whether the room can hear the tail is not something to infer from a colour.

- `DIVISION` is stepped: `1/4`, `1/8`, `1/8.`, `1/2`. Its readout carries the time it works out to at the current tempo, e.g. `1/8  242 MS`, so the division is visible as a duration and not only as a name.
- `MIX` runs 0 to 100%. At zero the readout is `color.text.secondary`; above zero it is `color.text.primary`, because a live echo is a state worth seeing.
- No feedback knob, no on/off switch: mix at zero is off, and that is one control fewer to explain.

**The rest of the panel** carries what the knobs are doing rather than empty black: three readouts after the knobs, each a caption at `type.label` in `color.text.tertiary` over a figure at `type.numericLg` in `color.text.primary`, separated by `size.hairline` rules and vertically centred with the knobs.

| Caption | Figure | Where it comes from |
| --- | --- | --- |
| `DELAY MS` | `242` | the division at the tempo the echo is following |
| `TEMPO BPM` | `124.0` | the master deck, which is the deck the queue is playing |
| `TAIL S` | `2.3` | the measured tail at the fixed feedback, from the harness |

Before a track has a tempo the figures read `--` in `color.text.tertiary`, never a stale number.

## 18. The record control while it records

RECORD is the leftmost control in the top bar. It is a toggle: pressing it starts the master to a WAV file, pressing it again stops and writes the file closed. While it records it does not read RECORD, it reads `STOP` and the running length in minutes and seconds, for example `STOP 0:12`.

Rules that keep it readable at 1180 wide:

- The length is the count of samples that actually reached the file, divided by the rate, so the number on the button is the number in the file. It ticks once a second, not thirty times, because the seconds field is what a performer reads.
- The button keeps its 88 px slot and its toggle colour, so the top bar does not reflow when a recording starts. `STOP 0:12` is the longest text it ever holds and it fits that slot at the label size.
- The status line underneath carries the file name, the rate and the bit depth while recording, then the saved name, the length and the size when it stops.
- The file is always the master, after the limiter and before the headphone routing, so the recording is what the room heard.

## 19. The library strip: crates, order and filters

The library keeps its header row and gains a second one of the same `size.libraryheader`
height directly under it, inside the same `space.3` padding, so the panel reads as
one header block and the rows start below both.

- **Left of the strip:** `ALL`, then one chip per crate, then `+ CRATE` pinned to
  the right end of the chip run at `size.librarynewcrate` (74 px). A chip is as
  wide as its label plus `space.5`, clamped to 44-160, so `ALL` stays small and a
  long name is still readable. Chips that do not fit are hidden rather than
  scrolled, and nothing overflows the panel at `size.window.min`.
- **Right of the strip, right to left:** the BPM filter at `size.librarycombowide`
  (104 px), the key filter at `size.librarycombo` (96 px), `ASC`/`DESC` at 46 px,
  then the four order chips `ADDED`, `TITLE`, `BPM`, `KEY` at `size.librarychip`
  (52 px) each. Every control on the strip is 22 px tall, the same as `IMPORT
  FOLDER` and the search field above it.
- **State:** the chip in force takes `color.accent.dim` with `color.text.primary`,
  the same treatment as the bottom panel tabs. A second press on the chip in force
  turns the order round, and `ASC`/`DESC` does the same thing, so the direction is
  always visible as a word rather than an arrow the eye has to find.
- **Crate chips:** the selected crate takes `color.accent.dim`; `ALL` is lit when
  no crate is selected. A second press on the selected crate's chip opens its name
  in a `type.body` field over the chip itself, at `elevation.well`, `radius.sm`;
  return or clicking away commits, escape leaves it as it was, and an empty name
  is refused rather than deleting the crate.
- **The row** gains one button, `size.librarycratechip` (26 px) wide, left of `A`
  and `B`, in the same treatment as the load buttons: `+` adds the track to the
  crate in force and `-` takes it out. The crate in force is the last one picked or
  made, and it stays in force while `ALL` is showing, so an empty crate can be
  filled from the full list without a second click. With no crate at all the button
  is disabled and drawn at `color.text.tertiary` instead of pretending to work.
- **Empty states, all one line at `color.text.tertiary`:** no tracks at all keeps
  its existing sentence; an empty crate says `THIS CRATE IS EMPTY. PICK ALL, THEN
  PRESS + ON A TRACK.`; a search and filter that match nothing says `NOTHING
  MATCHES THAT SEARCH AND FILTER.` No empty box, in any of the three.
- **The count** says `12 TRACKS`, `5 OF 12 TRACKS` when a search or a filter is
  narrowing it, and `5 IN WARM UP` when a crate is showing.
- **Crate chips carry their count**: `WARM UP 2`, `PEAK 0`. A crate never has to be
  opened to know whether it holds two tracks or none.
- **The filter readout** sits immediately left of `ADDED` and appears only while a
  key or BPM filter is on, as `FILTERED  D MIN 7A  120-129` at `type.label` in
  `color.text.tertiary`. A narrowed list can never be mistaken for a short
  library: the count says `3 OF 12 TRACKS` and the strip says which two filters
  made it three.

---

## 20. The stacked layout, and where the transition went

This is the change that made the screen in 0.1.3.

**The waveforms stack.** One strip for deck A, one for deck B, each the full width of the
window, both above the two deck cards. Each strip carries the deck's own name, track,
tempo, key, mix points and the two waveforms (overview and detail) and the section band
with its meter. The deck card underneath keeps the transport, the loop row, the pads,
the EQ, the fader and the jog. The waveform component itself did not move house: the
deck still owns one waveform and one set of labels, and the strip only lays them out, so
there is no second copy to drift.

**The middle column is gone.** The panel that held TRANSITION, READY, LENGTH, MODE,
FILTER WASH and the CUE MIX / PHONES / SPLIT controls has been removed from the window
and does not come back. Nothing else was removed with it.

- The crossfader, master, cue mix, phones and split moved into the mixer row under the
  deck cards.
- Transition length (4 / 8 / 16 beats) and transition type (FILTER WASH, ECHO OUT, TAPE
  DROP, BASS SWAP, CLUB TENSION) moved into Settings, behind the SETTINGS button in the
  top bar, which is the panel DISPLAY used to open. They call the same two engine
  functions the buttons called, so automatic transitions behave exactly as before.
- The transition state is still in the engine and still drives the status line and the
  live proof. It is simply not a permanent fixture in the middle of the window.

**Settings.** The panel is titled SETTINGS and holds DISPLAY (waveform style, colours,
zoom, beat grid) and TRANSITION (length, type). It opens from the top bar and closes
with its own CLOSE button.

---

## 21. The component language

The fourteen rules the screen is built to, in the order they show up in a photograph.

1. Every control is a pill: radius half its height, `--bg2` fill, a lit 1 px top edge, a 1 px `--sh` bottom edge, a soft shadow. Labels are upper case, 10-11 px.
2. Active is one step lighter (`--hi`) with accent text. Never a saturated block.
3. Panels are 22 px cards in `--bg2` with a lit border and a shadow, with their groups nested inside on `--inset`.
4. Every lane carries the stripe texture: 1 px `--sh` stripes every 6-7 px over `--inset`.
5. Group captions carry the family letter: `A · TIME`, `A · CUES`, `DECK A`.
6. Plugin chips carry a 3 px edge in the plugin's colour, a title and a muted second line. Colour here means identity, and nowhere else.
7. Knobs are recessed wells with a lit rim and a 2 px accent tick.
8. Structured values are steppers. NOT YET BUILT: the beat grid row is still two arrow pills around a number.
9. Segmented toggles share their edges; the active one is `--hi` with accent text.
10. Every value is monospaced: BPM, clock, tempo percent, key, durations, bar numbers.
11. Track rows are cards on the striped list lane, the selected one a step lighter with a 3 px accent edge.
12. The waveform is vertical bars coloured by frequency band: coral for the low band at the core, cyan for the mids, violet for the highs at the tips, over a dim body of the whole envelope, with bar numbers in small white boxes on the floor of the lane. Played is solid, unplayed is 45% so the split is visible without a playhead covering it.
13. Open dropdowns take the panel colours, the accent on the highlighted row, and a tick on the selected one.
14. The header is the wordmark and its build string on the left and quiet pills on the right.

**The platter.** The jog wheel is not a knob: it takes the outer edge of the deck card
at full height (72-148 px, the smaller of the card height and a third of the card width),
with the pitch fader beside it in its own column. Ridges, a hub with the tempo inside,
and an accent mark on the rim that follows the playhead. Scratching is v1, so this is the
control with the most room after the waveform.

What the language does not change: the layout. Two full-width waveforms stacked, the decks side by side under them, the mixer row, the library. No middle column, and nothing added to fill empty space.

---

## 22. Depth: the ladder, and the squint test

There are four grounds and every surface belongs to exactly one of them. The values live in
`Source/UI/Tokens.h` and nowhere else.

| Step | Token | Value | What sits here |
| --- | --- | --- | --- |
| The ground | `surfaceBase` | `#47536E` | the window behind everything, and the stripe texture in empty space |
| A panel | `surfacePanel` | `#5F6F94` (`--bg`) | a raised card: a deck, the mixer, the library |
| A raised control | `surfaceRaised` | `#6A7AA0` (`--bg2`) | an active pill, a row card |
| A well | `surfaceWell` | `#36415A` | a control cut into a panel: a lane, a knob well, a list |
| The deepest | `surfaceRecess` | `#2B3446` | the shadow inside a well and under a panel |

The rule that makes the ladder read: **a panel is lit along its top edge and shadowed
along its bottom one; a well is the reverse.** `surfaces::panel` draws the light edge at
`lineHighlight` 70% and a `surfaceRecess` line inside it; `surfaces::well` draws the
`surfaceRecess` line on the outside and a 30% light line inside it. Nothing is flat.

**The squint test.** Blur the window to the point where text is gone. What must remain is
three bands of value: the ground (darkest), the panels (a clear step up), and the wells
inside them (a clear step down), with the accent only where state lives. If a panel and
its ground merge, or a well and its panel merge, the ladder is wrong, not the colour.

**Roles, not new colours.** Every value above is one of his: `--bg`, `--bg2`, `--sh`,
`--hi`. The ladder shifts the *roles* one step down instead of inventing a hex, because
his own engineering directive asks for accessible contrast and his palette is his.

Measured with the WCAG ratio, which is why the panel is `--bg` and not `--bg2`:

| Text on a panel (`#5F6F94`) | Ratio | On the old panel (`#6A7AA0`) |
| --- | --- | --- |
| `--ink #F2F5FA` | 4.59:1 pass | 3.92:1 large text only |
| `--ink2 #C3CDE3` | 3.14:1 large only | 2.68:1 fail |
| tertiary `#9FAFCB` | 2.26:1 fail | 1.93:1 fail |
| accent `#4FC8F0` | 2.59:1 fail | 2.21:1 fail |

So body text sits on `--bg` panels and passes. Secondary and tertiary labels belong on
the wells (`--ink2` on `#36415A` is 6.39:1, accent 5.27:1), which is where the lanes and
rows already are. Accent text on a panel is a known limit of the palette and is used for
state only, never for a sentence: it is 2.59:1, and no arrangement of his four values
makes cyan-on-periwinkle pass. That limit is recorded here so it is not re-litigated.

**Why the ground moved down.** `--bg` at `#5F6F94` was too close to `--bg2` at `#6A7AA0`:
one step of eight in each channel is invisible on a photograph of a screen. The ground is
now `#47536E`, which keeps the periwinkle hue and buys three steps of separation. The
panel and the raised step are still exactly Gate 31's `--bg2` and `--hi`; only the ground
and the wells moved, so the palette is still his.
