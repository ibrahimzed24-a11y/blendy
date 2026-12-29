# Open bugs on the build he is testing

One list, in one place, so nothing is fixed twice and nothing is missed. Every
entry says what is measured, what the measurement says, and what is still a
guess. Updated 28 Dec 11:10.

## 0. The Windows app crashes at startup, some of the time - OPEN

The Windows job's first step launches the app headless to photograph the cue
marks. On some runs it dies right after `BLENDY COMPONENT BUILT`, with exit code
-1073741819 (access violation), before it writes any proof output. It is not
consistent: 622024f, 4522f76 and 3015ee5 passed that step; 51f8f65, ba621ce,
b724af1 and 3ec30b7 died there.

Two things were fixed while chasing it, both real:

- The cue-mark proof snapshotted a component that might have no size yet; it now
  lays the window out first and refuses to measure an empty strip.
- A lost audio device was reopened from the device-change callback, which fired
  another change, which reopened again: on a runner with no sound card the app
  hammered the driver in a spin. It now retries from the 30 Hz timer, two seconds
  apart, doubling to ten, and clears the count on a successful open.

Still open: the crash itself. The launch log now names the step it died after
(`BLENDY SIZED`, `BLENDY LIBRARY IMPORTED`, `BLENDY FILES LOADING`), and the
Windows artifact carries a dump. Not claimed as fixed until a run that used to
die passes and a run after that passes too.

## 0b. The Windows app crashes as it closes, some of the time - OPEN

The same access violation, a second phase. In the modes proof the app finishes
every measurement, quits, writes `SHUTDOWN done`, and only then dies with exit
code -1073741819; the trail's last lines are `QUIT requested`, `SHUTDOWN done`,
then `CRASH`. The measurements themselves all pass, and the step fails on the
exit code alone.

Not caused by beat jump or the looper. The identical signature appears on
f0b482c and 29c6cec, both from 25 December, before either control existed. Of
the Windows runs checked: fcf6d89, 068b742, a935d51 and dd3a581 passed;
f0b482c, 29c6cec, bbf4852, eb6e25e and d7f5f9e died this way. It is
intermittent, not deterministic, and it is Windows only: the Mac and Linux
proofs of the same commits exited clean.

No stack is claimed: the frames printed (strncpy, _C_specific_handler) are from
an unsymbolised release build and do not name our code. Not fixed. The Mac dmg
is built and measured on its own job and is not affected by this.

## 0g. "The music sounds bad, not hi-fi" - two real causes, both measured

He said the sound coming out was poor quality and every track had to be hi-fi. Two things in
the signal path were doing it, and neither is a matter of taste.

**The master was a mono fold out of one speaker.** Split was turned on for every two-channel
device at open, and split on a stereo output writes `0.5 x (left + right)` to the left channel
and the headphone mix to the right. His output was the MacBook Pro Speakers, two channels, so
the master he heard was mono, at half amplitude, in one speaker. Split is now off unless he
turns it on, and the selector still turns it on when he wants to pre-listen through one output.
A four-output device still gets a real stereo master and a real stereo cue without a setting.

**Every sample of a 44.1 kHz file was interpolated with a straight line.** The deck read the
source with linear interpolation between two samples, and with a 48 kHz device that is every
single sample. Measured against the ideal tone, 44.1 kHz into 48 kHz:

| tone | linear (before) | 4-point cubic (now) |
| --- | --- | --- |
| 1 kHz | 54.6 dB | 89.4 dB |
| 5 kHz | 26.8 dB | 45.0 dB |
| 10 kHz | 15.0 dB | 24.1 dB |

