# PLAN.md

Blendy is a native DJ application for macOS, built on JUCE 8 and C++20, that replaces Gate 31. Gate 31 is reference only: it is not modified, imported or linked.

The engineering method comes from the eighteen skill sources vendored in `skills/` (see `skills/INDEX.md`) and from nothing else. Where none of them covers a decision, the decision is written down under **Decisions the skills do not cover** below, and the smallest option that ships is chosen.

## Define

**Who it serves.** Ibrahim, and the people he is selling to: producers who make tracks with AI or on their own and want to play them as a DJ set without years of deck practice. The product must feel like hardware, not like a web dashboard.

**What milestone one is for.** Prove the engine is real: two decks of decoded audio, analysed on device, playing in sync, mixed with a crossfader and three-band EQ, and handed over by one automated transition driven by the GridTransitionRack engine, quantized to the beat. If those numbers hold on his machine, the rest of the product is features. If they do not, nothing else matters.

**Acceptance criteria** are per milestone below, and every one is checkable by a test, a measured number from `blendy_selftest`, or a screenshot of the running app.

## Decision: the shell

**Chosen (13 December 2026): Option A.** A native C++ application on JUCE 8, macOS and Windows from one build, with Ibrahim's GridTransitionRack linked in unmodified as the transition engine. No web shell, no second runtime, no IPC between UI and audio.

The JUCE deck playback draft is unparked and becomes M1.1; `Source/Analysis/` stays where it is. `ARCHITECTURE.md` carries the lock-free graph, the platform layer, the v1 MVP and v2 lists, and the three constraints (cached stems, Rubber Band time-stretch, no streaming).

**The one decision I need from him before the time-stretch milestone:** which Rubber Band licence Blendy ships under, the GPL (v2 or later) free licence with GPL obligations for the whole app, or the £590 commercial licence with prominent attribution. That is a money decision and it does not block M1.1.

## Milestones

### M0. Repository, method, skills (done)

- Public repo `ibrahimzed24-a11y/blendy`, commit identity `Ibrahim Zid <ibrahimzed24-a11y@users.noreply.github.com>`.
- All eighteen skill sources vendored as markdown; `AGENTS.md` states the method rule; `skills/INDEX.md` lists all eighteen and records catalogue pulls.
- GridTransitionRack vendored unmodified under `third_party/GridTransitionRack`.
- Archive for his Drive: `/downloads/blendy-coding-skills.zip`.
- **Done looks like:** repo builds nothing yet, but `AGENTS.md`, `PLAN.md`, `ARCHITECTURE.md`, `skills/` and `third_party/` are on `main`.

### M1.1 Engine skeleton and real playback

- `Deck` decodes a file into memory off the audio thread and plays it back at 44.1/48 kHz with a fractional read position.
- `MixEngine::render` produces the output buffer the device callback consumes.
- **Done looks like:** `blendy_selftest --synthetic` renders a file end to end; measured output peak is within 0.1 dB of the source peak, and duration matches to within one block.

### M1.2 On-device analysis: tempo, beat phase, key

- Spectral-flux onset envelope, autocorrelation with a log-tempo prior, comb refinement, beat-phase search.
- Chromagram plus Krumhansl-Kessler profile correlation for key, with Camelot code.
- **Done looks like:** a synthetic click track at a known tempo is detected within 0.2 BPM; a C major triad is reported as C maj 8B; a track analysed from a 30 s excerpt and from its full length agree within 0.2 BPM. Analysis of a 6 minute track finishes in under 3 s.

### M1.3 Two decks in sync, EQ and crossfader

- `SYNC` sets the other deck's rate so its BPM matches the master and nudges its beat phase into line.
- Three-band EQ per deck (low shelf, mid peak, high shelf), +/-12 dB.
- Equal-power crossfader.
- **Done looks like:** with two tracks of different BPM, the measured output beat rate after `SYNC` equals the master BPM within 0.1%; a -12 dB low shelf measurably cuts 60 Hz band energy by at least 8 dB; the crossfader is monotonic in each deck's gain and equal-power at centre (-3 dB each).

### M1.4 The automated transition

- One control arms a transition, quantized to the next beat of the master deck.
- The rack's `MacroCurveMapper` drives `DJFilter`, `StereoWidth`, `BeatDelay`, `WashReverb` and `TapeStop` on the outgoing deck's post-fader bus, in the same order the rack's own processor uses.
- The crossfader is driven from its current position to the incoming deck over the transition length, equal-power.
- After the crossfade, the rack keeps running for a 1.6 s tail so delay and reverb ring out instead of being cut.
- **Done looks like:** measured start lands within 1 ms of the beat boundary; progress is monotonic 0 to 1; no sample-to-sample discontinuity at start or end above 1.5x the track's own baseline; the tail is present (energy above -60 dBFS for at least 300 ms after the crossfade completes); the rack's filter measurably lowers spectral centroid during the transition.

### M1.5 The window and the controls

- One window, minimum 1180x800, resizable; dark, hardware-like layout: deck A, mixer, deck B.
- Import two files from disk (file chooser and drag-and-drop); each deck shows waveform, BPM, key, tempo, EQ, play/pause, sync.
- Every visible control does something.
- **Done looks like:** screenshots at 1440x900 and 1180x800, with two tracks loaded and with none; the deck reads as a deck, not as a card.

### M1.6 Packaging and release

- CI builds a universal macOS binary (`x86_64;arm64`) on a macOS runner, runs `blendy_selftest` there, packages an unsigned dmg, and publishes it as a release with a checksum.
- **Done looks like:** a dmg asset URL that downloads, plus the selftest JSON pasted into the release notes.

### M1.7 Report

- The measured numbers, the dmg link, and a plain list of what is not in it.

## Out of scope for milestone one

Key lock and time-stretching (sync changes pitch, like vinyl varispeed); loops and hot cues; library, playlists and search; MIDI controllers; recording and set export; Studio / arranger / Harmonize; phrase or bar-level quantization; waveform zoom and scrolling; light theme.

## Decisions the skills do not cover

- **Whole file decoded into memory** rather than streamed from disk. A 6 minute stereo track is about 125 MB as float; two decks about 250 MB. Chosen because the audio thread must never touch the filesystem and there is no prefetch layer yet. Revisit at M2 with a paged reader.
- **Tempo sync by resampling** (varispeed). It is what a turntable does and it is honest about the missing key lock. Time-stretch is M2.
- **The rack runs on the outgoing deck's post-fader bus** rather than as a master insert, so the filter and echo hit only the track being taken out. The rack's own transport sync is not used: it expects a DAW playhead, and Blendy already owns a sample-accurate beat clock, so the app drives the rack's macro directly.
- **Beat quantization, not phrase quantization**, for the transition start. Eight bars of phrase awareness is M2.

