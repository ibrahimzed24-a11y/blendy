# ARCHITECTURE.md

**Decision (13 December 2026):** Blendy is a native C++ application on JUCE 8, macOS and Windows from one build, with Ibrahim's GridTransitionRack linked in unmodified as the transition engine. No web shell, no second runtime, no IPC between UI and audio.

## Real-time constraints (binding)

These are constraints, not preferences. They hold for every line that runs in the audio callback.

- **No allocation.** Every buffer, filter, smoother, queue and scratch block is sized in `prepare`, before the device opens.
- **No locks.** No mutex, no spin lock, no `try`-lock in the callback. Thread handover is atomics plus lock-free queues only.
- **No file or network IO.** Decoding, analysis, stem separation and artwork happen on worker threads.
- **No logging.** Telemetry is written to atomics and read by the UI.
- **No UI-driven audio.** The callback never waits on a frame, a paint or a promise. If the UI stalls, audio keeps running.
- **Platform parity behind one abstraction.** CoreAudio and WASAPI/ASIO are reached through one device interface; nothing in the engine may know which platform it is on.

## Licensing and budget (binding)

**His constraint, in his terms: the budget is $0, everything free and open source.** That decides four things, and two of them interact.

**JUCE is GPLv3, and so is Blendy.** The free JUCE licence is the GNU GPL v3. Linking JUCE into Blendy makes the whole application a GPLv3 work: the complete source must be available to anyone who receives the binary, and anyone who receives it may redistribute it under the same terms. He may sell it. He may not sell it as closed source. The repository carries the GPLv3 text in `LICENSE`, and every binary ships with the corresponding source, which is this public repository at the released commit. The only way to close the source later is a JUCE commercial licence, which costs money; that price and that decision are his, not ours, and nothing in this build may quietly assume either answer.

**Time-stretch is Signalsmith Stretch, decided and vendored.** Ibrahim made it official on 13 December: it is a core part of the v1 engine, not an option. It is MIT, so it adds no obligation beyond the GPLv3 that JUCE already imposes. It is vendored in `third_party/signalsmith-stretch` at commit `88061fd4eda56a2353c5d65c74aa3f4ccf76f9da`, with `LICENSE.txt` intact, together with its own header-only dependency `third_party/signalsmith-linear` at commit `7bb1c8f36794d6980080ce817c91f8da8fe56a66`. It is the **only** implementation behind the `TimeStretchEngine` interface: one factory, no fallback path, no second engine behind a flag. The interface stays so a paid engine could drop in later if he ever pays for one. Rubber Band was rejected because its free licence is the GPL and its commercial licence starts at £590.

Measured level behaviour, so nobody has to guess: `blendy_selftest --stretch-levels` renders the same material at 0.75x, 0.85x, 0.96882x, 1.10x, 1.25x and 1.5x and compares RMS against unity. The difference is between 0.02 dB and 0.48 dB across the whole allowed range, so **no gain compensation is applied**: a trim inside half a decibel would be inside the measurement noise and would itself be an unmeasured change.

Two rules from its own documentation are binding:

- **It is up to ten times slower when built without optimisation**, so its translation unit is compiled with `-O2` even in Debug builds (`CMakeLists.txt`, `set_source_files_properties`). Nobody will debug a build that crawls.
- **It sounds best between 0.75x and 1.5x.** v1 offers no rate outside that range, and the UI must not present one: the engine clamps to `[0.75, 1.5]` and the tempo control is drawn inside it.

**Stems are Demucs or an ONNX Runtime model, both free, run once per track.** Separation runs at import, on a worker, and the stems are written to a cache beside the library. Nothing separates audio in the callback. On his 2018 Intel MacBook Pro with CPU inference only (no CUDA, no Apple Neural Engine on Intel), the honest estimate for the four-stem model is **5 to 15 minutes for a six-minute track and 2 to 4 GB of peak memory**, measured against nothing yet and to be replaced by a real number the first time it runs on his machine. The import queue is therefore designed for that: imports run one at a time in the background, the app stays fully usable while they run, a track can be played as a full mix the moment its analysis is done, and stems become available when they are ready.

