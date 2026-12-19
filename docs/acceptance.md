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

Last updated 20 Dec 00:50, against commit 5542bc4.

## 1. Two tracks from his library, analysed before he can touch them

What he does: opens his folder, waits for the rows, loads one onto each deck.

Pass: both decks hold a real waveform and a tempo, the deck shows a clear
"analysing" state while it works, and neither deck can be played into an
analysis that has not finished.

Measured today: **partial**. The library proof imports a real folder and reads
the rows; the load proof waits for analysis before it plays. What is not measured
is the state he sees during analysis, or a file slow enough to notice.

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

Measured today: **broken**. The proof asserts the engine's rate, which is not
what he reads. The rate rule also ignores the other deck's rate, and the button
never lights.

## 4. Correct a drift with the jog ring, and have it hold

What he does: turns the ring while both decks play, hears the drift close, lets go.

Pass: a turn bends the tempo while the hand is on it, the bend is proportional to
how far and how fast he turns, the deck returns to the fader's rate when he lets
go, and the two decks stay locked afterwards.

Measured today: **unproven**, and the bend as built cannot pass: 0.4% per message
with no accumulation, and any turn while the touch sensor is on scrubs instead.

## 5. Four hot cues, jumping between them

What he does: sets cues on the pads, then presses them to jump.

Pass: a set cue stores the position it was set at, a press jumps there, a second
press of the same pad restarts from it, and the pad lights.

Measured today: **partial**. The app's own cue buttons are measured through the
real controls (the cue-pad proof passes). The controller's pads are not: the map
binds them to channels 8 and 10 and his build reports channel 7.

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

Measured today: **partial**. The writer is measured in the harness (a real WAV
with the right length and content) and through the button in the deck proof. What
is not measured: that he can find the file. The app writes to `~/Music/Blendy`,
never shows the path after eight seconds, and has no way to reveal it - and that
folder is the same one his library may be scanning.

## 10. Export it

What he does: takes the recording out of the app.

Pass: there is one obvious way to get the file, and it says where the file went.

Measured today: **unproven**. There is no export or reveal control at all. The
recording is the export, and the app does not say so.

## 11. Quit and reopen: library and cues intact

What he does: closes the app mid-set, opens it again.

Pass: the library is there without a rescan, the cues he set are still on their
tracks, and the grids he moved are where he left them.

Measured today: **partial**. The library cache and the cue store are written and
read back inside one run; nothing measures a real quit and reopen.

## 12. Controller connected, then unplugged mid-session

What he does: unplugs the controller while both decks play.

Pass: the audio keeps playing, the app says the controller is gone, and when it
is plugged back in it works without a restart.

Measured today: **unproven**, and likely broken: there is no device-change
handling at all. Nothing listens for the device list changing, and the app only
opens a device from the selector.

## 13. It does not close while he is playing

What he does: plays for an hour.

Pass: it is still running, and if it does close, the trail says what it was doing.

Measured today: **partial**. The two use-after-free bugs found on 20 Dec are
fixed and guarded by the two-loads measurement; the trail is written and checked
by a real run. A long session under the controller is not measured, and neither
is a crash report, because the build he has carries no symbols.