## M1.1 status (13 December, engine pass 1)

Built and measured on a headless Linux box with the real engine code, the real rack and a synthetic pair of tracks (124 BPM A minor, 128 BPM C major, 24 s each):

- tempo: 124.01 and 128.00 BPM against 124.0 and 128.0 (error 0.009 and 0.001 BPM)
- analysis time: 0.18 s per 24 s track
- sync ratio applied to deck B: 0.96882 (124.01 / 128.00)
- transition start error against the beat grid: **-0.007 ms** (sample-accurate block splitting works)
- no click at start or end: max sample delta at the boundaries is 2.6% and 1.5% of the track's own baseline delta
- peak -1.91 dBFS, RMS -17.6 before, -16.1 during, tail present at -17.7 dBFS
- spectral centroid 268 Hz before the transition, 682 Hz during, so the rack's filter is measurably acting

Open, and not to be claimed as working:
- **Key detection is wrong on the minor case.** C major now reads C maj 8B, but an A minor triad reads A# maj 6B. The chroma uses spectral-peak picking with parabolic interpolation, which fixed the major case; the minor case still misplaces the tonic. This is the first fix of the next pass.
- Deck handover still uses a try-lock; the lock-free TrackSlot and retire FIFO from ARCHITECTURE.md are not written yet.
- No GUI, no device layer, no time-stretch, no stems. Those are the next milestones.

## M1.5 status (13 December, first window)

The window exists and runs on a macOS runner. Import by file chooser and drag and drop, on-device analysis, tempo sync, three-band EQ, channel faders, equal-power crossfader, and the rack driving one beat-quantized transition. Unsigned universal dmg published: `v0.1.0-6e730d8`.

Open, in order:
- the deck header drew the deck letter under the track name (fixed, needs a capture to confirm);
- the required captures at 1440x900 and 1180x800 did not exist: the runner display is 1024x768, so the app now snapshots its own window at a requested size (`--capture <png> --size 1440x900`) and CI produces both with two tracks loaded;
- stretch level: measured, 0.02 to 0.48 dB across 0.75x to 1.5x, so no trim is applied;
- not built yet: jog wheels and scratching, filters outside the rack, effects outside the rack, library, cues, MIDI, recording, light theme, and the v2 surfaces in DESIGN.md.

## M1.8 status (13 December, jog wheels, cues, loops)

Both decks have a jog wheel: scratch while stopped, pitch bend while playing with a snap back in 140 ms. Eight hot cues per deck, saved per file in `~/Library/Application Support/Blendy/cues.json`. Beat-quantized loops of 1, 2, 4 and 8 beats with a LOOP toggle. The offline harness asserts the loop wrap (periodicity 0.9994) and the jog scrub (5.33 ms error), and the CI runner runs it on every push.

## M1.9 status (13 December, library)

The library is docked at the bottom: import a folder (recursive scan on a background thread), search by title, folder or path, drag a row onto a deck, or press its `A` / `B` button. Every track is analysed once on import and cached with its overview peaks in `~/Library/Application Support/Blendy/library.json`, so a restart never re-decodes a folder.

The harness mode `--library` asserts the whole path on a real folder: 3 files found recursively (a `.txt` beside them ignored), all analysed, BPM within 0.03 of the truth, the stored analysis identical to a direct analysis of the same file, the overview 192 buckets with a real peak, deduplication on a second import, search by title, by folder and empty, a cache round trip that needs no re-analysis, and the scanner thread finishing all three.

Open, in order:
- key detection on a synthetic pad whose third sits only in a quiet high chord: at 48 kHz it reads the major where 44.1 kHz reads the minor. Both are near-ties on that material; a real track with a third in the low register is not affected. Now handled honestly rather than silently: when the third above the tonic is too weak to decide the mode, the key is reported as two candidates (`A maj 11B OR A min 8A`) with a `*` in the compact readout, and a second key within 0.05 of the winner is reported the same way. The 48 kHz pad now shows both; A min 8A and C maj 8B stay single answers.
- drag and drop between the library and a deck cannot be photographed in a still capture; the `A` / `B` buttons are the same path and are visible.
- not built yet: MIDI, recording, filters outside the rack, effects outside the rack, light theme, stems, and the v2 surfaces in DESIGN.md.

## M1.10 status (13 December, waveform overview and zoom)

The deck waveform is now a zoomed window that follows the playhead, eight seconds across by default and two to thirty with the wheel, with a whole-track strip along the bottom of the same well: played and unplayed peaks, the playhead, cue ticks, the loop region and an outline of the window. Clicking or dragging on either area seeks. Peaks went from 1024 to 16384 buckets per track so the zoomed window is not blocky on a long track.

A still cannot show a wheel or a drag, so the capture stages the decks: deck A mid-track with three cues and a four-beat loop, deck B at 22% with two cues, and the capture waits an extra tick so the seeks have been rendered.

Two defects the captures caught: every vertical mark was built as a rect at the origin and moved along x, so the clip cut grid lines, cue lines and both playheads to a stub; and the staged loop was placed from the position the deck publishes rather than the one it had just been sent to.

## M1.11 status (13 December, MIDI)

Any connected controller can drive the crossfader, both channel faders, the three EQ knobs per deck, play, the loop toggle and all eight hot cues per deck. The top bar has a MIDI LEARN button and a list of targets: arm learn, pick the control, move the knob or press the pad, and the binding is stored in `~/Library/Application Support/Blendy/midi.json`. One target never listens to two knobs and one knob never drives two controls; rebinding either replaces the old one. A controller's CUE button fires hot cue 1, which is the nearest thing to a cue point Blendy has, and that is what the target is named.

MIDI arrives on the device's own thread and is handed to the message thread through a safe pointer, so nothing touches the UI from the MIDI thread. The harness mode `--midi` asserts resolution by channel, number and type, that pitch bend and unmatched messages are ignored, that rebinding replaces on both sides, that a controller sweeps a control's whole range and that an inverted binding flips it, and that the mapping survives a save and reload with every field intact.

## M1.12 status (13 December, recording)

