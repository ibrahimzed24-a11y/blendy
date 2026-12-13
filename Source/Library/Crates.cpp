#include "Library/Crates.h"

namespace blendy
{

namespace
{
constexpr const char* versionKey = "version";
constexpr const char* cratesKey = "crates";
constexpr const char* nameKey = "name";
constexpr const char* tracksKey = "tracks";
constexpr int fileVersion = 1;
} // namespace

juce::String CrateModel::defaultPath()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Blendy")
               .getChildFile ("crates.json")
               .getFullPathName();
}

juce::String CrateModel::sanitiseName (const juce::String& name)
{
    juce::String cleaned;

    for (const auto character : name)
        if (character >= ' ' && character != 0x7f)
            cleaned << character;

    // Inner runs of spaces become one space, and the ends lose theirs, so two
    // crates cannot read the same while comparing different.
    cleaned = cleaned.replaceCharacters ("\t\r\n", "   ").trim();

    while (cleaned.contains ("  "))
        cleaned = cleaned.replace ("  ", " ");

    return cleaned.substring (0, maxNameLength).trim();
}

Crate CrateModel::getCrate (int index) const
{
    if (index < 0 || index >= crates.size())
        return {};

    return crates[index];
}

juce::StringArray CrateModel::getNames() const
{
    juce::StringArray names;

    for (const auto& crate : crates)
        names.add (crate.name);

    return names;
}

int CrateModel::indexOfName (const juce::String& name) const
{
    const auto wanted = sanitiseName (name);

    for (int i = 0; i < crates.size(); ++i)
        if (crates[i].name.equalsIgnoreCase (wanted))
            return i;

    return -1;
}

int CrateModel::create (const juce::String& name)
{
    const auto cleaned = sanitiseName (name);

    if (cleaned.isEmpty() || crates.size() >= maxCrates || indexOfName (cleaned) >= 0)
        return -1;

    Crate crate;
    crate.name = cleaned;
    crates.add (crate);
    return crates.size() - 1;
}

int CrateModel::createNext()
{
    for (int number = 1; number <= maxCrates + 1; ++number)
    {
        const auto name = "CRATE " + juce::String (number);

        if (indexOfName (name) < 0)
        {
            const int created = create (name);

            if (created >= 0)
                return created;
        }
    }

    return -1;
}

bool CrateModel::rename (int index, const juce::String& name)
{
    const auto cleaned = sanitiseName (name);

    if (index < 0 || index >= crates.size() || cleaned.isEmpty())
        return false;

    const int existing = indexOfName (cleaned);

    if (existing >= 0 && existing != index)
        return false;

    crates.getReference (index).name = cleaned;
    return true;
}

bool CrateModel::remove (int index)
{
    if (index < 0 || index >= crates.size())
        return false;

    crates.remove (index);
    return true;
}

bool CrateModel::addTrack (int index, const juce::String& path)
{
    if (index < 0 || index >= crates.size() || path.isEmpty())
        return false;

    auto& crate = crates.getReference (index);

    if (crate.contains (path) || crate.tracks.size() >= maxTracks)
        return false;

    crate.tracks.add (path);
    return true;
}

bool CrateModel::removeTrack (int index, const juce::String& path)
{
    if (index < 0 || index >= crates.size())
        return false;

    auto& crate = crates.getReference (index);
    const int found = crate.tracks.indexOf (path);

    if (found < 0)
        return false;

    crate.tracks.remove (found);
    return true;
}

bool CrateModel::contains (int index, const juce::String& path) const
{
    if (index < 0 || index >= crates.size())
        return false;

    return crates[index].contains (path);
}

int CrateModel::pruneTo (const juce::StringArray& libraryPaths)
{
    int removed = 0;

    for (auto& crate : crates)
    {
        for (int i = crate.tracks.size(); --i >= 0;)
        {
            if (! libraryPaths.contains (crate.tracks[i]))
            {
                crate.tracks.remove (i);
                ++removed;
            }
        }
    }

    return removed;
}

juce::var CrateModel::toVar() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty (versionKey, fileVersion);

    juce::Array<juce::var> list;

    for (const auto& crate : crates)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty (nameKey, crate.name);

        juce::Array<juce::var> tracks;

        for (const auto& track : crate.tracks)
            tracks.add (juce::var (track));

        object->setProperty (tracksKey, tracks);
        list.add (juce::var (object));
    }

    root->setProperty (cratesKey, list);
    return juce::var (root);
}

void CrateModel::fromVar (const juce::var& value)
{
    auto* root = value.getDynamicObject();

    if (root == nullptr)
        return;

    const auto list = root->getProperty (cratesKey);

    if (! list.isArray())
        return;

    crates.clear();

    for (const auto& item : *list.getArray())
    {
        auto* object = item.getDynamicObject();

        if (object == nullptr)
            continue;

        const auto name = sanitiseName (object->getProperty (nameKey).toString());

        if (name.isEmpty() || indexOfName (name) >= 0 || crates.size() >= maxCrates)
            continue;

        Crate crate;
        crate.name = name;

        const auto tracks = object->getProperty (tracksKey);

        if (tracks.isArray())
        {
            for (const auto& track : *tracks.getArray())
            {
                const auto path = track.toString();

                if (path.isNotEmpty() && ! crate.contains (path) && crate.tracks.size() < maxTracks)
                    crate.tracks.add (path);
            }
        }

        crates.add (crate);
    }
}

bool CrateModel::load (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse (file.loadFileAsString());

    if (parsed.getDynamicObject() == nullptr)
        return false;

    fromVar (parsed);
    return true;
}

bool CrateModel::save (const juce::File& file) const
{
    file.getParentDirectory().createDirectory();
    return file.replaceWithText (juce::JSON::toString (toVar()));
}

} // namespace blendy
