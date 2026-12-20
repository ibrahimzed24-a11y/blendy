# Acceptance: one complete DJ session

The gate went green while he found six faults in forty minutes by pressing
buttons, so the gate was measuring the wrong things. This is the list the build
is now driven against: the things a DJ actually does, in the order a session does
them, each with a pass condition and the measurement that decides it.

Status words, used strictly:

- **measured** - a proof or a capture decides it, and I have read the result.
- **partial** - something is measured, but not the part that matters to him.
- **unproven** - nothing decides it. It may work; nobody knows.
- **broken** - a measurement or his own report says it fails.

Last updated 20 Dec 10:52, against the build after 663242b.

## 1. Two tracks from his library, analysed before he can touch them

What he does: opens his folder, waits for the rows, loads one onto each deck.

Pass: both decks hold a real waveform and a tempo, the deck shows a clear
"analysing" state while it works, and neither deck can be played into an
analysis that has not finished.

Measured today: **measured**. The library proof imports a real folder and reads
the rows; the load proof waits for analysis before it plays, and a deck with no
track refuses PLAY. The state he sees while a file is analysed is measured now:
a ten minute fixture is loaded through the LOAD button and the deck is read every
quarter second. It said ANALYSING for five samples, PLAY pressed during that time
left it stopped, and the track arrived at 124.0 BPM with the line no longer saying
it was analysing. Analysis of ten minutes takes about 1.2 s, so the percentage
never moved off zero; the line now says ANALYSING without a number rather than
0%, because a number that never moves reads as a hang.

## 2. Start both decks

What he does: presses PLAY on A, then on B.

Pass: both play, both meters move, both playheads advance, and the tempo readout
on each deck is the tempo that deck is playing.

Measured today: **measured** in the engine (deck controls, one press per
recording). The readout half is **broken** - see item 3.

## 3. SYNC, and the played tempo matches on screen

What he does: presses SYNC on the deck he wants to bring in.

Pass: both decks play at the same tempo, the number on screen is that tempo (not
the file's), and the button shows that it is engaged.

Measured today: **fixed in 3e5c8dc, measurement rewritten.** The rate is
`(other tempo x other rate) / own tempo`, the readout shows the tempo being
played, and the button is a lit state that releases on the fader. The proof now
reads the screen and the button, not only the engine.

## 4. Correct a drift with the jog ring, and have it hold

What he does: turns the ring while both decks play, hears the drift close, lets go.

Pass: a turn bends the tempo while the hand is on it, the bend is proportional to
how far and how fast he turns, the deck returns to the fader's rate when he lets
go, and the two decks stay locked afterwards.

Measured today: **changed in 3e5c8dc and now measured.** The bend accumulates
(0.25% per tick to 12%), releases 180 ms after the last message, and a turn while
the deck plays always bends. The proof sends turns through the app's own MIDI
entry point, the way the controller does, and asserts four things: the deck starts
on the fader's rate, five detents move it forward, twenty detents bend further
than five, and letting go puts it back on the fader's rate with the readout
agreeing.

## 5. Four hot cues, jumping between them

What he does: sets cues on the pads, then presses them to jump.

Pass: a set cue stores the position it was set at, a press jumps there, a second
press of the same pad restarts from it, and the pad lights.

Measured today: **partial**. The app's own cue buttons are measured through the
real controls (the cue-pad proof passes), and the controller's pads are now
measured too: the proof sends the note the DDJ-REV1 profile binds to each of the
eight hot cues through the same handler a real message takes, and each one lands
on its cue, on the profile's channel and on channel 7 (the alias his unit
reports). What is still not measured is his hardware itself: the app is proven to
answer both channels through its own MIDI entry point, not proven to answer the
unit on his desk.

## 6. Loop

What he does: sets a loop in, a loop out, and halves it.

Pass: the loop plays round without a click, the loop length is what the label
says, and the pads set the lengths they name.

Measured today: **measured** in the app through the controls (loop, loop length,
halve and double are deck cases), and the engine's loop is measured in the
harness.

## 7. Gain, EQ and filter on both decks

What he does: turns the trim, cuts the lows, sweeps the filter.

Pass: each control changes the sound of that deck only, by the amount the label
says, and returns to flat when it is put back.

Measured today: **measured** per deck through the controls, one recording per
press, with flat noise as the material so a cut is measurable.

## 8. One automatic transition that lands on the bar

What he does: arms the rack, starts the transition, listens.

Pass: the incoming deck starts on its own downbeat, the handover lands on the bar
the rack aimed at, and the transition finishes clean with no gap and no click.

