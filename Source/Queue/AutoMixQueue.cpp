#include "Queue/AutoMixQueue.h"

#include <cmath>

namespace blendy
{

namespace
{
/** Camelot number of a key, 1-12, or -1 when there is no key. */
int camelotNumber (const KeySignature& key)
{
    if (! key.isValid())
        return -1;

    return key.camelot().dropLastCharacters (1).getIntValue();
}

char camelotLetter (const KeySignature& key)
{
    return key.isValid() ? key.camelot().getLastCharacter() : '-';
}

int wrapNumber (int number)
{
    if (number < 1)
        return 12;

    if (number > 12)
        return 1;

    return number;
}
} // namespace

juce::String MixPlan::describe() const
{
    juce::String text;

    text << juce::String (lengthSeconds, 1) << " S FROM " << juce::String (startSeconds, 1)
         << " S  " << juce::String (rateRatio, 3) << "x  " << AutoMixQueue::tempoVerdictName (tempo)
         << "  " << AutoMixQueue::keyVerdictName (key);

    if (reason.isNotEmpty())
        text << "  (" << reason << ")";

    return text;
}

// ---------------------------------------------------------------------------
// Queue contents
// ---------------------------------------------------------------------------
void AutoMixQueue::clear()
{
    tracks.clear();
    currentIndex = -1;
}

QueueTrack AutoMixQueue::getTrack (int index) const
{
    if (index < 0 || index >= static_cast<int> (tracks.size()))
        return {};

    return tracks[static_cast<size_t> (index)];
}

void AutoMixQueue::addTrack (const QueueTrack& track)
{
    tracks.push_back (track);
}

void AutoMixQueue::removeTrack (int index)
{
    if (index < 0 || index >= static_cast<int> (tracks.size()))
        return;

    tracks.erase (tracks.begin() + index);

    if (currentIndex >= static_cast<int> (tracks.size()))
        currentIndex = static_cast<int> (tracks.size()) - 1;
}

void AutoMixQueue::moveTrack (int fromIndex, int toIndex)
{
    const int count = static_cast<int> (tracks.size());

    if (fromIndex < 0 || fromIndex >= count || toIndex < 0 || toIndex >= count || fromIndex == toIndex)
        return;

    const auto track = tracks[static_cast<size_t> (fromIndex)];
    tracks.erase (tracks.begin() + fromIndex);
    tracks.insert (tracks.begin() + toIndex, track);
}

void AutoMixQueue::setTransitionBeats (int newBeats)
{
    // Four, eight or sixteen beats: the three choices on the LENGTH control, and
    // nothing else, so the queue can never disagree with the knob.
    transitionBeats = (newBeats == 4 || newBeats == 16) ? newBeats : 8;
}

void AutoMixQueue::setCurrentIndex (int index)
{
    currentIndex = juce::jlimit (-1, static_cast<int> (tracks.size()) - 1, index);
}

bool AutoMixQueue::advance()
{
    if (tracks.empty())
        return false;

    if (currentIndex < 0)
    {
        currentIndex = 0;
        return true;
    }

    if (currentIndex + 1 >= static_cast<int> (tracks.size()))
    {
        currentIndex = static_cast<int> (tracks.size()) - 1;
        return false;
    }

    ++currentIndex;
    return true;
}

bool AutoMixQueue::isFinished() const noexcept
{
    return ! tracks.empty() && currentIndex >= static_cast<int> (tracks.size()) - 1;
}

// ---------------------------------------------------------------------------
// Planning
// ---------------------------------------------------------------------------
TempoVerdict AutoMixQueue::tempoVerdict (double outgoingBpm, double incomingBpm)
{
    if (outgoingBpm <= 0.0 || incomingBpm <= 0.0)
        return TempoVerdict::outsideWindow;

    const double ratio = outgoingBpm / incomingBpm;

    return (ratio >= minRate && ratio <= maxRate) ? TempoVerdict::matched : TempoVerdict::outsideWindow;
}

KeyVerdict AutoMixQueue::keyVerdict (const KeySignature& outgoing, const KeySignature& incoming)
{
    if (! outgoing.isValid() || ! incoming.isValid())
        return KeyVerdict::clash;

    const int outgoingNumber = camelotNumber (outgoing);
    const int incomingNumber = camelotNumber (incoming);
    const char outgoingLetter = camelotLetter (outgoing);
    const char incomingLetter = camelotLetter (incoming);

    if (outgoingNumber == incomingNumber && outgoingLetter == incomingLetter)
        return KeyVerdict::same;

    if (outgoingNumber == incomingNumber)
        return KeyVerdict::relative;

    if (outgoingLetter == incomingLetter
        && (incomingNumber == wrapNumber (outgoingNumber + 1) || incomingNumber == wrapNumber (outgoingNumber - 1)))
        return KeyVerdict::neighbour;

    return KeyVerdict::clash;
}

juce::String AutoMixQueue::keyVerdictName (KeyVerdict verdict)
{
    switch (verdict)
    {
        case KeyVerdict::same:      return "SAME KEY";
        case KeyVerdict::neighbour: return "NEIGHBOUR KEY";
        case KeyVerdict::relative:  return "RELATIVE KEY";
        case KeyVerdict::clash:     return "KEY CLASH";
    }

    return "KEY";
}

juce::String AutoMixQueue::tempoVerdictName (TempoVerdict verdict)
{
    return verdict == TempoVerdict::matched ? "TEMPO OK" : "TEMPO CLASH";
}

bool AutoMixQueue::setFirstBeatSeconds (const juce::String& path, double seconds)
{
    bool changed = false;

    for (auto& track : tracks)
    {
        if (track.path != path)
            continue;

        if (std::abs (track.firstBeatSeconds - seconds) > 1.0e-9)
        {
            track.firstBeatSeconds = seconds;
            changed = true;
        }
    }

    return changed;
}

bool AutoMixQueue::setCueMarker (const juce::String& path, bool isSet, double seconds)
{
    bool changed = false;

    for (auto& track : tracks)
    {
        if (track.path != path)
            continue;

        const bool newSet = isSet && seconds > 0.0;
        const double newSeconds = newSet ? seconds : 0.0;

        if (track.cueMarkerSet != newSet || track.cueMarkerSeconds != newSeconds)
        {
            track.cueMarkerSet = newSet;
            track.cueMarkerSeconds = newSeconds;
            changed = true;
        }
    }

    return changed;
}

int AutoMixQueue::nextIndex (int index, bool wrap) const noexcept
{
    const int count = getNumTracks();
    if (index < 0 || index >= count || count < 2)
        return -1;
    return index + 1 < count ? index + 1 : (wrap ? 0 : -1);
}

MixPlan AutoMixQueue::planFor (int index, bool wrap) const
{
    MixPlan plan;

    const auto outgoing = getTrack (index);
    const auto incoming = getTrack (nextIndex (index, wrap));

    if (outgoing.durationSeconds <= 0.0 || outgoing.bpm <= 0.0)
    {
        plan.canAutoMix = false;
        plan.reason = "OUTGOING TRACK HAS NO TEMPO";
        return plan;
    }

    const double beatSeconds = 60.0 / outgoing.bpm;

    // The transition is the outro: it starts a bar count before the end and runs
    // until the track ends, so nothing is cut short.
    double length = getTransitionBeats() * beatSeconds;

    // The LENGTH control governs the transition. A mix-out marker is information,
    // not a second length control: a knob he sets is obeyed, and a marker that
    // stretched the rack to sixteen seconds while LENGTH said eight was the knob
    // being overruled by something he did not set.
    if (outgoing.cueMarkerSet && outgoing.cueMarkerSeconds > 0.0)
        plan.usesCueMarker = true;

    double start = outgoing.durationSeconds - length;

    // Snap the start to the outgoing track's beat grid, so the transition lands on
    // a beat rather than wherever the arithmetic fell.
    const double beatsFromFirst = (start - outgoing.firstBeatSeconds) / beatSeconds;
    const double snappedBeats = std::floor (beatsFromFirst + 0.5);
    start = outgoing.firstBeatSeconds + snappedBeats * beatSeconds;

    if (start < 0.0)
        start = 0.0;

    plan.startSeconds = start;
    plan.lengthSeconds = juce::jmin (length, outgoing.durationSeconds);
    plan.tempo = tempoVerdict (outgoing.bpm, incoming.bpm);
    plan.key = keyVerdict (outgoing.key, incoming.key);
    plan.rateRatio = incoming.bpm > 0.0 ? outgoing.bpm / incoming.bpm : 1.0;

    if (plan.tempo == TempoVerdict::outsideWindow)
    {
        plan.canAutoMix = false;
        plan.reason = juce::String (incoming.bpm, 1) + " BPM INTO " + juce::String (outgoing.bpm, 1)
                      + " BPM IS " + juce::String (plan.rateRatio, 2) + "x, OUTSIDE "
                      + juce::String (minRate, 2) + "-" + juce::String (maxRate, 2) + "x";
        return plan;
    }

    if (plan.key == KeyVerdict::clash)
        plan.reason = "KEY CLASH: PLAYS ANYWAY";

    return plan;
}

} // namespace blendy
