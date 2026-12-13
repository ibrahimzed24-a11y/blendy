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