15 dB at 10 kHz is grit on cymbals and hi-hats; that is what "not hi-fi" sounds like. The read
path became a four-point cubic on 28 December and a sixteen-tap Blackman-Harris windowed sinc on
29 December, both measured with the same harness minutes apart: 89.5 -> 114.2 dB at 1 kHz,
46.5 -> 118.3 dB at 5 kHz, 26.4 -> 104.9 dB at 10 kHz, and the 0.4 dB droop at 10 kHz is gone.
The null test against the source file is now a step in the workflow: a 48 kHz file at rate 1.000
through the deck comes back with a largest difference of 0.0 over 575,488 samples. Both are held
by a floor that goes red, so the next change that shortens the filter cannot pass by sounding
"a bit dull".

## 0f. A 123 BPM track that played half again as fast

He said a track labelled 123 BPM felt like 140 to 160 and that the sync was not right. His
photograph settles what happened, and the arithmetic is exact.

Deck B carried "7. Shivoham", listed in the library at 123.0 BPM, with SYNC lit. The platter
read 124.0 and the small pitch readout under its fader read 51.2%. Those two numbers are the
same fact twice: the platter shows the file's BPM times the rate, and the readout shows the
rate. 124.0 at +51.2% means the deck held that track at 82.0 BPM, so sync asked it for
124 / 82 = 1.512 and the deck played it fifty-one percent fast.

So the deck and the library held two different tempos for one file, and nothing reconciled
them. Two things are fixed:

- The library cache never checked its own version: the version was written and never read, so
  a row analysed by an older build kept its old numbers for ever. It is checked now and the
  version is 2, which means his library re-analyses once on the next launch.
- Sync refuses a rate outside a fifth either way. A beatmatch lives inside a few percent; a
  rate of 1.51 is two grids an octave apart, not a beatmatch. The deck is left alone and the
  line says "SYNC NEEDS A GRID FIX: 82.0 AGAINST 124.0 IS 51%", which is a fault he can see
  rather than a track that runs away.

What is not settled: which of the two numbers is right for that file. That needs the file, or
his ear on it with the grid nudged. What is settled is that the app will no longer play a
track half again as fast and call it sync.

## 0e. His first session on the controller: the headphones had nothing to play

He plugged his DDJ-REV1 in, played two tracks, and heard the mix on the laptop's speakers
while the controller's headphone socket stayed silent. His words: sound does not reach the
headphones.

What was measured, from the photograph of his window: the status bar read "MacBook Pro
Speakers" as the output while the MIDI line read "DDJ-REV1, profile Pioneer DDJ-REV1". So the
app was playing to the laptop and had never opened the controller's own interface, which is
the only thing that can feed its headphone socket. Nothing in the app was broken in the
engine: the routing code already puts the master on the first pair and the cue on the second
when a device has four outputs, and the routing writer is measured at 0.000000 worst error.
The fault was that the app never chose that device.

Three things are fixed for it:

- The app now follows the controller's own output. When a MIDI device is connected and an
  output device's name matches it, the output moves there, and the status line says
  "AUDIO IS ON <device>, THE CONTROLLER'S OWN OUTPUT". Punctuation and driver prefixes are
  ignored, so "DDJ-REV1" matches "Pioneer DDJ-REV1" and "DDJ-REV1 MIDI 1". Held by
  `--devicematch`, seven cases of real names, on the runner.
- A device he picks by hand is never overruled by a controller appearing later.
- The status line now says where the master and the cue go, in words: "MASTER 1-2  CUE 3-4"
  on a four-output device, "MASTER LEFT  CUE RIGHT" when a two-channel output is split, and
  "MASTER AND CUE SHARED" otherwise. A wrong choice is visible instead of silent.

## 0d. The audit of 28 Dec: four faults found by reading and walking, all fixed

He asked for a full audit of the app. Four real faults came out of it, three of them on
screens no proof had ever walked, and one of them in a place he would have hit the first
time he opened SETTINGS.

**The settings panel named the transition length in beats, the faceplate in bars.** The
panel offered 4, 8 and 16 BEATS while the BARS row offers 4, 16, 32 and 64 bars, and its
readback mapped anything that was not 4 or 16 beats onto "8 BEATS". With the default
thirty-two bars set on the faceplate, opening SETTINGS said "8 BEATS"; choosing a length
there set a transition of four, eight or sixteen beats, silently replacing the phrase
length. Both controls now carry the same four lengths in the same unit, and the layout
proof opens the panel and fails unless the box says what the row says.

