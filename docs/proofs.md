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
