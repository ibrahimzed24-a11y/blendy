# What a proof has to say about itself

Every proof in this repo prints, alongside its result, the two things that make the result
mean something: **what it measured** and **what it measured it against**. A number without
both is a rumour.

A proof that returns zero, or an impossible number, or a number that moves a lot after a change
that should not have touched it, is treated as a **broken proof** until it is shown to be the
code. That is the default, not the last resort. The list below is what that rule has already
caught, and every one of them was found by checking the measurement against something that
cannot lie, not by staring at the number.

- **The cue-mark proof** reported zero marks on a deck with seven cues set, twice. It scanned a
  region computed in the deck's coordinates while the waveform is its own component, and it
  demanded that most of a scanned column be cue colour when a cue is drawn as a short tick.
  It gates nothing until it agrees with a capture.
- **The crossfader "dead fifth"** was a four second tone that ran out at three quarters of the
  throw. The deck reaching the end of its track looked exactly like a fader going silent.
- **The "deck runs 0.8 percent slow"** was a block size of 512, which does not divide 48000:
  93.75 blocks a second truncated to 93, so every time in that report was 0.8 percent short.
- **The "sync drifts 15 ms a minute"** compared a source position against an output-time beat,
  which measures the tempo difference rather than the sync.
- **A capture that looked right** was one commit behind, because it was read from an artifact
  of an older run.

The pattern in all five: the measurement's own window, units, or region was the suspect, and
the engine was fine. So a failing measurement is a suspect before the engine is.

## What each proof prints now

| proof | measures | against |
| --- | --- | --- |
| `--deckcheck` | position after ten seconds of rendering | ten seconds |
| `--audiocheck` levels | master and per-deck peaks over sixty seconds | full scale, 1.0 |
| `--audiocheck` sync | phase difference between two beat-matched decks | its own value at the start |
| `--audiocheck` crossfader | level at each tenth of the throw | equal-power cosine |
| `--audiocheck` key lock | fundamental at rate 1.06 | fundamental at rate 1.0 |
| `--analyse` drift | beat position at the end of each quarter | the first quarter's grid |

## 6. A proof measured the lane against the detail window (22 Dec, cue marks)

The packaged app reported `cuesPaired: 2` with `worstErrorPx: 86.31` and one colour
mismatch, on a deck whose four cues were all drawn. The proof asked the strip for "the
window the waveform is showing" and the strip returned the first waveform it held, which
is the detail view, whose window is the eight second zoom. The marks are drawn on the beat
lane, whose window is thirty-two bars, so on a 24 s track the lane covers 61.9 s. Two
rulers on the same track: the expected positions landed 86 px from the drawn ones, and
because the pairing took whatever mark was nearest, a section band column counted as a
paired cue.

Two rules come out of it, both now in the code: a window and the marks drawn in it must
come from one computation (`stripWindow()`, called by the paint and by the proof), and a
proof that pairs must have a tolerance and count what it could not pair (`cuesUnpaired` is
now printed beside `cuesPaired`).

And the same lesson as case 4: the number was not the engine's. Nothing about the deck's
cue placement was wrong. The picture showed four cue lines where their times put them,
measured off the capture: columns at x 26, 199, 372 and 546, 173 px apart, which is four
bars at 124 bpm on a lane covering 61.9 s.

## 7. A popup that never opens on a headless Mac (23 Dec, open transition list)

The capture step asks the app to open the real transition list, put the faceplate in a real
window, and draw every window it owns into one picture. On Linux that works and the picture
is the app with the list open and its selected item ticked. On a headless Mac runner the
popup never appears. Three runners, three commits, one window and no menu every time:

    3e9cb04, runner 22:03Z  -> windows 1, no menu in the picture (900 ms fixed wait)
    e34acc3, runner 23:28Z  -> {"menuNeverOpened": true, "waitedMs": 5400}, windows 1
    6199aa9, runner 00:04Z  -> {"menuNeverOpened": true, "waitedMs": 5400}, windows 1

The last two had the window brought to the front, given keyboard focus, and the menu asked
for again every second for five. Waiting and re-asking both fail, so this is not slowness
and not a timing guess: on that runner the popup does not come up.

What it is not: a defect in the app. The same build opens the list on Linux and draws it
correctly, and nothing about the list's behaviour is different in the two builds.

The decision, so nobody reads a green Mac job as more than it is: the open-list capture is
a Linux-only proof. The macOS job carries a step that prints NOT APPLICABLE with these
readings and does not run the capture. The macOS gate rests on the cue proof, the capture
proof at five sizes, and the soak proof, all of which run there and pass. The grep is not
weakened and the step is not allowed to pass quietly: a person reading the Mac job sees the
line that says the popup was not tested there.

Rule taken from it: when a proof cannot run on a platform, say so in the job with the
readings that justify it. A proof that is quietly absent is indistinguishable from a proof
that passed.

### Case 9: the mark on the structure band was placed on a different time base