RECORD in the top bar writes a 24-bit stereo wav at the device's sample rate into `~/Music/Blendy/`, named by the minute it started. It taps the buffer the device is playing, after the transition rack, so a recorded set is what was heard. Blocks that could not be buffered are counted and the count is reported when recording stops, rather than leaving a silent gap in the file.

The harness mode `--record` writes two seconds of a known 440 Hz sine at -6 dBFS through the same writer chain, then reads the file back and asserts two channels, 48 kHz, 2.000 s, peak 0.5000 and no dropped blocks.

## M1.13 status (13 December, cueing, trim and meters)

Each deck has a PFL button: the cued deck reaches the headphone bus post-EQ and post-trim, before the channel fader and the crossfader. The headphone pair is built from a cue mix and a phones level. With one stereo output SPLIT sends master left and the cue mix right; with four or more outputs the master takes 1/2 and the headphones 3/4. With nothing cued the headphone side carries the master, so a split output is never left-only on first launch. Each deck also has a gain trim in front of the EQ and a level meter beside its fader.

Measured by `--cue`: solo A 0.6568, solo B 0.6649; both playing with the crossfader hard on B and only A cued gives master 0.6649 and headphone 0.6568, each within 5% of the deck it should carry. Trim at -6 dB moves the level -6.00 dB. Split routing checked with a constant probe, including the first-launch case.

## M1.14 status (13 December, master limiter)

A limiter sits on the summed master at -0.3 dBFS, which is the buffer the device plays and the recorder writes. It is a look-ahead limiter: 72 samples at 48 kHz, which is 1.5 ms, and that is its whole latency. The latency is on the master path only, so the headphone bus is 1.5 ms ahead of the room; that is far below what anyone hears as a delay, and it is the price of not clamping transients. Its gain reduction appears in the status bar, numerically, only while it is reducing. There is no knob and no bypass.

Measured by `--limiter`: a mix 6 dB over full scale (peak 2.000) comes out at 0.9661, exactly the ceiling, with -6.31 dB of reduction. The clamp still catches 7.5% of samples but by at most 0.056 dB, so it is rounding rather than the mechanism. Quiet material comes out bit-identical after the delay, the gain returns to unity within 100 ms of a burst ending, and two decks lifted 12 dB each still come out at 0.9661. Without look-ahead the same test clamped 27% of samples by up to 2.3 dB, which is why the 1.5 ms is paid.

## M2.1 status (13 December, auto-mix queue)

Built to the M2.0 specification. The queue is a second tab beside the library: `ADD` takes the selected library track, `REMOVE`, `UP`, `DOWN` and `CLEAR` edit the run, `BARS` sets the transition length, and `START` loads the first two tracks, plays the first and fires the rack at the mix-out point of each track, hands free, until the queue ends.

Every rule is in `AutoMixQueue`, which has no GUI and no device, so the harness tests the rules themselves. `blendy_selftest --queue`, exit 0: the plan for a 240 s track at 124 BPM with 8 bars is 15.5 s starting at 224.5 s, which is on that track's beat grid and ends exactly at its end; the incoming deck's ratio is 0.969x; 128 into 160 BPM is inside the window; 160 into 100 BPM is 1.60x and is refused with the reason in the plan; keys classify as same, relative, neighbour and clash; a 6 s track clamps its start at zero; bars accept 4, 8 and 16 and settle on 8 otherwise; advancing stops at the last track; reordering and removing keep the queue consistent; and a cue marker overrides the bar count.

### Capture defect, found in the first queue build

The first captures were taken the moment the transition went to `running`, so the 1440x900 shot caught the crossfader at 1% and the 1180x800 shot caught the rack still at `READY`, because the shot gave up waiting after 12 s and the mix-out point was 15.5 s away. Both are misleading evidence. The capture now waits until the transition is at least 35% through and has up to 60 s to get there, and it prints the transition state and progress in the `state:` line so a wrong shot is visible in the log rather than only in the picture.

## M2.2 status (13 December, the mix-out marker)

Built. The marker is cue 8 of the track, so it lives with the other cues and survives a reload. Three things read or write it: `AutoMixQueue::setCueMarker (path, set, seconds)` updates every queued track with that path; the queue row shows `MIX OUT m:ss` in place of the bar length and the deck strip draws the marker at its position; and the `MIX OUT` button in the queue header marks the current row at the playhead of whichever deck holds that track.

This supersedes the note in M2.0 that the marker was a v2 override. The mechanism is unchanged, hot cue 8, but the control is explicit rather than implied, because a cue pad that is also a queue rule is not something he should have to know.

`blendy_selftest --queue` gains `markerByPath`: setting the marker by path plans from it, and clearing it returns the plan to the bar count. The rest of the marker behaviour is the model path already asserted by `markerUsed`, and the pictures are the proof for the row and the strip.

The last row of the queue no longer reports a tempo and key clash against a track that does not exist; it reads `LAST`.

One defect the first marker captures exposed: an active loop on the outgoing deck keeps it from ever reaching its mix-out, so the queue sat at READY with the deck looping and no transition. The queue now takes the loop off the deck it is driving, which is the honest rule, because a queue cannot play a track to its end while a loop holds it.

## M2.0 Auto-mix queue: the specification

The queue is the feature the product rests on: he loads a run of tracks, presses one control, and Blendy plays them in order, firing the transition rack at a point in each track without him touching anything. Everything below is decided before any code is written, because the three questions it raises decide whether it feels like a DJ or like a shuffle button.

### Where the transition starts

**A fixed bar count before the end of the outgoing track.** Not outro detection, and not a manual marker in v1.

- The queue's own length control is in bars: 4, 8 or 16, defaulting to **8 bars**. That length is the transition, and it is what the rack runs for, so the transition ends exactly when the outgoing track ends. Nothing is cut short and nothing is left playing under the new track.
- The start is quantised to the outgoing track's beat grid: `start = duration - bars`, snapped to a beat boundary of that track, never earlier than 0.
- Outro detection was rejected: on a file with no outro it either fires in the wrong place or refuses to fire, and it fails silently. A bar count is predictable, visible on the overview strip before it happens, and one number he can change.
- A manual marker is the v2 override: hot cue 8, when set, becomes the mix-out point instead of the bar count. Not in v1, and the queue shows which rule each row used.

### When the tempos disagree

The incoming deck is synced to the outgoing one: `rate = outgoing BPM / incoming BPM`. The stretcher is the only thing that can do this and it is honest about its window, 0.75x to 1.5x.

