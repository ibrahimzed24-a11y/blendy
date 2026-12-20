#include "Midi/MidiMapping.h"

namespace blendy
{

namespace
{
juce::String kindId (MidiTargetKind kind)
{
    switch (kind)
    {
        case MidiTargetKind::crossfader: return "crossfader";
        case MidiTargetKind::fader:      return "fader";
        case MidiTargetKind::eqLow:      return "eqLow";
        case MidiTargetKind::eqMid:      return "eqMid";
        case MidiTargetKind::eqHigh:     return "eqHigh";
        case MidiTargetKind::playPause:  return "play";
        case MidiTargetKind::cueTrigger: return "cue";
        case MidiTargetKind::loopToggle: return "loop";
        case MidiTargetKind::hotCue:     return "hotCue";
        case MidiTargetKind::pfl:        return "pfl";
        case MidiTargetKind::trim:       return "trim";
        case MidiTargetKind::cueMix:     return "cueMix";
        case MidiTargetKind::phonesLevel: return "phonesLevel";
        case MidiTargetKind::splitOutput: return "split";
        case MidiTargetKind::filter:     return "filter";
        case MidiTargetKind::echoMix:    return "echoMix";
        case MidiTargetKind::echoDivision: return "echoDivision";
        case MidiTargetKind::echoFeedback: return "echoFeedback";
        case MidiTargetKind::reverbMix:  return "reverbMix";
        case MidiTargetKind::reverbDecay: return "reverbDecay";
        case MidiTargetKind::cueFx:      return "cueFx";
        case MidiTargetKind::tempo:      return "tempo";
        case MidiTargetKind::jog:        return "jog";
        case MidiTargetKind::jogTouch:   return "jogTouch";
        case MidiTargetKind::sync:       return "sync";
        case MidiTargetKind::loopIn:     return "loopIn";
        case MidiTargetKind::loopOut:    return "loopOut";
        case MidiTargetKind::loopHalve:  return "loopHalve";
        case MidiTargetKind::loopDouble: return "loopDouble";
        case MidiTargetKind::beatLoop:   return "beatLoop";
        case MidiTargetKind::browse:     return "browse";
        case MidiTargetKind::loadTrack:  return "load";
        case MidiTargetKind::masterLevel: return "master";
        case MidiTargetKind::none:       break;
    }

    return "none";
}

MidiTargetKind kindFromId (const juce::String& id)
{
    if (id == "crossfader") return MidiTargetKind::crossfader;
    if (id == "fader")      return MidiTargetKind::fader;
    if (id == "eqLow")      return MidiTargetKind::eqLow;
    if (id == "eqMid")      return MidiTargetKind::eqMid;
    if (id == "eqHigh")     return MidiTargetKind::eqHigh;
    if (id == "play")       return MidiTargetKind::playPause;
    if (id == "cue")        return MidiTargetKind::cueTrigger;
    if (id == "loop")       return MidiTargetKind::loopToggle;
    if (id == "hotCue")     return MidiTargetKind::hotCue;
    if (id == "pfl")        return MidiTargetKind::pfl;
    if (id == "trim")       return MidiTargetKind::trim;
    if (id == "cueMix")     return MidiTargetKind::cueMix;
    if (id == "phonesLevel") return MidiTargetKind::phonesLevel;
    if (id == "split")      return MidiTargetKind::splitOutput;
    if (id == "filter")     return MidiTargetKind::filter;
    if (id == "echoMix")    return MidiTargetKind::echoMix;
    if (id == "echoDivision") return MidiTargetKind::echoDivision;
    if (id == "echoFeedback") return MidiTargetKind::echoFeedback;
    if (id == "reverbMix")  return MidiTargetKind::reverbMix;
    if (id == "reverbDecay") return MidiTargetKind::reverbDecay;
    if (id == "cueFx")      return MidiTargetKind::cueFx;
    if (id == "tempo")      return MidiTargetKind::tempo;
    if (id == "jog")        return MidiTargetKind::jog;
    if (id == "jogTouch")   return MidiTargetKind::jogTouch;
    if (id == "sync")       return MidiTargetKind::sync;
    if (id == "loopIn")     return MidiTargetKind::loopIn;
    if (id == "loopOut")    return MidiTargetKind::loopOut;
    if (id == "loopHalve")  return MidiTargetKind::loopHalve;
    if (id == "loopDouble") return MidiTargetKind::loopDouble;
    if (id == "beatLoop")   return MidiTargetKind::beatLoop;
    if (id == "browse")     return MidiTargetKind::browse;
    if (id == "load")       return MidiTargetKind::loadTrack;
    if (id == "master")     return MidiTargetKind::masterLevel;
    return MidiTargetKind::none;
}

juce::String beatLoopName (int index)
{
    static const char* names[8] = { "1", "2", "4", "8", "16", "32", "64", "128" };
    return names[juce::jlimit (0, 7, index)];
}

juce::String deckLetter (int deck)
{
    return deck == 0 ? "A" : (deck == 1 ? "B" : "-");
}
} // namespace

// ---------------------------------------------------------------------------
// Targets
// ---------------------------------------------------------------------------
juce::String MidiTarget::name() const
{
    switch (kind)
    {
        case MidiTargetKind::crossfader: return "CROSSFADER";
        case MidiTargetKind::fader:      return "DECK " + deckLetter (deck) + " FADER";
        case MidiTargetKind::eqLow:      return "DECK " + deckLetter (deck) + " EQ LOW";
        case MidiTargetKind::eqMid:      return "DECK " + deckLetter (deck) + " EQ MID";
        case MidiTargetKind::eqHigh:     return "DECK " + deckLetter (deck) + " EQ HIGH";
        case MidiTargetKind::playPause:  return "DECK " + deckLetter (deck) + " PLAY";
        case MidiTargetKind::cueTrigger: return "DECK " + deckLetter (deck) + " CUE";
        case MidiTargetKind::loopToggle: return "DECK " + deckLetter (deck) + " LOOP";
        case MidiTargetKind::hotCue:     return "DECK " + deckLetter (deck) + " HOT CUE " + juce::String (index + 1);
        case MidiTargetKind::pfl:        return "DECK " + deckLetter (deck) + " PFL";
        case MidiTargetKind::trim:       return "DECK " + deckLetter (deck) + " TRIM";
        case MidiTargetKind::cueMix:     return "CUE MIX";
        case MidiTargetKind::phonesLevel: return "PHONES";
        case MidiTargetKind::splitOutput: return "SPLIT";
        case MidiTargetKind::filter:     return "DECK " + deckLetter (deck) + " FILTER";
        case MidiTargetKind::echoMix:    return "ECHO MIX";
        case MidiTargetKind::echoDivision: return "ECHO DIVISION";
        case MidiTargetKind::echoFeedback: return "ECHO FEEDBACK";
        case MidiTargetKind::reverbMix:  return "REVERB MIX";
        case MidiTargetKind::reverbDecay: return "REVERB DECAY";
        case MidiTargetKind::cueFx:      return "CUE FX";
        case MidiTargetKind::tempo:      return "DECK " + deckLetter (deck) + " TEMPO";
        case MidiTargetKind::jog:        return "DECK " + deckLetter (deck) + " JOG";
        case MidiTargetKind::jogTouch:   return "DECK " + deckLetter (deck) + " JOG TOUCH";
        case MidiTargetKind::sync:       return "DECK " + deckLetter (deck) + " SYNC";
        case MidiTargetKind::loopIn:     return "DECK " + deckLetter (deck) + " LOOP IN";
        case MidiTargetKind::loopOut:    return "DECK " + deckLetter (deck) + " LOOP OUT";
        case MidiTargetKind::loopHalve:  return "DECK " + deckLetter (deck) + " LOOP HALVE";
        case MidiTargetKind::loopDouble: return "DECK " + deckLetter (deck) + " LOOP DOUBLE";
        case MidiTargetKind::beatLoop:   return "DECK " + deckLetter (deck) + " LOOP " + beatLoopName (index);
        case MidiTargetKind::browse:     return "BROWSE";
        case MidiTargetKind::loadTrack:  return "LOAD DECK " + deckLetter (deck);
        case MidiTargetKind::masterLevel: return "MASTER LEVEL";
        case MidiTargetKind::none:       break;
    }

    return "UNMAPPED";
}

juce::String MidiTarget::id() const
{
    if (kind == MidiTargetKind::crossfader)
        return "crossfader";

    if (kind == MidiTargetKind::cueMix || kind == MidiTargetKind::phonesLevel
        || kind == MidiTargetKind::splitOutput || kind == MidiTargetKind::echoMix
        || kind == MidiTargetKind::echoDivision || kind == MidiTargetKind::echoFeedback
        || kind == MidiTargetKind::reverbMix || kind == MidiTargetKind::reverbDecay
        || kind == MidiTargetKind::cueFx || kind == MidiTargetKind::browse
        || kind == MidiTargetKind::masterLevel)
        return kindId (kind);

    if (kind == MidiTargetKind::none)
        return "none";

    juce::String text = kindId (kind) + ":" + juce::String (deck);

    if (kind == MidiTargetKind::hotCue || kind == MidiTargetKind::beatLoop)
        text << ":" << juce::String (index);

    return text;
}

MidiTarget MidiTarget::fromId (const juce::String& text)
{
    MidiTarget target;

    if (text == "crossfader")
    {
        target.kind = MidiTargetKind::crossfader;
        return target;
    }

    const auto kindText = text.upToFirstOccurrenceOf (":", false, false);
    target.kind = kindFromId (kindText);

    if (target.kind == MidiTargetKind::none)
        return target;

    // A master target carries no deck at all, which is what its id says: there is no
    // colon. Reading a deck of zero out of an empty string would quietly turn
    // "ECHO MIX" into a deck A control.
    if (! text.containsChar (':'))
    {
        target.deck = -1;
        return target;
    }

    const auto rest = text.fromFirstOccurrenceOf (":", false, false);
    target.deck = rest.upToFirstOccurrenceOf (":", false, false).getIntValue();

    if (target.kind == MidiTargetKind::hotCue || target.kind == MidiTargetKind::beatLoop)
        target.index = rest.fromFirstOccurrenceOf (":", false, false).getIntValue();

    return target;
}

const std::vector<MidiTarget>& midiLearnTargets()
{
    // The order a performer reaches for things in, then the rest of the faceplate.
    // Everything added after this point goes on the end, so a number in this list
    // never comes to mean something else.
    static const std::vector<MidiTarget> targets = []
    {
        std::vector<MidiTarget> list;

        auto add = [&list] (MidiTargetKind kind, int deck, int index = 0)
        {
            MidiTarget target;
            target.kind = kind;
            target.deck = deck;
            target.index = index;
            list.push_back (target);
        };

        for (int deck = 0; deck < 2; ++deck)
        {
            add (MidiTargetKind::playPause, deck);
            add (MidiTargetKind::cueTrigger, deck);
        }

        add (MidiTargetKind::crossfader, -1);

        for (int deck = 0; deck < 2; ++deck)
            add (MidiTargetKind::fader, deck);

        for (int deck = 0; deck < 2; ++deck)
            add (MidiTargetKind::filter, deck);

        // The hot cues keep the numbers they have always had, then each deck's
        // remaining controls follow its own cues, so a deck's controls stay together.
        for (int deck = 0; deck < 2; ++deck)
            for (int pad = 0; pad < 8; ++pad)
                add (MidiTargetKind::hotCue, deck, pad);

        for (int deck = 0; deck < 2; ++deck)
        {
            add (MidiTargetKind::trim, deck);
            add (MidiTargetKind::eqLow, deck);
            add (MidiTargetKind::eqMid, deck);
            add (MidiTargetKind::eqHigh, deck);
            add (MidiTargetKind::pfl, deck);
            add (MidiTargetKind::loopToggle, deck);
        }

        add (MidiTargetKind::echoMix, -1);
        add (MidiTargetKind::echoDivision, -1);
        add (MidiTargetKind::echoFeedback, -1);
        add (MidiTargetKind::reverbMix, -1);
        add (MidiTargetKind::reverbDecay, -1);
        add (MidiTargetKind::cueFx, -1);

        add (MidiTargetKind::cueMix, -1);
        add (MidiTargetKind::phonesLevel, -1);
        add (MidiTargetKind::splitOutput, -1);

        // Appended, so every number above keeps the meaning it already had.
        add (MidiTargetKind::masterLevel, -1);
        add (MidiTargetKind::browse, -1);

        for (int deck = 0; deck < 2; ++deck)
        {
            add (MidiTargetKind::tempo, deck);
            add (MidiTargetKind::jog, deck);
            add (MidiTargetKind::jogTouch, deck);
            add (MidiTargetKind::sync, deck);
            add (MidiTargetKind::loopIn, deck);
            add (MidiTargetKind::loopOut, deck);
            add (MidiTargetKind::loopHalve, deck);
            add (MidiTargetKind::loopDouble, deck);
            add (MidiTargetKind::loadTrack, deck);
        }

        for (int deck = 0; deck < 2; ++deck)
            for (int i = 0; i < 8; ++i)
                add (MidiTargetKind::beatLoop, deck, i);

        return list;
    }();

    return targets;
}

std::vector<MidiBinding> rev1Profile()
{
    // Numbers from the DDJ-REV1's own message list, as the community Mixxx mapping
    // for this controller uses them. Deck A is channel 1 and deck B channel 2 for
    // transport and mixer; the pad sections sit on channels 8 and 10, and the
    // browse, load, crossfader and master controls on channel 7.
    std::vector<MidiBinding> list;

    auto add = [&list] (MidiTargetKind kind, int deck, int index, bool isNote, int channel, int number)
    {
        MidiBinding binding;
        binding.target.kind = kind;
        binding.target.deck = deck;
        binding.target.index = index;
        binding.isNote = isNote;
        binding.channel = channel;
        binding.number = number;
        list.push_back (binding);
    };

    for (int deck = 0; deck < 2; ++deck)
    {
        const int channel = deck + 1;

        add (MidiTargetKind::playPause, deck, 0, true, channel, 0x0B);
        add (MidiTargetKind::cueTrigger, deck, 0, true, channel, 0x0C);
        add (MidiTargetKind::sync, deck, 0, true, channel, 0x58);
        add (MidiTargetKind::pfl, deck, 0, true, channel, 0x54);
        add (MidiTargetKind::loopToggle, deck, 0, true, channel, 0x14);
        add (MidiTargetKind::loopIn, deck, 0, true, channel, 0x10);
        add (MidiTargetKind::loopOut, deck, 0, true, channel, 0x11);
        add (MidiTargetKind::loopHalve, deck, 0, true, channel, 0x12);
        add (MidiTargetKind::loopDouble, deck, 0, true, channel, 0x13);
        add (MidiTargetKind::jogTouch, deck, 0, true, channel, 0x36);

        add (MidiTargetKind::tempo, deck, 0, false, channel, 0x00);
        add (MidiTargetKind::jog, deck, 0, false, channel, 0x22);
        add (MidiTargetKind::fader, deck, 0, false, channel, 0x13);
        add (MidiTargetKind::trim, deck, 0, false, channel, 0x04);
        add (MidiTargetKind::eqHigh, deck, 0, false, channel, 0x07);
        add (MidiTargetKind::eqMid, deck, 0, false, channel, 0x0B);
        add (MidiTargetKind::eqLow, deck, 0, false, channel, 0x0F);

        // The channel filter and the master section share channel 7.
        add (MidiTargetKind::filter, deck, 0, false, 7, 0x17 + deck);
        add (MidiTargetKind::loadTrack, deck, 0, true, 7, 0x46 + deck);

        // The pads: hot cues on the low notes, the loop lengths on the high ones.
        const int padChannel = 8 + deck * 2;

        for (int i = 0; i < 8; ++i)
        {
            add (MidiTargetKind::hotCue, deck, i, true, padChannel, 0x00 + i);
            add (MidiTargetKind::beatLoop, deck, i, true, padChannel, 0x10 + i);
        }
    }

    add (MidiTargetKind::crossfader, -1, 0, false, 7, 0x1F);
    add (MidiTargetKind::masterLevel, -1, 0, false, 7, 0x08);
    add (MidiTargetKind::phonesLevel, -1, 0, false, 7, 0x0D);
    add (MidiTargetKind::browse, -1, 0, false, 7, 0x40);

    return list;
}

MidiTarget midiTargetAt (int index)
{
    const auto& targets = midiLearnTargets();

    if (index < 0 || index >= static_cast<int> (targets.size()))
        return {};

    return targets[static_cast<size_t> (index)];
}

juce::String MidiBinding::messageText() const
{
    return juce::String (isNote ? "NOTE " : "CC ") + juce::String (number)
           + " CH " + juce::String (channel);
}

// ---------------------------------------------------------------------------
// Mapping
// ---------------------------------------------------------------------------
void MidiMapping::clear()
{
    bindings.clear();
}

MidiBinding MidiMapping::getBinding (int index) const
{
    if (index < 0 || index >= static_cast<int> (bindings.size()))
        return {};

    return bindings[static_cast<size_t> (index)];
}

void MidiMapping::bind (const MidiBinding& binding)
{
    if (! binding.target.isValid())
        return;

    bindings.erase (std::remove_if (bindings.begin(), bindings.end(),
                                    [&binding] (const MidiBinding& existing)
                                    {
                                        if (existing.target == binding.target)
                                            return true;

                                        return existing.isNote == binding.isNote
                                               && existing.channel == binding.channel
                                               && existing.number == binding.number;
                                    }),
                    bindings.end());

    bindings.push_back (binding);
}

void MidiMapping::removeTarget (const MidiTarget& target)
{
    bindings.erase (std::remove_if (bindings.begin(), bindings.end(),
                                    [&target] (const MidiBinding& existing) { return existing.target == target; }),
                    bindings.end());
}

bool MidiMapping::hasTarget (const MidiTarget& target) const
{
    for (const auto& binding : bindings)
        if (binding.target == target)
            return true;

    return false;
}

namespace
{
/** The pad sections of the DDJ-REV1 arrive on the profile's channels, 8 for deck A and
    10 for deck B, and his unit sends deck A's pads one channel lower, on 7. That extra
    channel is an accepted alias for the profile's, not a second profile: the note
    numbers and the targets stay the profile's own, and nothing else about the map
    changes. The exact channel is always tried first, so a map that binds 7 to something
    else keeps that binding. */
int aliasOfPadChannel (int channel)
{
    if (channel == 7)
        return 8;

    if (channel == 9)
        return 10;

    return channel;
}
} // namespace

MidiBinding MidiMapping::bindingFor (const juce::MidiMessage& message) const
{
    const bool isNote = message.isNoteOn() || message.isNoteOff();

    if (! isNote && ! message.isController())
        return {};

    const int channel = message.getChannel();
    const int number = isNote ? message.getNoteNumber() : message.getControllerNumber();

    for (const auto& binding : bindings)
        if (binding.isNote == isNote && binding.channel == channel && binding.number == number)
            return binding;

    // Nothing on that channel: try the pad channel the profile uses for it, so the
    // pads answer on both.
    const int alias = aliasOfPadChannel (channel);

    if (alias != channel)
        for (const auto& binding : bindings)
            if (binding.isNote == isNote && binding.channel == alias && binding.number == number)
                return binding;

    return {};
}

MidiTarget MidiMapping::targetFor (const juce::MidiMessage& message) const
{
    return bindingFor (message).target;
}

juce::String MidiMapping::describe() const
{
    if (bindings.empty())
        return "NO MIDI BINDINGS";

    juce::String text (juce::String (bindings.size()) + (bindings.size() == 1 ? " BINDING: " : " BINDINGS: "));

    for (size_t i = 0; i < bindings.size(); ++i)
    {
        if (i > 0)
            text << ", ";

        text << bindings[i].target.name() << " " << bindings[i].messageText();
    }

    return text;
}

juce::var MidiMapping::toVar() const
{
    juce::Array<juce::var> list;

    for (const auto& binding : bindings)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("type", binding.isNote ? "note" : "cc");
        object->setProperty ("channel", binding.channel);
        object->setProperty ("number", binding.number);
        object->setProperty ("target", binding.target.id());
        object->setProperty ("invert", binding.invert);
        list.add (juce::var (object));
    }

