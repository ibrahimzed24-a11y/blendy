#pragma once

#include <juce_core/juce_core.h>

#include <vector>

#include "Model/TrackInfo.h"

namespace blendy
{

/** One track in the auto-mix queue, with what the queue needs to plan it. */
struct QueueTrack
{
    juce::String path;
    juce::String title;
    double bpm = 0.0;
    double firstBeatSeconds = 0.0;
    double durationSeconds = 0.0;
    KeySignature key;

    /** v2 override: a marker that replaces the bar count when it is set. */
    bool cueMarkerSet = false;
    double cueMarkerSeconds = 0.0;
};

enum class TempoVerdict
{
    matched,        // the stretcher can bring the incoming track to the outgoing tempo
    outsideWindow   // it cannot, and the queue will not pretend
};

enum class KeyVerdict
{
    same,           // the same Camelot code
    neighbour,      // one step on the wheel, same letter
    relative,       // same number, other letter
    clash           // everything else
};

/** How one transition will run, decided before anything plays. */
struct MixPlan
{
    double startSeconds = 0.0;     // where the transition begins in the outgoing track
    double lengthSeconds = 0.0;    // how long it runs, in seconds
    double rateRatio = 1.0;        // the incoming deck's playback ratio
    TempoVerdict tempo = TempoVerdict::matched;
    KeyVerdict key = KeyVerdict::same;
    bool canAutoMix = true;        // false when the tempo is outside the window
    bool usesCueMarker = false;
    juce::String reason;           // why it cannot, or what it will do

    juce::String describe() const;
};

/**
    The auto-mix queue: an ordered run of tracks that plays itself, firing the
    transition rack at a point in each track.

    The rules are in PLAN.md, section M2.0, and they live here so the harness can
    test them without a GUI, a device or an audio callback:

    - the transition starts a fixed bar count before the end of the outgoing
      track, snapped to that track's beat grid, and runs until the track ends;
    - tempos are matched by the stretcher inside its 0.75-1.5 window, and a pair
      outside it is refused rather than played at the limit;
    - keys are compared on the Camelot wheel: same, neighbour or relative is fine,
      anything else is a clash that is marked but still plays;
    - the queue stops after the last track.
*/
class AutoMixQueue
{
public:
    static constexpr double minRate = 0.75;
    static constexpr double maxRate = 1.5;

    AutoMixQueue() = default;

    void clear();

    int getNumTracks() const noexcept { return static_cast<int> (tracks.size()); }
    QueueTrack getTrack (int index) const;
    bool isEmpty() const noexcept { return tracks.empty(); }

    void addTrack (const QueueTrack& track);
    void removeTrack (int index);
    void moveTrack (int fromIndex, int toIndex);

    /** Transition length in beats, which is the LENGTH control on the rack: 4, 8
        or 16. It used to be counted in bars, so the queue's 8 meant thirty-two
        beats while the control's 8 meant eight, and a queued mix ran four times
        longer than the knob said. */
    void setTransitionBeats (int beats);
    int getBars() const noexcept { return transitionBeats / 4; }
    double getTransitionBeats() const noexcept { return static_cast<double> (transitionBeats); }

    int getCurrentIndex() const noexcept { return currentIndex; }
    void setCurrentIndex (int index);

    /** Sets or clears the manual mix-out marker on every queued track with this
        path, which is how a deck tells the queue where the handover is. Returns
        true when a track changed. */
    bool setCueMarker (const juce::String& path, bool isSet, double seconds);

    /** Moves the beat grid of every queued track with this path. The plan is computed
        from the track when it is asked for, so the next plan uses the new grid. */
    bool setFirstBeatSeconds (const juce::String& path, double seconds);

    /** The plan for the transition from index to index + 1. */
    MixPlan planFor (int index, bool wrap = false) const;
    int nextIndex (int index, bool wrap) const noexcept;

    /** Moves to the next track. Returns false when the queue is finished. */
    bool advance();
    bool isFinished() const noexcept;

    static TempoVerdict tempoVerdict (double outgoingBpm, double incomingBpm);
    static KeyVerdict keyVerdict (const KeySignature& outgoing, const KeySignature& incoming);
    static juce::String keyVerdictName (KeyVerdict verdict);
    static juce::String tempoVerdictName (TempoVerdict verdict);

private:
    std::vector<QueueTrack> tracks;
    int transitionBeats = 8;
    int currentIndex = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoMixQueue)
};

} // namespace blendy