The band's blocks are placed by the analyser's duration (`sectionDuration`, from
`setSections`); the mark that shows where the deck is was placed by the deck's own
duration. On the Mac sections capture at commit 8785e7f the deck reported position 40.500
of a 90.00 s track (0.45), and the mark's cap landed at x = 530..536 with the band's first
block starting at x = 37 - about 16 px, or 1.3 s, to the right of where the sections put
0.45. Two durations a percent and a half apart is enough to move a mark on a 1100 px band.

The mark now takes the deck's position in seconds and divides by the same `sectionDuration`
the blocks use, so the two cannot drift apart however the analyser's duration and the
deck's duration differ.

### Case 10: the EQ coefficients written in place did not match JUCE's

The audio callback called `makeLowShelf`, `makePeakFilter` and `makeHighShelf` every 64
samples while a knob moved, and each of those returns a new reference-counted object: an
allocation on the audio thread. The fix is to write the five coefficients into the array
the filter already holds, but only if the numbers come out identical, so a harness case
(`blendy_selftest --eqcoeff`) compares the written-in-place values against JUCE's own
makers across two sample rates, three bands and eight gains.

It failed on the first attempt, which is the point of having it: the peak filter matched to
1.2e-7, the low shelf was out by up to 5.3e-3, and the high shelf by up to 2.7e-1. The
shelf formulae written from the standard reference are not JUCE's. The change was reverted
rather than shipped with coefficients that sound slightly different from the EQ that was
measured, and the next attempt reads the formula out of the vendored JUCE source instead of
from memory.

### Case 11: phrase alignment, and what the two ends are measured against

`blendy_selftest --phrases` runs two transitions with the phrase set to sixteen bars and
the length asked for at sixty-four bars, and measures three things each time: the beat the
transition starts on, the number of beats it actually ran, and the incoming deck's beat at
the handover.

The press is placed mid-phrase on purpose (3.3 s into a 124 BPM track, which is beat 6.8).
Case 0 is the ordinary one: the incoming deck is stopped, the rack starts it on its own
downbeat, so its phrases fall where the outgoing deck's do. The start came out at beat
64.003, the length at 256 beats, and the handover at beat 256.005 of the incoming deck:
both ends on a phrase, to within a two hundredth of a beat.

Case 1 is the two grids that cannot agree: the incoming deck is already playing, cued at
2.0 s, which is beat 4.13 of its own grid. No length can put the end on a phrase of both
decks, so the transition gives up one phrase and says so. It ran 192 beats instead of 256,
`shortened` came back true, and the status line names the shortfall.

The first attempt measured the end after the tail rather than at the handover and read
3.3 beats late, which is exactly the 1.6 s tail at 124 BPM. The measurement was wrong, not
the engine: the tail is the outgoing deck's sound ringing on while the incoming deck keeps
playing.

### Case 12: the elements leave in stages, and the order is the claim

`blendy_selftest --stages` builds a track of four steady tones, one in each band the lane
works on (80, 250, 800 and 5000 Hz), runs a sixteen-bar transition with the lane on and the
mode's own colour off, and measures when each tone has fallen twelve decibels below its
level before the transition.

Measured: kick at 0.28 of the transition, bass at 0.46, mids at 0.54, highs at 0.66. In
order, and each inside its own stretch. Twelve decibels is a drop a DJ hears; one decibel
would be the crossfade, which moves every band together and would make any order look
plausible.

### Case 13: the handover's tail is sixteen bars, and only the kick and bass

`blendy_selftest --tail` plays a track of two steady tones, 80 Hz and 5 kHz, runs a four
bar transition with the tail set to sixteen bars, and measures four points: the level of
each tone before the transition, the high tone four bars after the handover, the low tone
fifteen bars after it, and the low tone seventeen bars after it.

Measured: high tone -14.2 dB before and -56.5 dB four bars after; low tone -14.2 dB before,
-15.3 dB a bar after the handover, -16.5 dB at fifteen bars, and -120.0 dB at seventeen. So
the low band holds through the sixteen bars and the tail ends, and nothing above it
survives the handover.

The first attempt failed twice on the high tone, and both failures were the filter rather
than the test. One pole at each crossover left the hats at -43 dB under the tail, which is
audible: two poles on the kick corner and two on the bass corner took it to -56 dB, which
is what "the kick and bass only" has to mean.

The rack's own short effect tail is unchanged when the tail is set to zero bars, which is
what the mode measurements were written against; the app asks for sixteen bars, and the
tail case asks for sixteen explicitly.

### Case 14: every control a DJ can press has a box on the window