- Inside the window: the transition runs, and the queue row shows the ratio, e.g. `128.0 -> 124.0  0.97x`.
- Outside the window: the queue does not silently play it at the limit. The row is marked as a tempo clash, the queue stops before it and says why, and he can either change the queue or press through, which plays at the nearest limit and says that it did.

### When the keys disagree

Keys are compared on the Camelot wheel. Compatible means the same code, a neighbour on the wheel (one number either way, same letter), or the relative pair (same number, other letter).

- Compatible: the transition runs and the row shows both codes, e.g. `8A -> 8B`.
- Incompatible: the transition still runs, because a key clash is a musical choice and not a mechanical failure, but the row carries a clash marker in `color.state.warn` and the status line names both keys. No automatic transposition in v1: shifting a track's pitch to fit is a bigger musical decision than a queue should make on its own.

### What happens at the end of the queue

The last track plays to its end and playback stops. The queue stays visible with the first row selected again, and the status line says the queue finished. It does not loop and it does not silently reload: a queue that restarts itself at 3 a.m. is a bug, not a feature.

### What it looks like

The bottom panel gains two tabs, `LIBRARY` and `QUEUE`. Same height, same rows, no new column and no change to the deck panels.

- A queue row: position, title, BPM, key, the transition rule it will use (`8 BARS` or `CUE 8`), and its clash markers.
- The row that is playing is marked in the accent colour, the next row is marked as next, played rows are dimmed.
- Controls in the queue header: `ADD` (the selected library track), `REMOVE`, `UP`, `DOWN`, `CLEAR`, and `START` / `STOP`. Reordering is by buttons rather than drag: a queue is edited with one hand while the other is on the mixer, and a drag that lands one row off is worse than two clicks.
- While the queue runs, the rack, the length buttons and the crossfader follow it: the same controls move, because the queue drives them rather than replacing them.

### How it is verified

- `blendy_selftest --queue`: the mix-out point for a known track and bar count lands on the beat and inside the track; a tempo ratio inside the window is applied and one outside it is refused with the reason; key compatibility is classified for same, neighbour, relative and clash; the queue advances, stops at the end, and refuses to skip a clash without being told to.
- Captures at both sizes with a queue of four tracks, mid-transition, showing the playing row, the next row and the rack running.

## M3.0 Per-deck filter: the specification

Effects arrive one at a time, each with its own harness assertions and its own captures. The first is the filter, because it is the one a DJ reaches for on every transition and it is the cheapest to make honest.

**One bipolar knob per deck.** Centre is off. Turning left sweeps a low-pass down; turning right sweeps a high-pass up. There is no separate mode switch, no mix control and no resonance control in v1: a filter with three knobs is a filter he has to look at, and this one has to be playable without looking.

**Ranges.**
- Control: -1.00 to +1.00, step 0.01, double-click returns to 0.
- Low-pass corner: 20 kHz at the centre down to 30 Hz at -1.
- High-pass corner: 20 Hz at the centre up to 18 kHz at +1.
- Both exponential in frequency, so the knob travels evenly by ear.
- Resonance: fixed Q = 1.2, which lifts the corner slightly without ringing.

**Where it sits.** After the EQ and before the channel fader, so the meter shows what the filter lets through and the fader stays the last thing in the channel.

**At the centre it is bypassed, not wide open.** A centred knob is bit-identical to no filter, which the harness asserts as 0.0000 dB.

**Implementation.** Topology-preserving state-variable filter (Zavalishin), second order, one per channel, cutoff smoothed over 8 ms per sample, so a fast sweep moves the corner instead of stepping it. Coefficients are only recomputed while the smoothed value is moving.

**What the harness measures** (`--filter`): the bypass error at the centre, the attenuation of 8 kHz at -0.5 and of 200 Hz at +0.5, the passband error at the opposite end of each, the peak and finiteness at full travel with a full-scale sine, the largest sample-to-sample jump when the knob is stepped hard, and the cost per sample.

## M3.1 status (13 December, per-deck filter)

Built. `DeckFilter` holds the DSP with no GUI and no device, `Deck::setFilterAmount` puts it in the channel, and the deck panel gains a `FILTER` knob with a readout (`OFF`, `LP 1.2K`, `HP 240`).

`blendy_selftest --filter`, exit 0: `{"filter": {"bypassDb": 0.0000, "lowPass8kDb": -42.20, "lowPass200Db": 0.37, "highPass200Db": -18.47, "highPass8kDb": 0.03, "extremePeak": 1.1207, "maxStep": 0.0844, "nsPerSample": 42.6, "bypassTransparent": true, "lowPassCutsHighs": true, "highPassCutsLows": true, "extremesStable": true, "noClick": true, "passed": true}}`. At 48 kHz two decks cost about 4 ms per second of audio on the CI machine, well under one percent of a core before his machine is considered.

Not in it: no resonance control, no filter on the master or the cue bus, and the knob is not MIDI-mappable yet (the MIDI target list is indexed per deck, and inserting a target changes the indices of the hot cues behind it; that change wants its own build and its own assertions rather than riding along here).

## M3.2 The echo: the specification and what is built

The second effect is a beat-synced echo on the summed master, in front of the limiter, so its repeats go through the ceiling like everything else.

**Controls (two knobs, no more).** Division and mix. Feedback is not on the faceplate in v1: it is fixed at 0.45, which the harness measures as a 2.25 s tail.

**Divisions**, on the knob, in beats so they follow the deck's tempo including a queue sync: `1/4` = 1 beat, `1/8` = 1/2 beat, `1/8.` = 3/4 beat, `1/2` = 2 beats. Default `1/8`.

**Ranges.** Mix 0..1, where 0 is bit-exact dry. Feedback 0..0.85 in the engine, 0.45 in the app. Damping fixed at 4 kHz in the feedback path, so repeats darken instead of piling up. Tempo comes from the master deck, which is the deck the queue is playing.

**Time changes crossfade, they do not glide.** A division change starts a second read head at the new time and equal-power crossfades over 30 ms. A single gliding pointer was tried first and measured at 1.05 of a sample step at the change, which is a click; the crossfade measures 0.11, which is inside a 1 kHz sine's own step.