Measured today: **measured** - every mode and two lengths through the real
buttons, the handover alignment, and the armed timing within 128 samples.

## 9. Record the output and play the recording back

What he does: presses RECORD, plays, presses stop, finds the file, plays it.

Pass: the file exists where the app says, its length matches what the button
counted, its content is the mix he heard, and the app tells him where it is.

Measured today: **partial**. The button is now measured as a control: it has to
say it is recording and the file has to grow while the decks play. The file goes
to its own `Recordings` folder, with a fallback folder the app always owns, the
whole path on the status line, and SHOW opens the folder.

Still unmeasured: a recording that is played back inside the app, and the fault
he hit, which fails on his machine and not on a runner.

## 10. Export it

What he does: takes the recording out of the app.

Pass: there is one obvious way to get the file, and it says where the file went.

Measured today: **measured.** RECORD is pressed, the decks play, the recording is
stopped, then SHOW is pressed: the folder the app names has to be the folder the
file is in, and the recording has to be in its own folder rather than the one the
library scans. It passes: the file was written, it was in ~/Music/Blendy/Recordings,
and SHOW named that folder.

## 11. Quit and reopen: library and cues intact

What he does: closes the app mid-set, opens it again.

Pass: the library is there without a rescan, the cues he set are still on their
tracks, and the grids he moved are where he left them.

Measured today: **now measured in two processes.** The first launch imports the
folder, loads a track and sets a cue on it; the second cannot import anything, so
what it sees is what survived. First result: the library came back with its four
entries and the track came back on the deck, both pass; the cue came back at 0.00 s
because the proof pressed the pad in the same turn as the seek, before the seek had
landed. That is the proof's mistake, not the app's, and it is fixed: the pad is
pressed two ticks after the seek.

## 12. Controller connected, then unplugged mid-session

What he does: unplugs the controller while both decks play.

Pass: the audio keeps playing, the app says the controller is gone, and when it
is plugged back in it works without a restart.

Measured today: **fixed and measured.** The run on 8c44c0f took the output away
the way an unplug does and the app found "Apple Virtual Sound Device" again on its
own and said so. The app listens for the
device list changing, describes the device it is on, and asks for a device again
when the current one goes away. The proof closes the device the way an unplug
does and reads what the app did about it.

## 13. It does not close while he is playing

What he does: plays for an hour.

Pass: it is still running, and if it does close, the trail says what it was doing.

Measured today: **partial**. The two use-after-free bugs found on 20 Dec are
fixed and guarded by the two-loads measurement; the trail is written and checked
by a real run. A long session under the controller is not measured, and neither
is a crash report, because the build he has carries no symbols.

## 14. Every track arrives with its hot cues

What he does: loads a track. Nothing else.

Pass: the analysis pass generates the cues with no manual step, the first on the
first beat and then one every sixteen beats, and each one lands on that track's
own grid.

Measured today: **measured**, on a synthetic track and on two real ones. `--autocue`
analyses the audio, generates the cues and measures every one twice: against the
grid the deck plays to, and against the onset peaks in the audio, so a cue that is
arithmetically right but sitting between two beats is caught. The synthetic case
has a 0.75 s lead-in, so a cue at zero would fail it.

- synthetic 128 BPM, 0.75 s lead-in: 7 cues, 7 on a beat, worst grid offset
  0.000 ms, worst onset offset 2.1 ms.
- keep-me.mp3, 124.01 BPM: 7 cues, 7 on a beat, none over a quiet stretch, worst
  onset offset 6.8 ms, after the anchor was put on the first kick (1.9600 s instead
  of 0.5085 s).
- rooftop-club.mp3, 126.01 BPM: 7 cues, 7 on a beat, worst onset offset 7.9 ms.

Cue 8 is the mix-out marker the queue follows, so the generated cues stop at cue
7: seven per track, not eight. A cue he set by hand is never replaced; the
generated one only fills an empty pad.

The pads and the waveform are measured too, and the way this was found is worth
keeping: the capture showed three lit pads on deck A and two on deck B while the app
reported four generated cues on each. The pads were right and the picture was staged:
`stageForCapture` painted its own markers at fractions of the track after the load, so
the still never showed the generated cues at all. The staging no longer touches the
cues. In the capture from e527269 the pixel values in the pad row read four set and
four unset on both decks (FF2F6F7F against FF1B3A44), and the cue markers are drawn on
the waveform.

What is still not measured: that a pad still holds its cue after a long session, and
that the markers are in the right place on the waveform rather than merely present.
The cue times are measured against the audio in `--autocue`; the marks are drawn from
the same array.
