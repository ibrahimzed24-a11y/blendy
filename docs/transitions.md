# Transitions: his rule, and what has to change

The audit's item 4. His written rule, which the app does not follow:

* a transition is 64 bars, phrase aligned at both ends, not 4, 8 or 16 beats;
* elements come out in stages rather than one macro moving everything at once;
* the outgoing kick and bass keep going for 16 bars after the handover;
* the preset names on the rack are colour, not the thing that decides.

## What is there now

* `MixEngine::setTransitionBeats` clamps to 4..32 beats (`MixEngine.cpp:181`).
* The faceplate offers three buttons, 4, 8 and 16 beats (`MainComponent.cpp:632`), read at
  a glance rather than in a menu.
* The rack mode is one macro applied over the transition: `setRackMode` goes through the
  command ring and the engine applies it whole.

## What it becomes

1. **Length in bars.** The engine's unit becomes bars, clamped 4..64, and the length is
   converted to seconds from the outgoing track's tempo and the bar the transition starts
   on. The command ring keeps its shape; the number it carries changes meaning.
2. **Phrase alignment at both ends.** The start snaps to the outgoing track's next phrase
   boundary (a multiple of 16 bars from its first downbeat) and the end lands on the
   incoming track's phrase boundary, so the handover happens on a phrase of both tracks.
   When the two grids cannot agree, the transition shortens by one phrase and says so in
   the status line rather than landing off the phrase.
3. **Staged removal.** A lane of stages across the length, each with its own start and its
   own curve: kick out, bass out, mids scoop, highs out, then the incoming deck's elements
   in, in the reverse order. The rack mode tints the lane; it does not decide the shape.
4. **The 16 bar tail.** The outgoing deck's low band keeps playing for 16 bars after the
   handover, at the level the lane gives it, which is what makes the mix sound like one
   track rather than a cut.
5. **The faceplate.** Three buttons become a length readout with a bar count, and the
   phrase the transition will start on, so a DJ sees "64 BARS, STARTS ON BAR 65" instead of
   guessing.

## How it is proved

* `blendy_selftest` gains a case that runs one transition at each of 4, 16, 32 and 64 bars
  and measures, from the rendered audio: the length in seconds against the tempo, that the
  low band of the outgoing deck is still present 15 bars after the handover and gone by 17,
  and that the crossfade's midpoint is where the lane says it is.
* The existing transition-mode measurements stay, so the modes are still measured per mode.
* The Mac gate runs both, and the numbers go in docs/proofs.md as a case.

## Order

1. Bars and the 4..64 clamp, with the conversion and the readout, nothing else moved.
2. Phrase alignment at both ends, with the fallback when the grids disagree.
3. The staged lane, kick and bass first, because that is the part a DJ hears.
4. The 16 bar tail on the low band.
5. The faceplate readout and the phrase the transition will start on.