**Built and measured** (`--echo`, exit 0): `{"echo": {"delayMsAt124Eighth": 241.94, "delayMsAt60Eighth": 500.00, "firstEchoSample": 12001, "expectedSample": 12000, "decayRatio": 0.485, "ceilingPeak": 2.0757, "ceilingTailSeconds": 10.25, "defaultTailSeconds": 2.25, "maxStep": 0.1142, "steppingPeak": 0.8721, "worstDryDifference": 0.00000000, "nsPerSample": 14.8, "delayMatchesTempo": true, "delayFollowsTempo": true, "echoOnTime": true, "decaysEachRepeat": true, "dryAtZeroMix": true, "ceilingDecays": true, "noClick": true, "passed": true}}`.

The ceiling is proven, not assumed: at the maximum feedback with a sustained full-scale input the echo peaks at 2.08 and its tail falls below -60 dB in 10.25 s, so it is bounded and it dies.

**Not reachable from the faceplate yet.** The engine is wired into the master path, but the two knobs have no home: the middle column has 2 px of slack at 1180x800 and the FX block needs 72 px, which would mean shrinking the transition well below its 96 px minimum. That is a layout decision, and it is with the parent.

## M3.3 The echo's controls: the FX tab

The echo's two knobs live in a third tab of the bottom panel, `LIBRARY / QUEUE / FX`, which the parent chose over shrinking the middle column's transition well. The panel's state line moved out of the queue tab into the panel's own header, so the queue stays readable while the FX tab is open: it reads `AUTO-MIX  4 TRACKS  NEXT: 9.1 S  KEY CLASH  TRANSITION 36%` while a queue runs.

`DIVISION` is stepped (`1/4`, `1/8`, `1/8.`, `1/2`) with the delay time in milliseconds under it, and `MIX` runs 0 to 100% in the same cell, label and readout language as the deck knobs. Both write straight to `MixEngine`, which is where the echo lives.

The capture for this build opens the FX tab with the queue running behind it, which is the proof of the state line condition: the rows are not on screen and the queue is still visible.

## M3.4 The reverb: the specification and what is built

The second effect on the FX tab, on the summed master beside the echo and in front of the limiter. Six parallel combs per channel, each damped at 8 kHz, then three Schroeder allpasses in series.

**Controls (two knobs and one readout).** `DECAY` 0.3 s to 8.0 s, default 1.8 s, and `MIX` 0 to 100% where 0 is bit-exact dry. The readout under `DECAY` shows the setting in seconds and the group carries a `TAIL S` readout beside the knobs. The room's shape is fixed: changing it would be a different reverb, not a knob.

**The decay is in seconds, and the harness measures it.** A 0.1 s burst at 1 kHz, then silence; the energy envelope in 10 ms blocks gives the -60 dB crossing. Measured against the knob: 0.8 s reads 0.85, 2.0 s reads 1.77, 6.0 s reads 5.03, all inside the 25% tolerance. The comb feedback carries a single calibration constant of 1.1, because the loop also loses a little to the damping's phase and to summing six combs, and a knob that lies by a third is worse than a knob with a measured correction.

**Two defects the measurements caught.** The first allpass form was not unity-magnitude, and it cost about half the tail at the longest setting; it is now the canonical Schroeder form. And the wet gain was not normalised per comb, so a long decay was several times louder than a short one; each comb is now scaled by (1 - feedback), which makes the wet level independent of the decay.

**Built and measured** (`--reverb`, exit 0): `{"reverb": {"rt60At0p8": 0.85, "rt60At2p0": 1.77, "rt60At6p0": 5.03, "peakAtMaxDecay": 0.0382, "tailPeak": 0.000078, "maxStep": 0.0654, "steppingPeak": 0.5000, "worstDryDifference": 0.00000000, "nsPerSample": 37.1, "decayMatchesKnob": true, "dryAtZeroMix": true, "boundedAndDies": true, "noClick": true, "passed": true}}`.

**Not in it:** no size, damping or pre-delay controls; no reverb on the cue bus; the mix change is smoothed but the decay change is not ramped in the audible sense, only recomputed every 50 ms.

## M3.5 Effects in the headphones

The cued signal now carries the same echo and reverb the master does, so a tail can be heard in headphones before the room hears it. The master path is untouched: the cue bus has its own effect instances with the same settings, applied after the cue is collected and before the cue mix and phones level, and switching the choice off resets them rather than letting a tail linger.

**The control.** A `CUE FX` toggle between the two effect groups on the FX tab, with a caption that says `HEADPHONES TOO` or `MASTER ONLY`. It applies to both effects, which is why it sits between them and not inside either group.

**Measured** (`--cue`, exit 0): the deck plays half a second, then stops, and the cue's RMS over the following second is measured with the choice off and on. Off: `cueFxRmsOff 0.0000`, because a stopped deck sends nothing to the cue. On: `cueFxRmsOn 0.0180`, which is the tail. And `cueFxMasterOff 0.481055` against `cueFxMasterOn 0.481055`: the master does not change by a sample when the choice changes. Every other cue assertion still passes.

**Not in it:** the effects in the headphones use the same settings as the master, so there is no separate headphone effect setting; the choice is global rather than per deck; and the cue effects are post-PFL only, so a deck that is not cued contributes nothing to them.

## M3.6 Echo feedback on the faceplate

The echo's feedback is now a knob: `FEEDBACK` 0 to 0.85 in 0.01 steps, default 0.45, next to `MIX` in the ECHO group. The echo group's panel readouts drop from three to two, `DELAY MS` and `TEMPO BPM`, because the tail is now a setting he can see under the knob rather than a figure the panel has to print.

Both ends of the range are measured, not assumed. At zero (`feedbackFloor`) there is exactly one repeat and the second is silent. At the ceiling (`ceilingDecays`, `ceilingTailSeconds`) a sustained full-scale input peaks at 2.08 and the tail falls below -60 dB in 10.25 s, so the maximum is a musical maximum and not a runaway.

`--echo`, exit 0: `{"echo": {"delayMsAt124Eighth": 241.94, "delayMsAt60Eighth": 500.00, "firstEchoSample": 12001, "expectedSample": 12000, "decayRatio": 0.485, "ceilingPeak": 2.0757, "ceilingTailSeconds": 10.25, "defaultTailSeconds": 2.25, "maxStep": 0.1142, "steppingPeak": 0.8721, "worstDryDifference": 0.00000000, "nsPerSample": 14.8, "delayMatchesTempo": true, "delayFollowsTempo": true, "echoOnTime": true, "decaysEachRepeat": true, "dryAtZeroMix": true, "ceilingDecays": true, "noClick": true, "feedbackFloor": true, "passed": true}}`.

