# What is measured, what is not, and what a buyer would notice

Written before this goes anywhere near a sales page. Everything in the first column is a number
that comes off a runner or off this machine and can be checked again; everything in the second
is a claim nobody has earned yet.

## Measured, with numbers

| what | number | where |
| --- | --- | --- |
| deck speed | ten seconds of rendering advances the position ten seconds, to the sample | `--deckcheck` |
| two synced decks | drift 0.01 ms over sixty seconds | `--audiocheck` |
| crossfader | equal power, 0.354 at one end to 0.000 at the other, symmetric | `--audiocheck` |
| key lock | 440.50 Hz at rate 1.0 and at rate 1.06, 0.00 cents | `--audiocheck` |
| master level | peak 0.7118 with both decks up, no clipping | `--audiocheck` |
| resizing | 1127 resizes, worst 0.22 ms on the message thread, none over one audio buffer | `--resizeproof` |
| beat grid | 22.2 / 17.1 / 8.8 / 10.8 ms drift across the quarters of a 243 s house track | `--analyse` |
| structure | six sections in order on three of his house tracks, exact on a fixture with a known arrangement | `--analyse` |

## Not measured, and not claimed

- **How it sounds.** No runner has an output device, and nobody has listened on a real system.
  Every level above is a number from a buffer, not a judgement of a mix.
- **Dropout between the engine and the device.** The resize proof measures the message thread.
  A glitch that happens inside the driver, or on the device side of the buffer, is invisible
  from here.
- **Long sessions.** Nothing has run for hours. Memory growth, denormals, echo tails and the
  transition rack's state over a four hour set are untested.
- **Real controllers.** MIDI is checked against the controller map, not against hardware. No
  physical deck, jog wheel or mixer has been connected.
- **Recording to disk under load.** The record path is exercised, not exercised while the
  library scans and both decks play.
- **Other audio interfaces.** Only the default device path has been tried, and only on macOS
  and Windows runners, both without a device at all.
- **His music at his tempo range.** The analyser has been checked on his house tracks and on
  fixtures. Drum and bass at 174, half-time, and tracks with rubato or live drums are untested.
- **Very short and very long files.** Under about two minutes the structure reading is
  deliberately coarse; over twelve minutes the analyser only reads the first twelve.

## What a buyer would notice that we cannot test

- Whether the mix sounds right on their speakers, which is the only test that matters to them.
- Whether it feels right: the platter, the fader, the response to a hand. No human has touched
  it.
- Whether it survives their machine: a different audio interface, a different sample rate, a
  laptop that throttles, a USB hub that drops.
- Whether the library copes with their collection: thousands of files, odd filenames, mixed
  formats, files with no metadata.

## The open transition list on macOS

Not tested on a Mac runner: the popup never appears there (three runners, three commits,
`menuNeverOpened` true after 5400 ms each time, one window). It is tested on Linux, where
the list opens, is drawn, and shows its selected item ticked. On his own machine it has not
been tested at all.

## Output routing to two pairs

The writer that puts the master on one output pair and the cue on another is measured in
the harness (`blendy_selftest --routing`): four cases on four- and two-channel buffers, the
pairs in both orders, split off and on, worst error 0.000000. That is the arithmetic.

What no runner has measured is a real interface with four outputs. The Mac runner's device
reports two channels, so the branch that asks for every output cannot be exercised there
either: the gate reads the app's own trail line (`DEVICE  opened ... N outputs`, and
`DEVICE  split on|off for N outputs`) and that is all it can say. Whether a particular
interface opens all four of its outputs, whether CoreAudio accepts the full-channel setup,
and whether an aggregate device behaves the same way are untested until someone plugs one
in.
