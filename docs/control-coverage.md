# Blendy: where each row of the control checklist is proved

One row per control from `Blendy - Control Checklist.md`, with the pass that presses
it and the check that measures the result. A row is listed here only when the press
goes through the control itself; setup that the proof does (a seek, a mode chosen in
a dropdown, a track loaded before a case starts) is named where it matters.

Artifacts are the ones each CI run uploads: `blendy-proofs` for the check output,
`blendy-captures`, `blendy-library-captures` and `blendy-late-captures` for the stills.

## Decks (A and B)

| Control | Pressed by | Measured by |
|---|---|---|
| LOAD | `--loadtap`: both decks ejected, then the deck's own LOAD button | `loadtap-check.out`: the deck holds the file the picker returned, with tempo, key and length, and the other deck is untouched. The macOS dialog itself is not driven. |
| Library row double-click / A / B | library proof, the row's own A button | `library-proof.json` `load/row-to-deck` |
| PLAY / PAUSE | deck case 20, from a stopped deck with nothing forcing the transport | `deck.out` case 20: silent before, sounding while playing, silent after the second press |
| SYNC | deck case 6 | `deck.out` case 6: deck A's rate becomes the ratio of the two tempos |
| PFL | cue proof, PFL on deck A | `cue.out`: the cue bus carries deck A and not deck B |
| Cue pads 1-8 | `--cuepadsproof`, all eight pads, set then recalled | `cuepads-check.out`: each pad set at the playhead and took it back there |
| LOOP on/off | deck case 5: engaged at six seconds, pressed again at twelve | `deck.out` case 5: the recording repeats at four beats, then stops repeating after the second press |
| LOOP 1 / 2 / 4 / 8 | deck cases 11, 12, 13, 5 | `deck.out`: the period of the recording equals the chosen length at the track tempo |
| GAIN | deck case 0 | `deck.out` case 0: level moves by the amount the readout shows |
| LOW / MID / HIGH | deck cases 1, 2, 3 | `deck.out`: that band falls and the others do not |
| FILTER | deck case 4 | `deck.out` case 4: the top falls while the low stays |
| LEVEL meter | `--liveproof`, deck A playing | `live-check.out` peaks plus the stills: the meter is lit while the deck sounds |
| Jog / waveform click and drag | deck case 8 | `deck.out` case 8: the playhead lands where the click was |
| Zoom | deck case 9 | `deck.out` case 9: the window becomes 30 s |
| EJECT | deck case 17 | `deck.out` case 17: the deck holds nothing, is stopped and is silent |
| Beat jump (forward and back), four beats and eight, sixteen and thirty-two bars | `--deckcase 21`: the jump pair forward and back on both decks at four beats, then the BEAT/BARS toggle pressed and the pads at eight, sixteen and thirty-two bars, each followed by a jump forward and back | `deck.out`: the app reports the numbers it moved by, and the check holds each jump to the length the pads were on (`dir x beats x 60/bpm`, within 5 ms), to a landing on a beat of the grid (within 0.02 of a beat), to the four length pads reading 1/2/4/8 in BEAT and 4/8/16/32 in BARS, to the jump pair saying the bar count, and to a recording with no silent window anywhere |
| Loop in / out / halve / double (the looper) | `--deckcase 22`: IN on a beat, OUT on a later one, then double, then halve, then release | `deck.out`: the loop starts on a beat of the grid (within 0.02 of a beat), its length is the whole number of beats it says, the deck is still sounding one loop later, and the release clears it |
| Beat grid (nudge and bar phase) | `--gridproof`: the deck's own grid buttons, four presses, then the deck's own bar-phase button; `--layoutproof` for both nudges, the readout and the phase button being on the row at every window size | `grid-check.out`: a quarter beat a press, the queue's mix-out on the grid and moving with it, a whole beat leaving it where it was, the grid kept across a restart, and the phase button moving the downbeat one beat without moving the first beat or the mix-out, kept across a restart |
| Jog wheel (controller) | `--jogproof`: CC 0x22 and note 0x36 through the app's own map | `jog-check.out`: ten ticks move a stopped deck a tenth of a second, the clock does not move it under a hand, twenty ticks scratch two tenths, and a turned wheel on a playing deck bends the rate |

## Transition rack

