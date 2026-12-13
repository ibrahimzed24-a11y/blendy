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
    return MidiTargetKind::none;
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
        case MidiTargetKind::none:       break;
    }

    return "UNMAPPED";
}

juce::String MidiTarget::id() const
{
    if (kind == MidiTargetKind::crossfader)
        return "crossfader";

    if (kind == MidiTargetKind::cueMix || kind == MidiTargetKind::phonesLevel
        || kind == MidiTargetKind::splitOutput)
        return kindId (kind);

    if (kind == MidiTargetKind::none)
        return "none";

    juce::String text = kindId (kind) + ":" + juce::String (deck);

    if (kind == MidiTargetKind::hotCue)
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

    const auto rest = text.fromFirstOccurrenceOf (":", false, false);
    target.deck = rest.upToFirstOccurrenceOf (":", false, false).getIntValue();

    if (target.kind == MidiTargetKind::hotCue)
        target.index = rest.fromFirstOccurrenceOf (":", false, false).getIntValue();

    return target;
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

    bindings.clear();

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