**Not in it:** the feedback ceiling is fixed at 0.85 and is not itself adjustable; there is no separate feedback for the cue effects; and a feedback change takes effect at the next block rather than being ramped, which at a knob's resolution is inaudible but is not the same as a ramp.

## M3.7 Tap tempo

The echo's tempo can be tapped instead of taken from the deck: a `TAP` button beside `DIVISION` in the ECHO group, with the tapped tempo under it (`128.0 BPM`) or `FOLLOWS DECK` when nothing has been tapped. Alt-click clears it. While a tapped tempo is in force it overrides the deck's tempo for the echo and for the cue echo, and the delay readout follows it.

**The rule, in `TapTempo`.** The median of the last four intervals, not the mean, so one late or doubled tap does not move the answer. A gap longer than two seconds starts a new sequence, one tap is not a tempo, and the result is clamped to 60-200 BPM rather than refused.

`--tap`, exit 0: `{"tap": {"bpmTwoTaps": 120.00, "steadyBpm": 150.00, "fastBpm": 200.00, "slowBpm": 60.00, "oneTapIsNotATempo": true, "twoTapsGive120": true, "steadyGives150": true, "strayTapIgnored": true, "pauseRestarts": true, "clampsAtTop": true, "clampsAtBottom": true, "resetClears": true, "passed": true}}`. The stray-tap case is the one that matters: four taps at 0.4 s and then a 0.52 s one still reads 150.0.

**Not in it:** the tapped tempo is not saved between launches; there is no tap for the transition rack's own tempo, only the echo's; and a tap sequence needs two taps inside two seconds, which is standard but is worth knowing before the first tap looks broken.

## M3.8 MIDI on the deck

The learn list is now one canonical list in `MidiMapping`, in the order a performer reaches for things, and the combo box's item id is that list's index. Nothing counts targets by hand any more.

The order: deck A and B play and cue, the crossfader, the two deck levels, the two deck filters, deck A's eight hot cues, deck B's eight hot cues, then echo mix, echo division, echo feedback, reverb mix, reverb decay, then cue mix, phones and split, then the rest of the faceplate (trim, EQ, PFL, loop per deck) appended last.

**The problem, fixed rather than worked around.** The old code worked out the target from the item index with hand-written arithmetic ("one crossfader, then 17 targets per deck, then three monitor controls"), so inserting a target anywhere before the hot cues renumbered every hot cue after it. The list is now built once, new targets are appended, and `--midi` pins the numbers: index 0 is deck A play, 4 is the crossfader, 9 is deck A hot cue 1, 16 is deck A hot cue 8, 17 is deck B hot cue 1, 24 is deck B hot cue 8, 25 to 29 are the five FX targets. A saved map never depended on these numbers at all, because each binding stores the target's id.

**A second defect the new assertions found:** `MidiTarget::fromId` read the deck out of an id with no deck and got zero, so a saved `CUE MIX`, `PHONES`, `SPLIT` or any of the new FX bindings would have come back as a deck A control. It now returns a master target when the id has no deck.

**Proof that a real message moves a control.** The capture injects an actual MIDI control change, CC 74 on channel 1, bound to deck B's filter, through the same message-thread handler the device callback uses. Deck B's filter moves from `HP 216` to a low-pass setting and the knob turns with it, so the still shows a controller message having moved a control rather than the harness reporting that it would.

`--midi`, exit 0, with the new assertions: `listOrder`, `hotCueNumbers`, `fxTargets` and `idsRoundTrip` all true alongside the existing resolve, replace, range, save and load checks, and the describe line still reads `DECK A HOT CUE 3 NOTE 38 CH 1`.

**Not in it:** no MIDI learn by touching a control on screen (the list is the way in); no note-off handling for latching controls beyond the trigger rules already there; no MIDI clock in or out; and the FX targets are the five on the tab, not the CUE FX toggle.

## M3.9 CUE FX on a button, and the deck's own controls in reach

Two changes, both in the learn list.

**CUE FX is a target.** It is the one control on the FX panel a performer would put on a button, so it is now `cueFx`, a master trigger that flips the headphones-with-effects state and lights or unlights the toggle exactly as the mouse does. It sits on the end of the FX block, index 42, so nothing else moved.

**The deck's trim, EQ, PFL and loop came back into reach.** They were appended after the monitor controls, which read as an afterthought. They now follow their own deck's hot cues: deck A's six at 25 to 30, deck B's six at 31 to 36. The hot cues keep the numbers they have always had (9 to 24), so the pinned assertions did not change, and the FX block and the monitor controls each shifted by twelve.

The list, with its pinned numbers: 0 deck A play, 1 deck A cue, 2 deck B play, 3 deck B cue, 4 crossfader, 5 deck A level, 6 deck B level, 7 deck A filter, 8 deck B filter, 9 to 16 deck A hot cues 1 to 8, 17 to 24 deck B hot cues 1 to 8, 25 to 30 deck A trim, EQ low, EQ mid, EQ high, PFL, loop, 31 to 36 the same for deck B, 37 echo mix, 38 echo division, 39 echo feedback, 40 reverb mix, 41 reverb decay, 42 CUE FX, 43 cue mix, 44 phones, 45 split. Forty-six targets.

**What this moves:** only the combo box's numbering. A binding saved before this build still points at the same control, because it stores the target's id, not its index; a binding saved after it keeps pointing at the same control too.

`--midi` now pins the whole list: `listOrder`, `hotCueNumbers`, `deckControls`, `fxTargets`, `targetCount` (46) and `idsRoundTrip` all true, `passed: true`.

**A second message in the still.** The capture binds a note, channel 1 note 60, to CUE FX and injects it through the same handler, so the still shows the toggle going from lit to unlit next to the filter moving under the control change. Two real messages, two visible moves.

**Not in it:** CUE FX is a trigger only, so a fader or a knob bound to it flips it on every message rather than following the value; and the list is still the way in, with no learn by touching a control.

## M3.10 Record the set

RECORD in the top bar was already wired to a real master tap, and that has not changed: it starts and stops a 24-bit WAV of the master, after the limiter and before the headphone routing. Three things were missing and are now in.

**The running length.** The button reads `STOP` and the length while it records, counted from the samples that actually reached the file rather than from the clock, so the number on screen is the number in the file. `MixEngineSource` counts the samples it writes; the 30 Hz timer formats them.

**48 kHz.** The device is asked for 48 kHz at startup if it opened at anything else. If the device cannot give it, the file is written at whatever the device does run at, and the status line says the rate, so a 44.1 kHz interface never produces a file that claims to be 48.

