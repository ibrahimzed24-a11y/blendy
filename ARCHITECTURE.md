# ARCHITECTURE.md

Blendy is one native desktop process with one audio engine. There is no server and no runtime model.

## The shell is not chosen yet

Ibrahim has asked for macOS and Windows, and has put two shells to himself. Until he answers, **no engine or UI code is committed**. `DESIGN.md` and this document describe what is true either way; the two options below describe what each one costs.

### Option A: JUCE 8, C++20, one native shell

One language, one process, one audio stack. JUCE already wraps CoreAudio on macOS and WASAPI/ASIO on Windows behind `AudioIODeviceType`, and its audio device callback is the audio thread the engine is written for. The UI is drawn by JUCE, so `DESIGN.md` tokens map one to one onto paint calls with no styling layer in between. The GridTransitionRack is JUCE code, so it links in unmodified.

Cost: UI work is slower than HTML and CSS, and the app cannot reuse web components or a designer's browser tooling. Build is CMake on both platforms; macOS needs an unsigned dmg and Windows an unsigned installer, exactly as Gate 31 already ships.

### Option B: Tauri v2 shell, Rust backend, native audio engine

A web front end (React or Svelte) in the system WebView, a Rust host process, and an audio engine written in Rust (cpal for device IO, plus DSP) or a C++ engine linked into the Rust host through FFI.

Cost, stated plainly:

- **The audio engine has to be ported or wrapped.** The rack is JUCE C++ DSP (`DJFilter`, `BeatDelay`, `WashReverb`, `TapeStop`, `StereoWidth`, `MacroCurveMapper`). Option B either re-implements that DSP in Rust, which risks changing the sound he already has, or keeps it as C++ behind an FFI boundary, which means two toolchains and two build systems in one product.
- **Two runtimes.** WKWebView on macOS and WebView2 on Windows; the Windows installer either bundles WebView2 or depends on the machine having it.
- **IPC sits between the UI and the audio.** "No UI-driven audio" then has to be enforced across a process boundary rather than a function call, and every control change becomes a message.
- **More build surface:** Node, Rust, Cargo and CMake, on both platforms, in CI.
- **Design tokens become CSS variables**, which is a fair fit for `DESIGN.md`, but the WebView's default controls, scrollbars and focus rings have to be suppressed everywhere, which `AGENTS.md` already forbids.

What Option B buys: much faster UI iteration, the web design skills in `skills/` apply directly, and Tauri's plugin set (file dialogs, single instance, updater) is ready-made.

### What does not change

The audio graph below, the beat clock, the transition state machine, the analysis algorithms, the real-time constraints, `DESIGN.md`, and the vendored rack. Only the shell, the UI layer and the build/CI differ.

## Real-time constraints (binding, either option)

These are constraints, not preferences. They hold in the audio callback whichever shell is chosen.

- **No allocation** in the audio callback. Every buffer, filter and smoother is sized in `prepare`, before the device starts.
- **No locks** in the audio callback. Track handover and control changes use atomics and lock-free ring buffers; a `try`-lock that renders silence is the only permitted exception, and only in the reference implementation, not in a design.
- **No file or network IO** in the audio callback. Decoding, analysis and artwork happen on other threads.
- **No logging** in the audio callback. Telemetry is written into atomics and read by the UI.
- **Lock-free ring buffers and atomics between threads.** Message to audio for parameters, audio to message for meters and playheads.
- **Platform parity behind one abstraction.** CoreAudio on macOS and WASAPI or ASIO on Windows are reached through one device interface, with the same sample formats and buffer rules on both. Nothing in the engine may know which platform it is on.
- **No UI-driven audio.** The audio thread never waits on a frame, a paint, an IPC round trip or a promise. If the UI stalls, audio keeps running; if the audio device fails, the UI reports it.

## Audio graph

```
Deck A  buffer -> EQ (low shelf, mid peak, high shelf) -> channel gain -> crossfade gain
                                                                  |
                                                        TransitionRack (only while A is the outgoing deck)
                                                                  |
                                                                  +--> master sum
Deck B  buffer -> EQ -> channel gain -> crossfade gain ------------------> master sum

master sum -> soft ceiling (tanh) -> audio device output
```

- **Deck.** Holds a decoded buffer for the whole track, a fractional read position, a playback rate, a gain and three EQ filters. Reading is linear-interpolated at a fractional position so the rate can be anything between 0.5 and 2.0 without a separate resampler stage.
- **Crossfade gain.** Equal power: `gainA = cos(x * pi/2)`, `gainB = sin(x * pi/2)`, `x` = crossfader position. The crossfader is a value, not a UI state, so the automated transition drives the same value the user drags.
- **TransitionRack.** Sits after the outgoing deck's gains, so the FX hear the track exactly as the mixer is taking it out, and so delay and reverb tails keep ringing after the fader has closed. It is the vendored GridTransitionRack DSP, driven by `MacroCurveMapper::evaluate` in the same order the rack's own processor uses. Blendy adds nothing to the chain except the `tanh` ceiling the rack also applies.

