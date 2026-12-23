# Output routing: master to one pair, cue to another

The audit's first item, and the first thing a DJ does with the app. This file is the plan
of record for the work, written down so the next session starts from the code sites rather
than from memory.

## What is wrong

`MainComponent::openAudioDevice` (Source/MainComponent.cpp:4339) asks the device manager for
two output channels:

```cpp
const auto error = deviceManager.initialise (0, 2, nullptr, true, preferredName);
```

The callback already routes properly for four or more outputs (Source/MainComponent.cpp:520):
with `deviceChannels >= 4` the master keeps 1/2 and the phones bus takes 3/4. That branch
cannot run, because the device was opened with two channels and never has four. So a DJ with
a four-output interface gets one stereo pair out of it, and the cue mix has nowhere to go
except the split trick below.

Split mode (master on the left channel, cue on the right) is the two-channel fallback and is
on at launch: `std::atomic<bool> splitAtomic { true }` (Source/Audio/MixEngine.h:199). It is
not persisted, and nothing on screen says which mode the output is in.

## What the change is

1. **Open every output the device has.** After the two-channel open succeeds, take the
   current device's `getOutputChannelNames().size()`, and if it is more than two, ask for all
   of them with `setAudioDeviceSetup` (`useDefaultOutputChannels = false`,
   `outputChannels` set over the full range, sample rate unchanged). If that fails, put the
   two-channel setup back and say so in the trail and the status line. A device that cannot
   be opened at all must still leave the app running and say why, as it does today.
2. **Route master and cue to chosen pairs, not to fixed channels.** Replace the hardcoded
   `ch < 2 ? master : phones` with a master pair index and a cue pair index in the engine,
   clamped to the channels the device actually has. Four or more outputs: master on the
   chosen pair, cue on the other. Two outputs: the master goes out, and split (when on)
   shares the pair.
3. **A selector that names pairs.** In Settings, one control listing what the device has,
   by name: "Output 1+2 → Master, 3+4 → Cue", "Output 1+2 → Master, 3+4 → Cue (swapped)",
   and for a two-output device "Output 1+2 → Master, split for cue". The control reflects
   the device's real channel count; a two-output device does not offer a cue pair it cannot
   drive.
4. **Split defaults off**, and the choice (pair routing and split) is persisted.
5. **Persistence.** There is no properties file in the app at all today: settings die with
   the process. Add `juce::PropertiesFile` (application name, user settings directory),
   read at start before the device is opened, written when the selector changes. Device name,
   master pair, cue pair, split.

## The consequence to state plainly

On a two-output device, split off means the cue mix has no separate output: the master goes
out of 1/2 and the headphones hear the master. That is the truth of the hardware, and the
selector says so. Split stays available as the fallback that shares the pair. His own Mac
reports a two-channel virtual device, so this is the path he will see first.

## How it is proved

* **Routing, in the harness.** `blendy_selftest` gains a case that fills the master and cue
  buses with distinct signals, calls the same routing function the callback calls with a
  four-channel buffer, and checks channels 1/2 carry the master and 3/4 carry the cue, then
  with a two-channel buffer and split on, that the pair carries master left and cue right.
  This measures the routing arithmetic; it is not evidence about a real device.
* **The device open, in the app.** The trail line `DEVICE opened <name> <rate> Hz <frames>
  frames <N> outputs` already prints N. The Mac gate reads it: N must be the device's full
  output count, and the status line must name the pair routing in words.
* **Not provable on the runner:** a real four-output interface. The Mac runner's device is
  two-channel, so the four-channel path is measured in the harness and marked not-applicable
  on the runner, with that reading written into docs/proofs.md rather than left silent.

## Order of work

1. Harness routing case (no behaviour change, proves the arithmetic).
2. Device open with full output count and fallback.
3. Pair routing through the engine and the callback.
4. Selector and persistence, split default off.
5. Mac gate green on one SHA, then the next item in the audit list.

## The selector and the memory: how it is built

Where the control goes. The device box lives in the status bar
(`MainComponent.cpp:5573`, 240 px wide, 20 px tall, taken from the right). The pair
selector goes immediately to its left, 210 px, same height, so the two read as one
"where does the sound go" cluster:

* four or more outputs: `CUE ON 3+4` (and `CUE ON 1+2` when the pairs are swapped)
* two outputs: `CUE SHARED ON 1+2`

and its popup carries the sentence in words, because a DJ reads a sentence and not a
settings vocabulary:

* "Master on 1+2, cue on 3+4"
* "Master on 3+4, cue on 1+2"
* two outputs only: "Master and cue share one output. Plug in an interface with four
  outputs for a separate stereo cue."

The items are rebuilt in `refreshAudioDevices()` from the device's real output count, so a
two-output device is never offered a pair it cannot drive.

Remembering it. `juce::PropertiesFile` with `applicationName = "Blendy"`,
`filenameSuffix = "settings"`, `folderName = "Blendy"`, `osxLibrarySubFolder =
"Application Support"`. Keys per device, so plugging in an interface does not overwrite
what the laptop was set to:

* `output.masterPair.<device name>`
* `output.cuePair.<device name>`
* `output.split.<device name>`

`openAudioDevice` reads them after the device is open and before the engine starts; the
selector writes them on change and flushes. With nothing stored, the default is the rule
already in the code: split on for exactly two outputs, off for four or more.

Proving it. The existing "Output device selector, through the control" step already drives
the device box; the pair box is driven the same way, and the deviceChange proof line grows
the stored values it read, so the gate says what the app remembered rather than what the
file holds. A capture at 1440 and at 1180 has to show the control without clipping the
status bar, which is the part that has to be looked at rather than measured.