**The BEAT GRID toggle sat on the TRANSITION LENGTH caption.** Its row was at 152 and the
caption under it at 160, so the checkbox was drawn through another row's name. It has its
own row now and the panel is as tall as its six rows rather than three hundred pixels with
a hole in it.

**The picked library row did not follow the list.** When a search narrowed past the picked
row, the pick stayed on the row that was gone: nothing was lit in the list while the well
beside it still named the track that was no longer there, and a search matching nothing left
a pick on a row the library no longer showed. The pick now moves to the first row that is
there, or to nothing when the list is empty. Held by `library-proof.json`
`search/selection-is-a-row-on-screen` and `search/no-match-clears-the-pick`.

**Two controls lost the state they showed.** When the colour came off the interface, the
MIX OUT button and the TRANSITION button kept the code that decided whether they were lit
and lost the line that used it, so both had a dead variable and neither showed its state
except in a word. The queue's MIX OUT now takes the same on state every other control uses:
the pill one step lighter and the word in the accent. The transition button takes the same
state, though it is off the faceplate, so what a DJ reads there is the chip, which already
says ARMED, STARTS ON BAR n, or the bar count while it runs.

**The controller's learn-target box answered nothing.** Picking a control in the box in the
top bar set a value and said nothing: no line, no word, no acknowledgement, so a performer
had no way to know which control the next message would be bound to before he touched the
controller. It now names the control on the status line the moment it is picked.

**The automatic transition had no control a person could press.** The transition button,
its value and its state line were taken off the faceplate when the middle column went, and
what replaced them is the plugin chip that says what the transition is doing. The chip was
only drawn: no mouse handler anywhere on the window, so a transition could be fired by the
queue and by a proof and by nothing a DJ could touch. The chip is the control now: pressing
it fires the transition from the same place the state is read, and `--liveproof` fires it
there, so the four stills of READY, ARMED, RUNNING and TAIL are taken of a transition a
person started by pressing the chip.

All six are held by the layout proof, which now walks six screens rather than one, walks
them with two tracks loaded, and fails any control that answers nothing when pressed. That
last check is what found the learn-target box: the first run with it went red on that box
alone, on all six screens. The full control list is in `layout.out`: 119 controls on the
default screen, 126 with the settings panel open, and one greyed control on each screen,
the cue routing box, which is greyed while SPLIT is on because there is only one output to
share.

## 0a. Controls that were measured but could not be pressed - FIXED AND MEASURED

Found by looking at a capture, not by a proof. On the deck's grid row the bar-phase button
sat past the end of the row at every window size, and the forward nudge went past it at
1180; the proofs press both directly, so both measured green. Pinning them to the end of the
row then squeezed the bar and beat readout to nothing, which is a blank space where the bar
and the beat should be.

Fixed: the grid cluster takes its floor before the length pads take theirs, the pads and the
loop button shrink to their own floor, and the word GRID is the only thing that gives way.
Covered now by `--layoutproof`, which walks every button, slider, combo box and text field at
1180x800, 1280x800, 1440x900 and 1600x1000 and fails on any control with no box or a box off
the window, and which reads each deck's bar and beat readout against the width its own words
need.

## 1. The app closed while he was playing (the crash) - FIXED AND MEASURED

Found by reading the code, not reproduced: two background threads were asked to
stop, their answer was ignored, and the objects they were still inside were
deleted. A second load into the same deck, or a second library import during the
first, was enough. The loader also posted its result holding a bare pointer to
itself.

Fixed in d11077a, linked properly in 5542bc4, both green since. Two measurements
guard it: two loads into one deck back to back end holding the second file, and the
trail at `~/Library/Logs/Blendy/trail.log` is written by a real run with the start,
the device, both files, a status line and the quit.