    auto* root = new juce::DynamicObject();
    root->setProperty ("version", 1);
    root->setProperty ("bindings", list);
    return juce::var (root);
}

void MidiMapping::fromVar (const juce::var& value)
{
    auto* root = value.getDynamicObject();

    if (root == nullptr)
        return;

    const auto list = root->getProperty ("bindings");

    if (! list.isArray())
        return;

    // Bindings already in place are kept: the controller profile goes in first and
    // the saved map is laid over it, so a learned knob wins without the rest of the
    // profile disappearing.
    for (const auto& item : *list.getArray())
    {
        auto* object = item.getDynamicObject();

        if (object == nullptr)
            continue;

        MidiBinding binding;
        binding.isNote = object->getProperty ("type").toString() == "note";
        binding.channel = juce::jlimit (1, 16, static_cast<int> (object->getProperty ("channel")));
        binding.number = juce::jlimit (0, 127, static_cast<int> (object->getProperty ("number")));
        binding.target = MidiTarget::fromId (object->getProperty ("target").toString());
        binding.invert = static_cast<bool> (object->getProperty ("invert"));

        if (binding.target.isValid())
            bindings.push_back (binding);
    }
}

bool MidiMapping::load (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse (file.loadFileAsString());

    if (parsed.getDynamicObject() == nullptr)
        return false;

    fromVar (parsed);
    return true;
}

bool MidiMapping::save (const juce::File& file) const
{
    file.getParentDirectory().createDirectory();
    return file.replaceWithText (juce::JSON::toString (toVar()));
}

juce::String MidiMapping::defaultPath()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Blendy")
               .getChildFile ("midi.json")
               .getFullPathName();
}

double midiValueToRange (int rawValue, double minimum, double maximum, bool invert)
{
    const double normalised = juce::jlimit (0.0, 1.0, static_cast<double> (rawValue) / 127.0);
    const double value = invert ? 1.0 - normalised : normalised;
    return minimum + (maximum - minimum) * value;
}

} // namespace blendy
