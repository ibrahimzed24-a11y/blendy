# DESIGN.md

Blendy's faceplate. Every visual decision in this app cites a token from this file. If a value is not a token here, it does not ship: add the token here and to `Source/UI/Tokens.h` in the same commit.

The product is judged as a photograph before it is judged as software.

---

## 1. Visual theme and atmosphere

Blendy reads as **two channel strips and a mixer machined from one plate of dark anodised aluminium**, lit from above by a single cold lamp. It is not a dashboard, not a card grid, not a settings page. It is a piece of hardware you would find in a booth.

- **Dark by default.** The faceplate is near-black, the panels sit a step above it, and the wells sit below it. There is no light theme in milestone one.
- **One accent.** A single signal lime carries every piece of emphasis: the played waveform, the active transport, the armed transition, the focus ring. Nothing else is coloured except the two semantic warnings, which appear only when something is wrong.
- **The waveform is the loudest thing on screen.** Two of them, one per deck, full width of their deck, at least 120 px tall. Everything else is quieter than the waveform.
- **Density like a real mixer.** Controls are packed on an 8 px grid, labels are small and uppercase, and there is no decorative whitespace. Empty space exists only to group.
- **Material, not flat.** Panels have a 1 px top highlight, wells are inset, knobs have an inner ring and a hard shadowless pointer. No glows, no glass, no gradients except the single 2 px highlight along a panel's top edge.
- **Type does the labelling, hardware does the rest.** Readouts are monospaced, labels are uppercase micro-type, track names are the only sentence-case text.

What it must never become: purple or blue SaaS gradients, three equal cards, rounded everything, icons standing in for labels, a "settings" feel, or a browser-default look.

---

## 2. Colour palette

Semantic roles only. Hex values exist once, here. Components reference the role, never the hex.

| Token | Value | Role |
| --- | --- | --- |
| `color.surface.base` | `#0A0B0D` | The faceplate behind everything |
| `color.surface.panel` | `#111316` | Deck panels, mixer panel |
| `color.surface.raised` | `#171A1E` | Transport buttons at rest, readout chips |
| `color.surface.well` | `#050607` | Waveform wells, fader slots, inset readouts |
| `color.surface.overlay` | `#0A0B0DE6` | Drop target veil over a deck while dragging a file |
| `color.line.hairline` | `#23262B` | Panel edges, dividers |
| `color.line.strong` | `#33373D` | Fader slots, knob rings, strong separators |
| `color.line.highlight` | `#2A2E34` | The 2 px top edge of a raised surface |
| `color.text.primary` | `#ECEEF1` | Track names, values, button labels |
| `color.text.secondary` | `#9BA2AB` | Labels, units, secondary readouts |
| `color.text.tertiary` | `#646B74` | Disabled text, placeholders, empty-state copy |
| `color.text.inverse` | `#0A0B0D` | Text drawn on the accent fill |
| `color.accent.signal` | `#D2FF3C` | Played waveform, active transport, armed transition, focus ring |
| `color.accent.dim` | `#7E9A2A` | Accent at rest (hover-out of an accent control), progress track fill |
| `color.state.warn` | `#F0B429` | Analysis confidence low, device unavailable |
| `color.state.error` | `#FF5C46` | Decode failure, device failure |
| `color.wave.unplayed` | `#39404A` | Waveform not yet played |
| `color.wave.played` | = `color.accent.signal` | Waveform behind the playhead |
| `color.wave.grid` | `#1AECEEF1` | Beat grid lines over the waveform (white at 10%) |
| `color.wave.grid.downbeat` | `#3DECEEF1` | Bar lines (white at 24%) |
| `color.focus.ring` | = `color.accent.signal` | Keyboard focus |

Rules:

- The accent is never used as a background for more than one control per view at a time.
- `color.state.warn` and `color.state.error` never appear together with the accent on the same control.
- No colour carries meaning alone: every state that changes colour also changes text, shape or position (see section 8).

---

## 3. Typography

Two families, both system-installed on macOS. Nothing is downloaded.

| Token | Family | Size / line | Weight | Tracking | Case | Use |
| --- | --- | --- | --- | --- | --- | --- |
| `type.display` | `font.ui` | 22 / 26 | 600 | +0.14 em | uppercase | The BLENDY wordmark, once per window |
| `type.title` | `font.ui` | 15 / 20 | 500 | 0 | sentence | Track name in a deck header |
| `type.body` | `font.ui` | 13 / 18 | 400 | 0 | sentence | Status line, dialog copy |
| `type.label` | `font.ui` | 10 / 12 | 600 | +0.12 em | uppercase | Every control label: LOW, MID, HIGH, BPM, KEY, SYNC |
| `type.numeric.lg` | `font.numeric` | 20 / 24 | 500 | 0 | uppercase | BPM readout, transition beats |
| `type.numeric.sm` | `font.numeric` | 11 / 14 | 400 | 0 | uppercase | Tempo percent, elapsed time, key code |