**A set recorded end to end, measured against the master.** `--record` now does two things. The first is the old writer check. The second is `recordSet`: two synthetic decks, eight beats of transition at 128 BPM, one second of each side either end, rendered block by block through `MixEngine` with every master block kept as a reference. The transition is 3.750 s and the file is 5.755 s, which is 1.000 s of deck A, 3.750 s of transition, and 1.000 s of deck B, rounded up to whole blocks.

`recordSet`, exit 0: `{"recordSet": {"wrote": true, "bytes": 1657448, "sampleRate": 48000, "channels": 2, "samples": 276224, "seconds": 5.755, "expectedSeconds": 5.755, "transitionSeconds": 3.750, "peak": 0.9358, "ceiling": 0.9661, "rms": 0.1415, "clippedSamples": 0, "maxDifferenceFromMaster": 0.000000119, "worstWindowDb": 0.0000, "headRms": 0.1536, "tailRms": 0.1294, "droppedBlocks": 0, "rightRate": true, "rightLength": true, "notSilent": true, "underCeiling": true, "noClipping": true, "matchesMaster": true, "windowsMatch": true, "bothSidesAudible": true, "passed": true}}`

What each number means. `maxDifferenceFromMaster` is the largest difference between the file and the master block that was written to it, over every sample: 1.19e-7, which is one step of 24-bit, so the file is the master and not merely similar to it. `worstWindowDb` is the largest level difference between the file and the master over twelve windows: 0.0000 dB, so a silent, half-length or different take fails. `peak` 0.9358 is under the limiter ceiling of 0.9661 (-0.3 dBFS) and `clippedSamples` is 0, so nothing is at full scale. `headRms` and `tailRms` both non-zero means the recorded set really does contain deck A at the start and deck B at the end.

**The still shows it running.** The capture starts a real recording, so the still carries the live length on the button and the file name, rate and depth on the status line. The capture prints the audio device it got, so a runner with no device says so instead of showing an empty button.

**Not in it:** no separate file per deck, only the master; no recording of the headphones or the cue bus; no automatic splitting on transition; the file is 24-bit WAV only, with no choice of format or bit depth; and the recording is not listed in the app afterwards, so the folder is the only way back to it.

## M3 The library: the folder watch, crates, and the order strip

The library already imports a folder, searches it, drags to a deck and caches its
analysis. M3 adds the three things a working library needs before a set can be
built from it: it keeps up with the folder on disk, it holds named lists, and it
can be ordered and filtered by the two numbers a DJ mixes on.

### M3.1 Folder watch

- The imported folder is the one the app remembers in `library-folder.txt`, which
  is what it re-imports at launch. The panel watches that same file, so it watches
  the folder the app would import.
- Two tiers, because JUCE has no cross-platform watcher and FSEvents would add an
  Objective-C++ file and a run loop for one folder: every 2 s the root and the
  subdirectories of the last listing are stat-ed, and only a directory whose
  modification time moved is listed again; every 30 s the known files are stat-ed
  once so a track replaced in place is re-analysed. No audio is decoded by either.
- An added file becomes a row at once and is analysed on the existing scanner; a
  removed file leaves the library and leaves every crate; a file that changed is
  analysed again.
- **Done looks like:** a WAV written into the folder while the app runs appears in
  the list without a second import; deleting one removes its row; a quiet six
  seconds costs zero directory listings.

### M3.2 Crates

- `CrateModel`: named lists of file paths, at most 24 crates, 24 characters a
  name, unique case-insensitively, persisted to `crates.json` next to the library
  cache.
- `+ CRATE` makes `CRATE 1`, `CRATE 2`, ... and opens the name for typing; a
  second press on a crate's own chip re-opens its name. A row's `+` adds the track
  to the crate in force, `-` takes it out, and with `ALL` in force the button is
  off, because there is nothing to add to.
- **Done looks like:** a crate named, two rows added, the crate shown as its own
  list, the file reloaded from disk with the same members, and a deleted track
  dropping out of the crate.

### M3.3 Order and filters

- One strip under the search row: `ADDED`, `TITLE`, `BPM`, `KEY`, an `ASC`/`DESC`
  button, a key filter and a BPM filter, next to the crate chips.
- `KEY` sorts in Camelot order (1A, 1B, 2A ...); a track with no BPM or no key yet
  sorts last in both directions, because it is not a track at 0 BPM.
- The key filter lists the keys the library actually holds; the BPM filter is ten
  wide bands. Both narrow the same list the search narrows.
- **Done looks like:** BPM ascending and descending measured from the rows on
  screen, a key filter that leaves only that key, a BPM band that leaves only that
  band.

### M3.4 Proof

- `blendy_library_proof` is built from the app's own sources and drives the real
  faceplate: it writes five tracks, sets the remembered folder, presses the real
  chips and row buttons by component id, adds and deletes files behind the app's
  back, and captures 1440x900 and 1180x800 at every state.
- **Done looks like:** every check in `library-proof.json` passing, and the PNGs
  showing the strip, the crate list and the watched file.

Out of scope for M3, and not claimed: renaming a crate from anywhere but its chip;
dragging a row into a crate; crate order and colour; smart crates (filters saved
as a crate); multi-folder watching; analysis on a background thread per folder;
and any change to the queue, the rack, the effects, MIDI or the recorder.

---

## M4. The design round (22 December 2026)

Everything below was done against `DESIGN.md` and the fourteen-point component
contract in section 21, from the reference photographs and Ibrahim's own brief. This
section exists because stages 2 to 6 were being carried in `DESIGN.md` and in commit
messages instead of here, which breaks stage 2. The plan lives on disk from now on.

### M4.1 Periwinkle, the component language, the layout (done, shipped)

- The palette is Gate 31's own: `--bg`, `--bg2`, `--hi`, `--sh`, `--inset`, `--ink`,
  `--ink2`, `--accent`, `--wave`. The near-black block in the same stylesheet is a
  different theme and is not used.
- Two full-width waveforms stacked, the decks side by side under them, the mixer row,
  the library under that. The middle column is gone; every function it held is in
  SETTINGS or on the mixer row.
- Pills, panels, striped lanes, family-letter captions, plugin chips with a 3 px edge,
  knob wells with an accent tick, segmented toggles, monospaced values, row cards.
- **Done looks like:** a 1440x900 and a 1180x800 capture with two tracks loaded, no
  caption colliding with a control, nothing clipped, and the fourteen points each
  either visible or named as not built.

