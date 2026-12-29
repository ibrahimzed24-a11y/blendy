# Faults he reported, and where each one stands

His first real session on the controller, 29 December. One line per fault, in the order he
reported it, with the state of the fix and the measurement that holds it. Nothing is called
fixed because it compiles.

| # | What he said | What it was | State |
| --- | --- | --- | --- |
| 1 | no sound, then "the headphones get nothing" | the app was on MacBook Pro Speakers and had never opened the controller's own interface, which is the only thing that can feed its headphone socket | fixed: the app follows the controller's own output and says so. `--devicematch` holds the name matching. Needs his confirmation on the hardware. |
| 2 | master from the laptop speakers and cue in the controller headphones, at the same time | two devices at once, which the engine could not do: one device clocks it | built: a second device in its own selector, the cue mix crossing to it through a ring buffer that steers its own read rate. Measured: 1.2 ms of drift over a minute at a clock difference seven times what real hardware shows, 0 underruns. Not yet driven by two real clocks: needs his machine. |
| 3 | a 123 BPM track feels like 140 to 160, sync is not right | the deck held that track at 82 BPM while the library row said 123, so sync asked for +51.2%; the library cache never checked its own version | fixed: the cache is versioned and read, sync refuses a rate outside a fifth either way and says why. Open: which of the two tempos is right for that file. |
| 4 | the music sounds bad, not hi-fi | split was on for every two-channel device, so the master was a mono fold in the left channel; and every sample of a 44.1 kHz file was interpolated with a straight line | fixed: split is off unless he asks, and the read path is a sixteen-tap windowed sinc. Measured: 114.2 dB at 1 kHz, 118.3 at 5 kHz, 104.9 at 10 kHz (was 26.4 at 10 kHz with the cubic), and the null test at unity is exact: 575,488 samples, difference 0.0. |
| 5 | the SYNC button on the controller does nothing | the binding is right (note 0x58, Pioneer's own message list) but the app never sent the button's light, so it went dark whatever the app did | fixed: the sync light is sent and the controller proof holds it to the app's own sync state. |
| 6 | CH 1 CC 33 65, unmapped, on the status line | not identified yet; Pioneer's list gives the channel fader as CC 19 with LSB CC 51, so 33 is something else | open. Needs one press of the control with the status line watched, or a learn. |
| 7 | the two lanes need one time axis and the tracks exactly opposite each other | the lanes are stacked but each has its own grid; there is no shared vertical grid | not built. This is now stage one of the interface work. |