Still open: a crash report from him, if he sends one. The build he has carries no
symbols, so it will name addresses; every build from 5542bc4 on carries a dSYM.

## 2. SYNC does not work - FIXED AND MEASURED

Fixed in 3e5c8dc. The rate is `(other tempo x other rate) / own tempo`, the readout
shows the tempo being played, and the button is a lit state that releases when the
fader is touched.

Measured (run 3e5c8dc, deck case 6): rate 1.0322, playing 128.001 BPM, readout
"128.0", button lit, against deck B playing 128.00. The proof now reads the screen
and the button, not only the engine.

## 3. Hot cues do not fire from the pads - WAITING ON HIM

The app's own cue buttons work (the cue-pad proof passes), so the cue store is
fine. The current map binds hot cues to channels 8 and 10, notes 0x00-0x07. His
status line reports deck B play on channel 7 note 11, which the current map binds
to channel 2 note 0x0B, so his build's map is not the current one - either a
learned binding saved on his machine shadows the profile, or his build predates
the 17 Dec profile.

Waiting on: one photograph of the status line after a pad press.

## 4. Beatmatching with the jog does not work - FIXED AND MEASURED

Fixed in 3e5c8dc. The bend accumulates (0.25% per tick to 12%), releases 180 ms
after the last detent, and a turn while the deck plays always bends, so a wheel
whose touch sensor covers the whole ring cannot turn every bend into a scratch. A
synced deck's bend is no longer cancelled by SYNC following the other deck.

