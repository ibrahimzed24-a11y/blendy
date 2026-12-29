# The interface pass

He said the interface is the most important thing to him right now (29 Dec 09:00). His four
complaints, in his words as they were restated back to him:

- the two waveforms are too far apart and should sit next to each other;
- horizontal rather than vertical, with the detail visible;
- the decks take too much of the screen at the expense of the library;
- he wants an interface that is comfortable to read detail in.

Nothing here changes what a control does. The engine, the mappings and the measurements stay
exactly as they are, and the layout walk keeps failing any control that is clipped, dead or
off the window at 1180x800, 1280x800, 1440x900 and 1600x1000.

## Where the room is now, at 1440x900

Measured from `MainComponent::resized()` and the 1440 capture:

| band | height | share |
| --- | --- | --- |
| top bar | 44 | 5% |
| deck cards (two, side by side) | 178 | 20% |
| two waveform lanes | 2 x ~105 | 23% |
| mixer row | 44 | 5% |
| tabs + library | ~300 | 33% |
| status bar | 34 | 4% |

The deck card holds a transport row, a length row, two pad rows and a knob row, which is why
it is 178 and why the knobs are small. The library gets what is left.

## Stage 1: the frame

- Library to about 45% of the window: 400 px at 900, which is two more rows plus a taller
  filter line.
- Deck cards to about 150: the pad rows lose their spare vertical padding, the knob row keeps
  its size (a knob smaller than 22 px is a tick, not a control), and the card keeps every
  control it has.
- The two waveform lanes stay one block with no gutter between them, and the block moves
  directly under the deck cards, with no empty band between the cards and the lanes.
- The mixer row stays where it is, between the lanes and the library.

Stage 1 is a frame change only: no control is added, removed or renamed, and the proofs that
press them should all still pass. It ends with a capture at both sizes and a dmg.

## Stage 2: the waveforms

Bigger lanes, a beat grid that can be counted at a glance, cue marks carrying their labels,
the section band, and zoom and follow drawn as controls rather than decoration.

## Stage 3: the library

Taller rows, columns that hold their width, crates down the left, filters that stop crowding
the top line, and the preview well inside the browser rather than beside the tabs.

## Stage 4: the deck strips

Pads and knobs sized for a dark room, labels legible without leaning in, the length row and the
jump pair kept exactly as they measure now.

## Stage 5: the closing pass

DESIGN.md rewritten to match what was built, every control walked at the four window sizes, all
proofs green, a fresh set of stills.