## Beat clock and the transition state machine

The master deck is the loudest playing deck (crossfade gain above 0.5, otherwise deck A). Its musical position in beats is

```
beat = (positionSeconds - firstBeatSeconds) * bpm / 60
```

One small state machine runs inside the audio callback:

```
Idle --(TRANSITION pressed)--> Armed --(next whole beat)--> Running --(progress 1.0)--> Tailing --(1.6 s)--> Idle
```

- **Armed** computes the sample count to the next beat boundary; the render call splits its block there, so the start is sample-accurate rather than block-accurate.
- **Running** advances `progress = elapsed / (beats * 60 / bpm * sampleRate)`, sets the rack macro to `progress`, and moves the crossfader from its position at start to the incoming deck's side with a smoothstep.
- **Tailing** holds the rack at macro 1.0 for 0.3 s, ramps to 0 over 1.3 s, then resets it. The outgoing deck is stopped. This is what lets the echo and reverb ring out instead of stopping dead.

## Threads

| Thread | Owns | Never does |
| --- | --- | --- |
| UI thread | Window, controls, file chooser, timers, publishing loaded tracks | Audio rendering |
| Load thread (one per deck) | Decode, analysis, waveform peaks | Touching the audio thread's buffers |
| Audio thread | Mixing, read positions, filters, rack | Allocating, locking, IO, logging |

Handover from the load thread to the audio thread is a pointer swap under a lock the audio thread only tries; if the lock is held, that deck renders silence for one block (once per load). Controls cross the other way as atomics.

## Analysis

Both analyses share one FFT pass: 1024-point Hann windows, 256-sample hop, about 172 frames per second at 44.1 kHz.

- **Tempo.** Spectral-flux onset envelope, slow-trend removal, autocorrelation over the 60-200 BPM lag range weighted by a log-tempo prior centred at 122 BPM, then a comb refinement over +/-2 BPM in 0.02 BPM steps and a beat-phase search on the final period.
- **Key.** Chromagram with a mild frequency tilt, square-root compression, then Pearson correlation against the Krumhansl-Kessler major and minor profiles over all twelve rotations. The winner becomes a pitch class plus mode; the Camelot code is a lookup.

## Web-stack dependencies he named

These are libraries, not skills, so they are never vendored as markdown. They are recorded here with the version that would be pinned if Blendy had a web layer.

| Package | Version to pin | Needed by a native Blendy | Why not |
| --- | --- | --- | --- |
| Tailwind CSS (`tailwindcss`) | 4.3.5 | No | Option A has no DOM. Under Option B it would style the WebView, and would be the one place a web stack enters the product. |
| shadcn/ui (`shadcn`) | 4.24.1 | No | React component registry. Option A draws its own controls from `DESIGN.md` section 6. |
| Radix UI (`@radix-ui/react-primitive`) | 2.2.3 | No | React primitives for web accessibility; both options need their own focus and keyboard model. |
| TanStack Table (`@tanstack/react-table`) | 9.3.1 | No | No table in milestone one; the library is a milestone-two feature. |
| React Hook Form (`react-hook-form`) | 7.93.0 | No | No forms in the product. |
| Vaul (`vaul`) | 1.1.2 | No | Web drawer; the app has no drawers. |
| Motion (`motion`) | 15.0.2 | No | Motion in Blendy is `motion.*` tokens driving the shell's own animation, not a web animation library. |

Pinned versions were read from the npm registry on 13 December 2026 and answer "what would we pin", not "what is installed". Nothing in this table is a dependency of the repository today.

## Files (Option A layout; Option B replaces the UI and build layers only)

```
Source/
  Analysis/TrackAnalyzer.*    tempo, beat phase, key
  Audio/Deck.*                one deck: buffer, rate, EQ, gain, render
  Audio/TransitionRack.*      adapter around the vendored rack DSP
  Audio/MixEngine.*           two decks, crossfader, beat clock, transition machine
  Model/TrackInfo.h           track and key metadata
  UI/Tokens.h                 DESIGN.md tokens as code constants
  UI/                         look and feel, waveform, deck view
  MainComponent.*             layout and wiring
  Main.cpp                    application entry, file arguments
Tests/SelfTest.cpp            offline render and measurement harness
third_party/GridTransitionRack/  vendored, unmodified
```

## What milestone one does not have

Key lock, loops, cues, library, MIDI, recording, Studio, phrase quantization, zoom, light theme. See `PLAN.md`.