**Local files only, no network in v1 or v2.** MP3, WAV, FLAC, AIFF, and local playlists. No streaming, no accounts, no sign-in, no telemetry, no update check, no network call of any kind in v1 or v2. The library keeps exactly one seam, a `LibrarySource` interface, so a provider could be added later if a licence ever exists; nothing on screen mentions it, and no control, label or empty state may imply it.

**The transition rack is final.** The GridTransitionRack in `third_party/` is the current version and the last one he is sending. It is vendored unmodified and linked in; if something in it needs to change, that is a conversation, not an edit.

## Thread model

| Thread | Count | Runs | Never does |
| --- | --- | --- | --- |
| Message (UI) | 1 | Window, controls, timers, painting, file dialogs, reading telemetry | Touching engine memory directly, blocking |
| Load worker | 2 (one per deck) | Decode, analysis, waveform peaks, (v2) stem separation | Allocating on the audio thread's behalf, calling the engine |
| Stem worker (v2) | 1 | Separation and cache write | Anything on the critical path of a playing deck |
| Audio callback | 1, owned by the device | Mixing, deck read positions, EQ, filters, rack, transition machine | Allocating, locking, IO, logging |

Two workers, not one: deck B must be able to load and analyse while deck A is playing, and a v2 stem job must not delay a load.

## Queues and handover

| From → To | Mechanism | Type | Capacity | Payload |
| --- | --- | --- | --- | --- |
| UI → audio | `std::atomic` per parameter | one atomic per control | n/a | crossfader, channel gain, 3 EQ gains, rate, play/pause, rack mode, transition length |
| UI → audio | `CommandQueue` | lock-free SPSC ring, `juce::AbstractFifo` | 256 commands | `loadDeck`, `ejectDeck`, `seek`, `armTransition`, `cancelTransition`, `setRackMode`, `setTransitionBeats` |
| audio → UI | `Telemetry` | `std::atomic` block | n/a | per-deck position, bpm, playing, gain reduction, peak meter, transition state, transition progress, master bpm, beat position |
| audio → UI | `EventQueue` | lock-free SPSC ring | 64 events | `transitionStarted`, `transitionFinished`, `trackEnded`, `deviceOverrun` |
| worker → audio | `TrackSlot` | `std::atomic<LoadedTrack*>` plus a retire FIFO | 1 live slot, 32 retire entries | the fully decoded, analysed track |
| worker → UI | `MessageManager::callAsync` | JUCE async message | n/a | progress percentages, analysis results, errors |

**Track handover in detail.** A worker builds a `LoadedTrack` (audio buffer, peaks, analysis) and publishes it by `exchange` on the deck's `TrackSlot`. The audio thread reads the pointer once per block; when it takes a new one it pushes the previous pointer onto the retire FIFO. The worker drains the retire FIFO and frees retired tracks on its own thread. The audio thread never frees, never allocates, never blocks. If the retire FIFO is full the audio thread keeps the old pointer and the worker retries next block, so the worst case is a delayed free, never a stall.

**Why queues and not shared state.** The UI can produce a burst of commands (drag a fader, then press a button, then load a file); the audio thread must consume them in order and must never see a half-applied state. One SPSC ring per direction keeps ordering and keeps the audio thread bounded.

## Beat clock and its publication

The audio thread owns musical time. Each block it computes, for the master deck (the loudest playing deck, else deck A):

```
beat      = (positionSeconds - firstBeatSeconds) * bpm / 60
bar       = floor(beat / 4)
beatInBar = beat - bar * 4
```

and publishes `beatPosition`, `barIndex`, `bpm` and `phaseErrorSamples` as atomics. The UI reads them to draw the playhead, the beat grid and the section meter; it never computes musical time itself, so the picture can never drift from the sound.

## Deck state machine

```
Empty --load--> Loading --decoded--> Analysing --analysed--> Ready
Ready --play--> Playing <--pause/resume--> Paused
Playing --end of buffer--> Ending --reset--> Ready
Any --eject--> Empty        Any --error--> Failed --retry--> Loading
```

`Loading` and `Analysing` run on the worker; `Playing`, `Paused`, `Ending` run on the audio thread; the state is published as an atomic enum with a message-thread copy for the UI. A deck in `Failed` still holds its error text and stays loadable.