Measured (run e7191b0, sent through the app's own MIDI entry point): rate 1.00000
before, 1.01250 after five detents, 1.03750 after twenty, 1.00000 after release,
readout "125.6" while playing 125.56. All six checks pass.

Open question for him: scratch while playing is gone. If he wants it, it should be
a switch, not a guess.

## 5. A real track with a pad intro got its grid in the intro - FIXED

Decision taken by main: the grid snaps to the first kick, because a bar line one
beat out is a mixing fault and a missing section label is a convenience. The label
derivation was the actual bug and is fixed with it: sections are now measured over
the whole file, including the beats that fit before the anchor, so the label comes
from what the audio is doing rather than from where the grid happens to begin.

Measured after: the section labels are back to "Intro 12 | Drop 4 | Groove 24 |
Outro 8" and pass, the six-beat lead-in still passes, and on the two real tracks
the grid now starts on the music: rooftop-club 8.1150 s (its first kick is at
8.09 s) instead of 0.02 s inside the intro, keep-me 0.5085 s.

### The finding, for the record

Found on the two CC BY house tracks, not by him. The bar grid on "The Rooftop
Club" starts at 0.02 s, inside an eight second intro; its first kick is at 8.09 s,
which is 17 beats in, so the bars sit one beat off the music and a transition
would start on the offbeat of the bar. keep-me starts its music at about 1.97 s and
its grid at 0.02 s, which happens to be on the lattice.

Two attempts to fix it are in the tree's history and neither is kept. Walking the
anchor forward unconditionally puts rooftop's grid on its first kick and breaks
the section-labels proof, whose fixture has a quiet but rhythmic intro that has to
keep reading as "Intro". Walking forward only out of a stretch with no onsets on
the beat grid cannot tell the two apart: rooftop's intro carries onsets at more
than a quarter of the body's, and the labels fixture's intro is exactly a quarter.

So this is a product decision, not a code one: does the grid snap to the first kick
on a real track even when that costs the "Intro" label on a track with a quiet
intro? Nothing changes until that is answered.

## 6. Recording - FIXED ON A CLEAN MACHINE, HIS FAULT UNEXPLAINED

The button-to-writer path is measured on a CI runner (deck case 15): 8.4 s of
audio at -17.6 dB, the button said it was recording, the file grew. His machine
still fails somewhere the runner does not reproduce; the three candidate failure
points are all now loud or impossible, the file has a fallback folder, the whole
path is on the status line, SHOW opens it, and failures go to the trail. Waiting
on one sentence from him: did the button say STOP and count up.

## 7. The interface

His words: the two waveforms are too far apart and should sit next to each other;
horizontal rather than vertical, with the detail visible; the decks take too much
of the screen at the expense of the library; and he wants an interface that is
comfortable to read detail in. Main has restated all four back to him.

Not started. The key label is the one piece of it already in flight: the deck
header reads "GF min" where the key is G sharp minor, because the sharp sign at
11 px in the default monospaced face reads as an F. The strip render added in
d11077a draws all twenty-four labels at that size so the glyph can be looked at.

## keep-me's grid anchor is not on a kick (20 Dec) - FIXED 20 Dec

Fixed by sampling the low band on the grid the comb search already found, instead of
hunting for the first peak: for the first sixteen grid beats, take the low-band value
at each beat, take their median, and start the grid at the first beat that reaches
half of it. keep-me's first beat is now 1.9600 s, on its first kick, and all seven of
its generated cues land on a beat with none over silence (it was 0.5085 s with 4 of 7
on a beat). The two fixtures and rooftop-club do not move: 0.000 s, 2.8916 s lead-in,
8.1150 s. Its section labels move with the anchor: the Intro label goes, because the
grid now starts where the kick does, and the blocks re-phase. The Outro/Groove
flip-flop across its back half is still there and is a separate fault in the labelling.

What was tried before this and reverted is kept below, because each attempt is a
measurement of what does not work.

The hot-cue measurement puts every generated cue on the grid, and then asks the
audio where the beats are. On keep-me the grid's own anchor is at 0.5085 s while
the first strong kick is around 1.97 s, so cue 1 sits over a flat intro (onset
ratio 0.58) rather than on a beat. Cues 2, 3, 6 and 7 land within 7 ms of an
onset; cues 4 and 5 sit over quiet stretches (ratio 1.37 and 1.13).

The cues are right for the grid the deck plays to. The open question is the
anchor, which is the same one the section labels depend on. Nothing here is fixed
by moving the cues: a cue placed anywhere else would no longer be on the grid.

Two attempts at the anchor, both measured and both reverted:

1. The forward walk looked for a local peak clearing half the loudest onset, with
   its half-beat neighbourhood carrying 35% of the track's median. keep-me did not
   move (0.5085 s, unchanged), and rooftop-club moved from 8.1150 s to 9.0674 s,
   two beats later, which changed its section labels without breaking its grid
   (still 7 cues on a beat).
2. The same, with a whole bar as the neighbourhood and 50% of the median. Same
   result: keep-me unchanged, rooftop still two beats later.

What that means: the onset at 0.5085 s in keep-me is genuinely strong in the
full-band onset envelope, so a threshold on that envelope cannot tell it from the
first kick. The next attempt has to look at what a kick is - energy below about
150 Hz at the onset - rather than how loud the onset is overall. That is not in
the build: the envelope carries one full-band value per frame and no band split.

### Low-band flux: what it gets right and why it is not in the build

A kick is an attack in the low band, so the low band's own flux was the next
attempt. It does put keep-me's grid on its first kick: 1.9600 s instead of
0.5085 s, and its seven generated cues go from 4 on a beat with 3 over silence to
7 on a beat with none over silence. Two things stop it going in:

- On the structure fixture, whose kick is on every beat and whose true first beat
  is 0.000 s, the detector lands at 0.484 s - one beat late - and the bar phase
  comes out 3 where the truth is 0. An onset at the very start of a file is not
  visible to a flux detector that needs a previous frame, so the search skips it.
- On rooftop-club it lands at 60.9688 s: the first kick is much quieter in the low
  band than the loudest low attack a minute later, and a threshold on a share of
  the loudest one skips it.

So the signal is right and the detector is not. The next attempt has to handle the
first frames of a file explicitly and pick the first kick by its neighbourhood
rather than by a share of the loudest one, and it has to pass the fixtures first,
because they are the only material where the true first beat is known exactly.
