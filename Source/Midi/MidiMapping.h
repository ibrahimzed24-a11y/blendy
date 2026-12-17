#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <vector>

namespace blendy
{

/** Everything on the faceplate that a controller can drive. */
enum class MidiTargetKind
{
    none,
    crossfader,
    fader,
    eqLow,
    eqMid,
    eqHigh,
    playPause,
    cueTrigger,
    loopToggle,
    hotCue,
    pfl,
    trim,
    cueMix,
    phonesLevel,
    splitOutput,
    filter,
    echoMix,
    echoDivision,
    echoFeedback,
    reverbMix,
    reverbDecay,
    cueFx,
    tempo,          // the pitch fader
    jog,            // the platter turned by hand, relative
    jogTouch,       // a hand resting on the platter
    sync,
    loopIn,
    loopOut,
    loopHalve,
    loopDouble,
    beatLoop,       // index 0-7: one, two, four ... a hundred and twenty-eight beats
    browse,
    loadTrack,
    masterLevel
};

/** One control, identified without any pointer into the UI. */
struct MidiTarget
{
    MidiTargetKind kind = MidiTargetKind::none;
    int deck = -1;      // 0 or 1; -1 for the crossfader
    int index = 0;      // hot cue number, 0-7

    bool isValid() const noexcept { return kind != MidiTargetKind::none; }

    bool isContinuous() const noexcept
    {
        return kind == MidiTargetKind::crossfader || kind == MidiTargetKind::fader
               || kind == MidiTargetKind::eqLow || kind == MidiTargetKind::eqMid
               || kind == MidiTargetKind::eqHigh || kind == MidiTargetKind::trim
               || kind == MidiTargetKind::cueMix || kind == MidiTargetKind::phonesLevel
               || kind == MidiTargetKind::filter || kind == MidiTargetKind::echoMix
               || kind == MidiTargetKind::echoDivision || kind == MidiTargetKind::echoFeedback
               || kind == MidiTargetKind::reverbMix || kind == MidiTargetKind::reverbDecay
               || kind == MidiTargetKind::tempo || kind == MidiTargetKind::masterLevel;
    }

    /** "CROSSFADER", "DECK A EQ LOW", "DECK A HOT CUE 3". */
    juce::String name() const;

    /** A stable id for the mapping file. */
    juce::String id() const;
    static MidiTarget fromId (const juce::String& id);

    bool operator== (const MidiTarget& other) const noexcept
    {
        return kind == other.kind && deck == other.deck && index == other.index;
    }
};

/** One control message bound to one target. */
struct MidiBinding
{
    bool isNote = false;    // otherwise a control change
    int channel = 1;        // 1-16
    int number = 0;         // note or controller number
    MidiTarget target;
    bool invert = false;    // for continuous controls wired backwards

    juce::String messageText() const;
};

/**
    The controller map: which knob or button on which channel drives which
    control, saved as JSON so it survives a restart.

    No JUCE GUI, no device: a message goes in, a target comes out, which is what
    lets the harness test it without hardware.
*/
class MidiMapping
{
public:
    MidiMapping() = default;

    void clear();

    int getNumBindings() const noexcept { return static_cast<int> (bindings.size()); }
    MidiBinding getBinding (int index) const;
    bool isEmpty() const noexcept { return bindings.empty(); }

    /** Binds a message to a target. Any earlier binding for that target, or for
        that same message, is replaced, so one knob never drives two controls and
        one control never listens to two knobs. */
    void bind (const MidiBinding& binding);

    void removeTarget (const MidiTarget& target);
    bool hasTarget (const MidiTarget& target) const;

    /** The target for a message, or an invalid target when nothing matches. */
    MidiTarget targetFor (const juce::MidiMessage& message) const;

    /** The binding for a message, for its per-binding flags. */
    MidiBinding bindingFor (const juce::MidiMessage& message) const;

    /** "12 BINDINGS: CROSSFADER CC1 CH1, ..." for the status line and the log. */
    juce::String describe() const;

    juce::var toVar() const;
    void fromVar (const juce::var& value);

    bool load (const juce::File& file);
    bool save (const juce::File& file) const;

    static juce::String defaultPath();

private:
    std::vector<MidiBinding> bindings;
};

/**
    The learn list: every control a controller can drive, in the order a performer
    reaches for them.

    The order is the list's index, and it is stable: new targets are appended, so a
    target's number never changes meaning. The saved map does not depend on it at
    all, because each binding stores the target's id.
*/
const std::vector<MidiTarget>& midiLearnTargets();

/**
    The map Pioneer's DDJ-REV1 sends, taken from the community Mixxx mapping for
    that controller (the numbers are the controller's own, not a guess).

    Nothing here is a claim that the hardware has been tested: it is a profile
    that is ready the moment the controller is plugged in, and the MIDI panel
    shows what actually arrives.
*/
std::vector<MidiBinding> rev1Profile();

/** The target at a learn-list index, or an invalid target when there is none. */
MidiTarget midiTargetAt (int index);

/** Maps a controller value to a control's range. */
double midiValueToRange (int rawValue, double minimum, double maximum, bool invert);

} // namespace blendy