**Two decks now, four later.** `MixEngine` owns an array of four deck slots with two enabled in v1. The crossfader and the transition machine address decks by index, and the mixer sums over the enabled set, so enabling C and D is a UI and routing change, not an engine rewrite.

## Transition state machine (wraps his rack)

```
Idle --arm--> Armed --next whole beat--> Running --progress 1.0--> Tailing --1.6 s--> Idle
```

- **Armed** computes samples to the next whole beat from the beat clock and the callback splits its block there, so the start is sample-accurate.
- **Running** sets the rack macro to `progress` each block and drives the crossfader from its start position to the incoming deck with a smoothstep, equal power.
- **Tailing** holds the macro at 1.0 for 0.3 s, ramps to 0 over 1.3 s, resets the rack, and stops the outgoing deck. This is what lets delay and reverb ring out instead of stopping dead.

**Where the rack sits.** On the outgoing deck's bus, after its channel gain and crossfade gain, before the master sum:

```
deck -> EQ -> channel gain -> crossfade gain -> [rack, outgoing deck only] -> master sum
```

So the rack's filter and echo hit only the track being taken out, the incoming track is never filtered, and the FX tails survive the fader closing because they are downstream of it. The rack's own `DawTransportSync` is not used: it expects a DAW playhead, and Blendy owns a sample-accurate beat clock, so the app drives the rack's macro directly. The rack's DSP and `MacroCurveMapper` are used exactly as shipped.

## Platform layer

One interface, `AudioDeviceHost`, with three implementations selected at runtime:

| Platform | Backends, in preference order | Notes |
| --- | --- | --- |
| macOS | CoreAudio (default output, then any device) | No ASIO; CoreAudio covers class-compliant and vendor drivers |
| Windows | WASAPI shared, WASAPI exclusive, ASIO when a driver is installed | Exclusive and ASIO are offered because shared mode adds latency; ASIO is enumerated only if a driver exists |

**Buffer and sample-rate policy.**

- Sample rate: the engine runs at the device's rate. Decks resample per deck (fractional read with the track's own rate ratio), so a 44.1 kHz library plays correctly on a 48 kHz device. Default request is 48 kHz; if the device only offers 44.1 kHz, the engine follows the device rather than forcing a conversion.
- Buffer: default 256 frames (5.3 ms at 48 kHz). The user may pick 128, 256 or 512; the app reports the achieved size and the measured callback load in the status bar. 128 is offered, not defaulted, because a 2018 Intel MacBook Pro at 128 with stems and time-stretch will not be reliable.
- Channels: stereo out is required; mono devices are upmixed. No input is opened.
- Failure: if the device cannot open or is removed, the app reports `NO AUDIO DEVICE` with the reason, keeps the UI alive, and retries on demand. It never blocks the message thread waiting for a device.

## v1 MVP: the core engine

His list, unchanged:

1. Two decks, built to allow four later.
2. Scratching and jog wheels.
3. Pitch and time-stretching.
4. Load and immediate analysis: BPM, key, beatgrid, colour-coded waveforms.
5. BPM and beat sync.
6. Three-band EQ: high, mid, low.
7. High-pass and low-pass filters.
8. Crossfader.
9. Audio effects.
10. His transition engine driving timed transitions and automix.

## v2: the intelligence layer

His list, unchanged:

1. Section analysis, colour-coding intro, verse, buildup, chorus or drop, bridge and outro on the waveform, with a section meter counting bars to the next section.
2. Automatic hot cues placed at each section on load.
3. Real-time stem separation for vocals, instruments and drums, with per-stem level and EQ.
4. A unified library that later adds streaming.
5. MIDI and HID controller support with mapping.

## Three constraints that are facts, not risks

**1. Stem separation is cached, never real-time.** Separation runs once per track on the stem worker, is written to a cache keyed by file hash plus engine version, and the stems are mixed live as three stereo streams. Real-time separation on his 2018 Intel MacBook Pro is not on the table, and nothing in the design pretends otherwise. The cached path must feel live:

- progress is shown on import, per track, in the deck and in the library;
- a track is not loadable until its stems are ready, and the deck says so instead of loading silently without them;
- if separation fails or the cache is missing, the deck loads the full mix and marks the track `STEMS UNAVAILABLE`, which is a state, not an error dialog.