- `font.ui` is the macOS system sans (SF Pro through the JUCE default sans).
- `font.numeric` is Menlo, falling back to the system monospace.
- Numerals are tabular in every readout so values do not jump as they change.
- Maximum three type sizes visible in any one deck panel: `type.title`, `type.label`, `type.numeric.lg`.

---

## 4. Layout and spacing

The window is a fixed frame around a resizable plate. Nothing scrolls, nothing overflows.

| Token | Value | Use |
| --- | --- | --- |
| `size.window.min` | 1180 x 800 | Minimum window; nothing may clip or overflow below this |
| `size.window.default` | 1440 x 900 | The size every screenshot is judged at |
| `size.topbar` | 48 | Wordmark, master BPM, transition state |
| `size.statusbar` | 28 | Device name, sample rate, buffer, messages |
| `size.mixer` | 264 | The mixer column between the decks |
| `size.deck.min` | 420 | Minimum deck width at `size.window.min` |
| `size.deck.header` | 44 | Track name and meta line |
| `size.waveform.min` | 120 | Waveform well height |
| `size.transport` | 56 | Play / sync / load row |
| `size.eq` | 104 | Three-knob EQ block |
| `size.control.min` | 44 | Smallest interactive target, either axis |
| `size.hairline` | 1 | Dividers and panel edges |
| `size.highlight` | 2 | Top edge of a raised surface |
| `space.1` | 4 | Inside a control |
| `space.2` | 8 | Between related controls |
| `space.3` | 12 | Panel padding |
| `space.4` | 16 | Between groups |
| `space.5` | 24 | Panel to panel |
| `space.6` | 32 | Window edge padding |
| `radius.sm` | 2 | Buttons, chips, readouts |
| `radius.md` | 3 | Panels, waveform well |
| `radius.knob` | 999 | Knobs are circles |

Layout rules:

- Three columns: deck A, mixer, deck B. The decks are equal width and mirror each other around the mixer: deck B's EQ block is a mirror of deck A's, so the two inside edges are symmetric.
- Vertical order inside a deck, top to bottom: header, waveform well, transport row, EQ row.
- The mixer column holds, top to bottom: transition button, transition length and mode, progress bar, crossfader, both channel meters.
- Everything aligns to the 8 px grid. A control that cannot sit on the grid is not drawn.
- At `size.window.min` the waveform is the only thing that shrinks; controls keep their sizes and the 44 px target.

---

## 5. Depth and elevation

There are exactly three depths and no shadows.

| Token | Treatment | Use |
| --- | --- | --- |
| `elevation.0` | `color.surface.base`, no border | The faceplate |
| `elevation.1` | `color.surface.panel`, 1 px `color.line.hairline` border, 2 px `color.line.highlight` top edge | Deck panels, mixer panel |
| `elevation.2` | `color.surface.raised`, 1 px `color.line.strong` border | Buttons, chips, readouts |
| `elevation.well` | `color.surface.well` fill, 1 px `color.line.hairline` inner border, no highlight | Waveform, fader slot, inset readout |

- No drop shadows anywhere. Depth comes from the surface step, the hairline and the top highlight.
- A pressed control loses its top highlight and moves its label 1 px down. It does not change colour.
- The waveform well is always inset: it never has a highlight edge.

---

## 6. Components

Each component is specified by tokens only.

**Deck panel.** `elevation.1`, `radius.md`, `space.3` padding, min width `size.deck.min`. Contains header, waveform, transport, EQ.

**Deck header.** Height `size.deck.header`. Left: track name at `type.title` in `color.text.primary`, one line, ellipsised in the middle so both ends of a long name survive. Right: BPM at `type.numeric.lg` and key at `type.numeric.sm`, both in `color.text.secondary`, right-aligned and tabular.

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

## Token map to code

`Source/UI/Tokens.h` is the only place these values exist in C++. Every entry is named after the token above, with dots replaced by underscores.

| Token group | C++ namespace |
| --- | --- |
| `color.*` | `blendy::tokens::color` |
| `type.*` | `blendy::tokens::type` |
| `size.*`, `space.*`, `radius.*` | `blendy::tokens::metrics` |
| `elevation.*` | `blendy::tokens::elevation` |
| `motion.*`, `easing.*` | `blendy::tokens::motion` |
