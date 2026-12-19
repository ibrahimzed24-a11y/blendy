# Open bugs on the build he is testing

One list, in one place, so nothing is fixed twice and nothing is missed. Every
entry says what is measured, what the measurement says, and what is still a
guess. Updated 20 Dec 00:46.

## 1. The app closed while he was playing (the crash)

Found by reading the code, not reproduced: two background threads were asked to
stop, their answer was ignored, and the objects they were still inside were
deleted. A second load into the same deck, or a second library import during the
first, was enough. The loader also posted its result holding a bare pointer to
itself.

Fixed in d11077a, linked properly in 5542bc4. Two measurements now guard it: two
loads into one deck back to back must end holding the second file, and the trail
at `~/Library/Logs/Blendy/trail.log` must be written by a real run. Neither
measurement existed before.

Still open: a crash report from him, if he sends one. The build he has carries no
symbols, so it will name addresses; every build from 5542bc4 on carries a dSYM.

## 2. SYNC does not work

Three separate faults, all real:

- the rate is `other file tempo / own file tempo`, which ignores the other deck's
  own rate, so alternating the two buttons never locks;
- the BPM readout shows the file's tempo, not the tempo being played, so after a
  sync the decks still read 123.0 and 126.0;
- the button is not a toggle and nothing sets a state on it, so it never lights.

The proof passed because it asserts the engine's rate, not what a DJ reads.
Fix agreed with main: `rate = (other bpm x other rate) / own bpm`, a lit toggle
that releases when the fader is touched, the played tempo shown where the eye
lands, and the proof asserting the played tempo. Not started.

## 3. Hot cues do not fire from the pads

The app's own cue buttons work (the cue-pad proof passes), so the cue store is
fine. The current map binds hot cues to channels 8 and 10, notes 0x00-0x07. His
status line reports deck B play on channel 7 note 11, which the current map binds
to channel 2 note 0x0B, so his build's map is not the current one - either a
learned binding saved on his machine shadows the profile, or his build predates
the 17 Dec profile.

Waiting on: one photograph of the status line after a pad press.

## 4. Beatmatching with the jog does not work

The bend exists and is wired: jog rotation is CC 0x22 per deck channel, the touch
sensor is note 0x36, and a turn while playing sets `rate = faderRate x (1 + ticks
x 0.004)`, clamped to +/-10%, released 140 ms after the last message.

Two things are wrong with it as a beatmatching tool:

- the amount is set by the last message only, never accumulated, so a slow turn
  holds 0.4% (about 0.5 BPM at 124) and a fast spin reaches the clamp. It is
  proportional to how fast he turns at that instant, not to how far he turns;
- the app decides "scratch" before "bend": any turn while the touch note is on
  scrubs the track instead of bending it. If his REV1 reports touch for the whole
  wheel rather than only the top, holding the ring to bend scratches instead.

Waiting on: one photograph of the status line while he turns the ring, which says
whether the turn arrives, whether it is mapped, and whether touch is held with it.

## 5. The interface

His words: the two waveforms are too far apart and should sit next to each other;
horizontal rather than vertical, with the detail visible; the decks take too much
of the screen at the expense of the library; and he wants an interface that is
comfortable to read detail in. Main has restated all four back to him.

Not started. The key label is the one piece of it already in flight: the deck
header reads "GF min" where the key is G sharp minor, because the sharp sign at
11 px in the default monospaced face reads as an F. The strip render added in
d11077a draws all twenty-four labels at that size so the glyph can be looked at.