**2. Time-stretching is Signalsmith Stretch, and only that.** Vendored at a pinned commit with its licence, MIT, the only implementation behind `TimeStretchEngine` (`setRate`, `setPitchSemitones`, `process`, `latencySamples`). Optimised even in Debug because it is ten times slower unoptimised, and limited to 0.75x to 1.5x because that is where its authors say it sounds good. élastique (zplane, priced on application) and Rubber Band (£590 commercial) remain possible later behind the same interface; neither is in the build.

**3. Streaming is licensing, not code.** No streaming provider is in v1 or v2, and no network call of any kind. The library keeps one seam, a `LibrarySource` interface (search, resolve, fetch-to-cache, rights flags), so a provider could be added later if a licence ever exists. Nothing on screen may claim or imply streaming, an account, or a sign-in.

## Analysis

One FFT pass, 1024-point Hann windows, 256-sample hop, about 172 frames per second at 44.1 kHz.

- **Tempo.** Spectral-flux onset envelope, slow-trend removal, autocorrelation over 60-200 BPM with a log-tempo prior centred at 122 BPM, comb refinement over +/-2 BPM, beat-phase search on the final period.
- **Key.** Chromagram with a mild frequency tilt, square-root compression, Pearson correlation against Krumhansl-Kessler major and minor profiles over all twelve rotations; Camelot code by lookup.
- **Sections (v2).** Self-similarity over beat-synchronous chroma and energy, novelty curve, segment boundaries snapped to bars, then labels by energy and spectral position (intro, verse, buildup, chorus/drop, bridge, outro). Runs on the same worker after tempo, so the waveform can show sections without a second decode.

## Web-stack dependencies he named

Libraries, not skills, so they are never vendored as markdown. Recorded with the version that would be pinned if Blendy had a web layer; none is used.

| Package | Version to pin | Needed by Blendy | Why not |
| --- | --- | --- | --- |
| Tailwind CSS (`tailwindcss`) | 4.3.5 | No | No DOM. Every control is drawn by JUCE from `DESIGN.md` tokens. |
| shadcn/ui (`shadcn`) | 4.24.1 | No | React component registry. The equivalent is `Source/UI/` and `DESIGN.md` section 6. |
| Radix UI (`@radix-ui/react-primitive`) | 2.2.3 | No | React primitives; JUCE has its own focus and keyboard model. |
| TanStack Table (`@tanstack/react-table`) | 9.3.1 | No | The v2 library is a JUCE list, not a web table. |
| React Hook Form (`react-hook-form`) | 7.93.0 | No | No forms, no React. |
| Vaul (`vaul`) | 1.1.2 | No | Web drawer; the app has no drawers. |
| Motion (`motion`) | 15.0.2 | No | Motion is `motion.*` tokens driving JUCE animations. |

Versions were read from the npm registry on 13 December 2026 and answer "what would we pin", not "what is installed".

## Files

```
Source/
  Analysis/TrackAnalyzer.*    tempo, beat phase, key
  Audio/Deck.*                one deck: buffer, rate, EQ, filters, render
  Audio/TransitionRack.*      adapter around the vendored rack DSP
  Audio/MixEngine.*           four deck slots, crossfader, beat clock, transition machine
  Audio/CommandQueue.h        lock-free SPSC rings and telemetry block
  Platform/AudioDeviceHost.*  CoreAudio / WASAPI / ASIO behind one interface
  Model/TrackInfo.h           track and key metadata
  UI/Tokens.h                 DESIGN.md tokens as code constants
  UI/                         look and feel, waveform, deck view, cue pads, stem strips
  MainComponent.*             layout and wiring
  Main.cpp                    application entry, file arguments
Tests/SelfTest.cpp            offline render and measurement harness
third_party/GridTransitionRack/     vendored, unmodified (transition engine)
third_party/signalsmith-stretch/    vendored, pinned, MIT (time-stretch)
third_party/signalsmith-linear/     vendored, pinned, MIT (its header-only dependency)
```

## Out of scope

Key lock is in v1 through Rubber Band; phrase-level quantization, recording and set export, the Studio/arranger, a light theme and streaming are out of both v1 and v2 as listed.
