# ARCHITECTURE.md

Blendy is one native process: a JUCE 8 application with a single audio engine. There is no web layer, no server and no runtime model.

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

- **Deck.** Holds a decoded `juce::AudioBuffer` for the whole track, a fractional read position, a playback rate, a gain and three EQ filters. Reading is linear-interpolated at a fractional position so the rate can be anything between 0.5 and 2.0 without a separate resampler stage.
- **Crossfade gain.** Equal power: `gainA = cos(x * pi/2)`, `gainB = sin(x * pi/2)`, `x` = crossfader position. The crossfader is a value, not a UI state, so the automated transition drives the same value the user drags.
- **TransitionRack.** Sits after the outgoing deck's gains, so the FX hear the track exactly as the mixer is taking it out, and so delay and reverb tails keep ringing after the fader has closed. It is the vendored GridTransitionRack DSP: `DJFilter`, `StereoWidth`, `BeatDelay`, `WashReverb`, `TapeStop`, driven by `MacroCurveMapper::evaluate`, in the same order the rack's own `processBlock` uses. Blendy adds nothing to the chain except the `tanh` ceiling the rack also applies.

## Beat clock and the transition state machine

The master deck is the loudest playing deck (crossfade gain above 0.5, otherwise deck A). Its musical position in beats is

```
beat = (positionSeconds - firstBeatSeconds) * bpm / 60
```

One small state machine runs inside `MixEngine::render`:

```
Idle --(TRANSITION pressed)--> Armed --(next whole beat)--> Running --(progress 1.0)--> Tailing --(1.6 s)--> Idle
```

- **Armed** computes the sample count to the next beat boundary; the render call splits its block there, so the start is sample-accurate rather than block-accurate.
- **Running** advances `progress = elapsed / (beats * 60 / bpm * sampleRate)`, sets the rack macro to `progress`, and moves the crossfader from its position at start to the incoming deck's side with a smoothstep.
- **Tailing** holds the rack at macro 1.0 for 0.3 s, ramps to 0 over 1.3 s, then resets it. The outgoing deck is stopped. This is what lets the echo and reverb ring out instead of stopping dead.

## Threads

| Thread | Owns | Never does |
| --- | --- | --- |
| Message thread | Window, components, file chooser, timers, publishing loaded tracks | Audio rendering |
| Load thread (one per deck, `juce::Thread`) | Decode, analysis, waveform peaks | Touching the audio thread's buffers |
| Audio thread | `MixEngine::render`, read positions, filters, rack | Allocating, locking for long, file I/O |

Handover from load thread to audio thread is a `shared_ptr` swap under a `SpinLock` the audio thread only `tryEnter`s; if the lock is held, that deck renders silence for that block (once per load). Controls cross the other way as `std::atomic` values.

## Analysis

Both analyses share one FFT pass: 1024-point Hann windows, 256-sample hop, about 172 frames per second at 44.1 kHz.

- **Tempo.** Spectral-flux onset envelope, slow-trend removal, autocorrelation over the 60-200 BPM lag range weighted by a log-tempo prior centred at 122 BPM, then a comb refinement over +/-2 BPM in 0.02 BPM steps and a beat-phase search on the final period.
- **Key.** Chromagram with a mild frequency tilt, square-root compression, then Pearson correlation against the Krumhansl-Kessler major and minor profiles over all twelve rotations. The winner becomes a pitch class plus mode; the Camelot code is a lookup.

## Web-stack dependencies he named

These are libraries, not skills, so they are never vendored as markdown. They are recorded here with the version that would be pinned if Blendy had a web layer. Blendy does not have one, and none of them is used or installed.

| Package | Version to pin | Needed by Blendy | Why not |
| --- | --- | --- | --- |
| Tailwind CSS (`tailwindcss`) | 4.3.5 | No | Blendy has no DOM. Every control is drawn by JUCE with tokens from `DESIGN.md`. |
| shadcn/ui (`shadcn`) | 4.24.1 | No | Component registry for React. The equivalent here is `Source/UI/` and `DESIGN.md` section 6. |
| Radix UI (`@radix-ui/react-primitive`) | 2.2.3 | No | React primitives for web accessibility; JUCE has its own focus and keyboard model. |
| TanStack Table (`@tanstack/react-table`) | 9.3.1 | No | There is no table in milestone one; the track library is a milestone-two feature and would be a JUCE list. |
| React Hook Form (`react-hook-form`) | 7.93.0 | No | No forms, no React. |
| Vaul (`vaul`) | 1.1.2 | No | Web drawer; JUCE has no equivalent and the app has no drawers. |
| Motion (`motion`) | 15.0.2 | No | Web animation. Motion in Blendy is `motion.*` tokens driving JUCE animations. |

Pinned versions were read from the npm registry on 13 December 2026 and are recorded only as the answer to "what would we pin". Adding any of them to this repository would be a web stack inside a native app, which `AGENTS.md` forbids.

## Files

```
Source/
  Analysis/TrackAnalyzer.*    tempo, beat phase, key
  Audio/Deck.*                one deck: buffer, rate, EQ, gain, render
  Audio/TransitionRack.*      adapter around the vendored rack DSP
  Audio/MixEngine.*           two decks, crossfader, beat clock, transition machine
  Model/TrackInfo.h           track and key metadata
  UI/Tokens.h                 DESIGN.md tokens as C++ constants
  UI/                         look and feel, waveform, deck view
  MainComponent.*             layout and wiring
  Main.cpp                    application entry, file arguments
Tests/SelfTest.cpp            offline render and measurement harness
third_party/GridTransitionRack/  vendored, unmodified
```

## What milestone one does not have

Key lock, loops, cues, library, MIDI, recording, Studio, phrase quantization, zoom, light theme. See `PLAN.md`.