`Blendy --layoutproof` builds the window, sizes it at 1180x800, 1280x800, 1440x900 and
1600x1000 (the window's own minimum is 1180x800, so those are sizes a DJ can drag it to),
walks every visible child and names any button, slider, combo box or text field with no
box or a box that falls outside the window. The rows inside a list that scrolls in its own
viewport are not walked, because a row scrolled out of sight is not a control that has gone
missing.

This exists because the other proofs press controls directly. A control the layout gave no
box to still measures green, and two of them were on the faceplate at the same time: the
bar-phase button sat past the end of the grid row at every window size, and the grid's
forward nudge went past it at 1180. Both were clicked by proofs and neither could be
clicked by a person.

The run prints how many controls it found at each size and names every one without a box;
the gate fails if it names any.

It also measures every button's own word against the box it was given, and fails when the
word needs more room: a box too narrow for its word draws as an ellipsis, and "BE..." is a
control whose name cannot be read. That check was added after three clipping faults in a row
on the same row of the faceplate, each of which a person saw in a photograph before the proof
did.

It also reads the bar and beat readout on both decks at each size, because that is a label
rather than a button: it prints the width the layout gave it and the width its own words
need, and fails if the words need more room than they were given. A readout narrower than
its words is a blank space where the bar and the beat should be, which is how it read at
1180 while the two nudges beside it were pinned to the end of the row.

Three more things since the audit:

- **It walks a faceplate that holds two tracks.** Given files (`--layoutproof a.wav b.wav`,
  which is how the gate runs it), it loads them into the two decks and waits for the
  analysis before walking, so the loop row, the jump pair, the waveform and the grid row
  are on the faceplate it measures rather than the empty one. A run that was handed files
  and got an empty deck fails rather than reporting the empty deck as if it were the one a
  DJ sees.
- **It walks six screens.** The library, the queue, the FX panel, the controller list and
  the settings panel each carry controls the default view does not draw, and a control that
  is dead, clipped or off the window on a screen nobody walks is a fault nobody measures.
  Each screen is staged the way the captures stage it and walked at all four sizes.
- **It fails a control that answers nothing.** A button with no handler, a slider with no
  change handler, a combo box with no change handler and a text field with nothing attached
  are all dead controls: the faceplate offers them and the app ignores them. The proofs
  press controls through their own entry points, so a dead button measured green until this
  check existed. It also prints the whole list of controls on each screen at 1440x900, with
  the dead ones and the greyed ones named, so the audit can say what is on the faceplate
  rather than count it.
- **It holds the settings panel against the row it shares a setting with.** The panel's
  transition length and the BARS row are one setting in two places; the panel used to name
  it in beats while the row named it in bars, so a transition set to thirty-two bars read
  "8 BEATS" in the panel. The walk now opens the panel and fails unless the box says the
  same length the row has.

### The live pass presses the chip, not the button behind it

`--liveproof` fires the transition by pressing the plugin chip on the faceplate, through the
window's own mouse handler, and prints the chip's box with the press. The check fails if the
press came from anywhere else or if the chip had no box. The transition button it used to
press is off the faceplate, and a chip that only draws the state is a readout where the
button used to be: the automatic transition had no control a person could press at all until
the chip took the press.

### Case 15: a beat jump lands on a beat, the length the pads are on, with no break

`Blendy --deckcase 21` plays a flat deck and presses the jump pair four times at four beats:
forward on deck A, back on deck A, then the same pair on deck B. It then presses the BAR
pads, presses the BEAT/BARS toggle beside them, and jumps again, forward and back for each
of eight, sixteen and thirty-two bars, which are thirty-two, sixty-four and one hundred and
twenty-eight beats. The app reports the two
times it jumped between, so the check holds the jump to its own arithmetic rather than
reading a position a second later: exactly `direction x beats x 60/bpm` within 5 ms, and a
landing that sits on a beat of the grid within 0.02 of a beat. For the bar lengths it also
holds the pads themselves to the words they should carry, because a jump of eight bars asked
for by a pad reading thirty-two would measure right and still be wrong. It then walks the
recording in 20 ms windows and fails on any window below -55 dB, because a jump that drops
the sound is a break, not a jump.

The long lengths need a track to land in: thirty-two bars is sixty-two seconds at 124 BPM,
longer than the twenty-four second fixtures, so this case runs on a hundred-and-twenty second
track written by `--makelong 120`. A jump that would run off the end is clamped to the last
beat of the track, which is why the case is given a track every length fits inside.

The jump is a position change on the audio thread, quantised to the grid from the first
downbeat (bar phase included), so a jump of whole beats from a beat always lands on a beat.

### Case 16: the looper makes a loop that is whole beats on the grid, and resizes it

`Blendy --deckcase 22` presses IN, then OUT a few seconds later, then doubles, then halves,
then releases. The app reports the start, the end and the length of every press. The check
holds the start to a beat of the grid within 0.02 of a beat, the length to the whole number
of beats it claims within 0.02, and the deck to still carrying sound one loop later. Halving
and doubling are computed as whole beats from the same start, so a resize cannot walk the
loop off the grid.

The loop itself is the deck's own sample-accurate wrap, so it repeats without a seam. If the
grid moves under a running loop (a nudge or a bar-phase press), the loop is laid again on
the new grid at the same length, which is what "smart" has to mean: it corrects itself
instead of repeating a beat out.