### M4.2 Depth ladder and the waveform's colour (done, commit `1648802`)

- Four grounds: `surfaceBase #47536E`, `surfacePanel #6A7AA0`, `surfaceWell #36415A`,
  `surfaceRecess #2B3446`. A panel is lit on its top edge and shadowed on its bottom
  edge; a well is the reverse. The waveform lane is a well, not a panel.
- The waveform's bars are coloured by frequency band: coral low at the core, cyan mid,
  violet high at the tips, over a dim body of the whole envelope. Played is solid,
  unplayed is 45%.
- Decided (22 Dec, from the measured ratios): the ladder shifts roles, not values. Panel
  is `--bg #5F6F94`, raised is `--bg2 #6A7AA0`, well stays `#36415A`, ground `#47536E`.
  Ink on a panel goes from 3.92:1 to 4.59:1 without a new colour.
- **Done looks like:** the squint test passes (ground, panels and wells separate into
  three values), and a bass-heavy and a hat-heavy stretch of the same track read as
  different colours, not just different heights.

### M4.3 A jog wheel that is a jog wheel (built, capture pending)

- There is a `JogWheel` component and the deck lays it out at 48 px, which reads as a
  knob. Scratching is v1 MVP, so it becomes a platter: 110-150 px, a ring, a centre
  cap, the position mark, and the deck card grows to hold it.
- Built: the platter now takes the card's outer edge at full height, the tempo column
  beside it, instead of being sized from the pads block at about fifty pixels.
- **Done looks like:** the platter visible in a 1440x900 capture at a size a hand
  would use, and `--jogproof` still passing its scratch and bend measurements. Neither
  has been seen yet.

### M4.4 Type scale and contrast (after M4.3)

- One scale with real steps (30 / 20 / 14 / 11) applied everywhere, no value smaller
  than 11 px, and the contrast of every label measured against the surface it sits on.
- **Done looks like:** no label under 11 px, and every secondary label at 4.5:1 or
  better against its own ground.

### M4.5 Library rows as records (after M4.4)

- Each row carries artwork, a mini waveform, the key chip and real columns, instead of
  a title and a folder name.
- **Done looks like:** a row that can be read as a record at 1440x900 without opening
  anything, with the columns aligned across rows.

### Open defect carried through M4

- **Windows startup crash.** An intermittent access violation about half a second
  after `BLENDY FILES LOADING`, on some commits and not others. Shipping blocker. It
  is worked after M4.5, with the dumps and `trail-windows.log` from the failing runs.

---

## Which of the vendored skills are used, and how

Recorded so the folder is a working library rather than an archive. "Opened" means I
read the file for this work; "irrelevant" means it cannot apply to a native JUCE app.

| Source | Read for this work | What it changed, or why it cannot apply |
| --- | --- | --- |
| `jakubkrehel_skills/skills/better-ui` | yes | The concentric radius rule (outer radius = inner radius + padding) and "shadows for elevation, borders for structure". The panel and well edges in `Tokens.h` follow it. |
| `jakubkrehel_skills/skills/better-typography` | yes | Weight 400 or heavier below 18 px, tabular numerals on changing values, one scale with real steps. M4.4 is judged against these. |
| `jakubkrehel_skills/skills/better-layout` | yes | Grouping and section spacing for the library rows in M4.5. |
| `emilkowalski_skills/skills/animate` | yes | Motion vocabulary for the jog and the popup: the enter curve and the durations are tokens, not ad-hoc values. |
| `pbakaus_impeccable` | yes | Its named failure modes are the language of the self-critique in DESIGN.md section 21. The repository is a Node/Rust toolchain: no code is taken, only the critique method. |
| `Leonxlnx_taste-skill` | yes | Art direction and restraint: one accent, no gradient, density as a value. |
| `ibelick_ui-skills` | read | Its own site rules are Tailwind and CSS variables; the applicable part (semantic tokens for text, fills, surfaces and lines) is already how `Tokens.h` works. |
| `OthmanAdi_planning-with-files` | yes | This file. The plan is on disk because of it. |
| `obra_superpowers`, `mattpocock_skills`, `garrytan_gstack`, `multica-ai_andrej-karpathy-skills`, `addyosmani_agent-skills` | partly | The six stages in `AGENTS.md` come from these. Their TypeScript, test-harness and release mechanics do not transfer to a C++ audio app; where they conflict with JUCE's model, `AGENTS.md` wins. |
| `GoogleChrome_modern-web-guidance`, `vercel-labs_*`, `finfin_awesome-frontend-skills`, `alexiseverage_aesthetic-frontend-skills`, `google-labs-code_stitch-skills` (React, shadcn), `full-stack-skills_tauri-skills` | irrelevant | Web platform, React and Tauri. Blendy is JUCE with no web layer, so no rule in them can be applied; they stay vendored because he asked for the corrected list. |
| `sickn33_agentic-awesome-skills`, `VoltAgent_awesome-agent-skills`, `google_skills`, `HoangNguyen0403_agent-skills-standard`, `agentskills_agentskills`, `affaan-m_ECC`, `vercel-labs_skills`, `anthropics_skills`, `google-labs-code_design.md`, `VoltAgent_awesome-design-md` | catalogues | Index and entry documents only. A skill is pulled out when a step needs it, and the pull is recorded in `skills/INDEX.md`. |

The runtime libraries (Tailwind, shadcn/ui, Radix, TanStack, React Hook Form, Vaul,
Motion) remain unused and are recorded as such in `ARCHITECTURE.md`.

### Why the macOS job kept disappearing (22 December 2026)

Two runs had their `macos` job cancelled at about fifteen minutes with **no failing
step**: `50988533596` attempt 1 at 06:31, attempt 2 at 06:47:10 after 15 minutes 2
seconds, and the check-run carries no annotation. Neither workflow file declares a
`concurrency` group, the job's own `timeout-minutes` is 120, and the windows job in the
same run failed on its own with the known startup crash.

So the cancellation is not in the repository: it is the runner side reclaiming or
refusing the macOS job, which also matches how long it sat queued (over ten minutes
each time). The response is not to re-run blind. `linux-captures.yml` builds the same
sources on `ubuntu-latest` and captures 1440x900 and 1180x800 under Xvfb, asserting the
PNG sizes from their headers. For layout, depth, colour and type that is the same
evidence as a macOS capture; for audio devices, packaging and the Windows crash it is
not, and those stay on their own runners.