| Control | Pressed by | Measured by |
|---|---|---|
| TRANSITION | `--liveproof`, the plugin chip on the faceplate (the transition button behind it is off the faceplate), and the mode proof for every mode. It arms for the next downbeat of the outgoing deck, using that deck's bar phase, so the fade starts on a bar line | `mode.out` per mode; `live-check.out` for the state line |
| Length 4 / 16 / 32 / 64 bars (16 / 64 / 128 / 256 beats) | mode proof at two lengths, the queue and the live pass at eight; `--layoutproof` for the settings panel naming the same length | `mode.out`: the crossfade duration follows the length. `layout.out`: the settings panel's length box says the length the row has, in the same unit, for the length the app is set to |
| Mode: FILTER WASH / ECHO OUT / TAPE DROP / BASS SWAP / CLUB TENSION | mode proof, one case per mode | `mode.out`: each mode's own signature in the recording |
| CUE MIX | cue proof | `cue.out`: cue-only material appears in the master |
| PHONES level | cue proof | `cue.out`: the cue bus moves, the master does not |
| SPLIT | cue proof | `cue.out`: measured separation between the two outputs |
| Crossfader | deck case 7 | `deck.out` case 7: A falls and B rises across the travel |
| SETTINGS panel (waveform style, colours, zoom, beat grid, transition length and type) | capture pass per area, and `--layoutproof` walking the open panel | `guide-display.png`; `layout.out` for every control in the panel having a box, a word that fits and a handler, and for the length box agreeing with the row |
| The transition button's own state | `--liveproof`, four stills through ARMED, RUNNING and TAIL | `live-check.out` for the state line, and the stills for the button carrying the same lit state every other on control has |
| Echo tempo under tempo match | `selftest --echorate`: the master echo on a deck at rate 0.8, one hit and silence | `echorate-check.out`: the reported delay and the repeats in the recording both equal the deck's real beat period, not the file's |
| Bar one on a lead-in | `selftest --leadin`: a track whose music starts after six beats of silence, analysed | `leadin-check.out`: tempo found, and bar one (first beat plus bar phase) a whole number of bars from the first kick within a tenth of a beat. Before the fix it came out 0.975 of a beat off on a six-beat lead-in, which is the same defect the two real tracks nearly escaped by luck |
| Handover beat phase | `selftest --handover`: the rack's own start of the incoming deck, on a fixture whose first kick is 0.31 s in | `handover-check.out`: the analyser finds the lead-in, the rack starts, the two decks' beats agree within 6 ms, and the handover lands on a downbeat of the outgoing deck |
| Transition state line | `--liveproof`, the transition button | `live-check.out`: READY, ARMED, RUNNING and TAIL in order, with the strip saying RUNNING and TAIL; four stills |

## Bottom panel

| Control | Pressed by | Measured by |
|---|---|---|
| LIBRARY / QUEUE / FX tabs | capture passes per tab | `capture-library-1440x900.png`, `capture-1440x900.png`, `guide-*.png` |
| IMPORT FOLDER | library proof | `library-proof.json` `library/import`, plus `capture/01-...` |
| Search box | library proof, typed into the search box | `library-proof.json` `search/narrows-the-list`, `search/clearing-restores-the-list` |
| Sort (column + ASC/DESC) | library proof, the BPM chip and the direction chip | `order/bpm-ascending`, `order/bpm-descending` |
| BPM / key filter bands | library proof, the two combos | `filter/key-matches-every-row`, `filter/bpm-band` and the strip lines |
| Crate + / - | library proof, the crate button and the row buttons | `crate/*` |
| Picked row follows the list | library proof, a search that narrows past the picked row and one that matches nothing | `library-proof.json` `search/selection-is-a-row-on-screen` and `search/no-match-clears-the-pick` |
| Crate buttons (saved crates) | library proof | `crate/view-shows-crate`, `crate/chip-shows-count` |
| Queue START / STOP | deck case 14 and the queue evidence | `deck.out` case 14: the queue runs, the rack fires, deck B takes over |
| Queue bars 4 / 8 / 16 | queue evidence, the bars buttons | planned starts at 22.256, 20.321 and 16.45 s for 4, 8 and 16 |
| Queue row click | queue capture | `capture-1440x900.png` with the queue running |
| CUE FX | cue proof, the CUE FX button | `cue.out`: the cue bus keeps sounding after the deck stops, the master does not |

## Top bar

| Control | Pressed by | Measured by |
|---|---|---|
| RECORD | deck case 15, the RECORD button | `deck.out` case 15: the file exists, is not silent, and matches the time it ran |
| MIDI LEARN | `--midicheck` | `midi-check.out`: an unbound CC learned onto the chosen control, the button disarmed itself, the fader travelled |
| MIDI target box | capture pass; `--layoutproof` presses nothing but fails any control with no handler, which is how this box was found dead | `guide-midi.png`; `layout.out`: the box answers when it is picked and names the control the next message binds to |
| TAP TEMPO | `--loadtap`, five presses on the TAP button | `loadtap-check.out`: the tempo matches the intervals the app's handler saw, and reaches the readout, the echo override and the delay |
| Master BPM readout | any still | the number in the top right of every capture |

## Audio status and device selection

| Control | Pressed by | Measured by |
|---|---|---|
| Output device selector | `--deviceproof`, the selector itself | `device-check.out`: the list, the open device, and the engine still rendering across the reopen |
| Audio status line | `--deviceproof` and `--nodeviceproof` | both states: device name, rate and buffer; and the refusal line with the box reading NO OUTPUT DEVICE |
| Play with no device | `--nodeviceproof`, PLAY on deck A | `nodevice-check.out`: the refusal names the deck, the deck stays stopped, nothing renders |

## What no pass can show

- The macOS file dialog opening: LOAD is proved from the press onward, with the
  picker stood in for.
- A real controller: the map is proved against the messages a DDJ-REV1 sends, not
  against the hardware, and there is no light feedback.
- Two physical outputs: the device proof reopens one device and shows the engine
  keeps rendering; it cannot switch between two interfaces on a runner with one.
- How any of it sounds: every level in this document is measured from the app's own
  recording, and nobody has listened to it.
- Tracks whose first beat is not at zero: every generated fixture starts its first
  kick at 0.000 s, so a deck started from the top of its file is on the beat by
  accident. `--handover` is the one proof built on a lead-in fixture, and it is the
  reason the handover alignment is measured at all.
