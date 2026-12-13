#pragma once

#include <juce_core/juce_core.h>

namespace blendy
{

/** One named list of tracks: a crate, in the language a DJ uses for it. */
struct Crate
{
    juce::String name;
    juce::StringArray tracks;   // full paths, in the order they were added

    int getNumTracks() const noexcept { return tracks.size(); }
    bool contains (const juce::String& path) const { return tracks.contains (path); }
};

/**
    The crates: named lists the user builds by hand and loads from.

    Membership is stored as file paths, not library row numbers, so a crate
    survives a re-import, a re-sort and a restart. The file is the library's own
    JSON next to the cache, so nothing outside the library has to know about it.
*/
class CrateModel
{
public:
    // Declared because the non-copyable macro below suppresses the implicit one.
    CrateModel() = default;

    static constexpr int maxNameLength = 24;
    static constexpr int maxCrates = 24;
    static constexpr int maxTracks = 5000;

    /** `<app data>/Blendy/crates.json`, next to the library cache. */
    static juce::String defaultPath();

    /** Trimmed, inner runs of spaces collapsed, control characters dropped, cut
        to maxNameLength. Empty when nothing usable is left. */
    static juce::String sanitiseName (const juce::String& name);

    int getNumCrates() const noexcept { return crates.size(); }
    Crate getCrate (int index) const;
    juce::StringArray getNames() const;

    /** Case-insensitive; -1 when there is no such crate. */
    int indexOfName (const juce::String& name) const;

    /** -1 when the name is empty, already taken, or there are already maxCrates. */
    int create (const juce::String& name);

    /** Creates "CRATE 1", "CRATE 2", ... whichever number is free. */
    int createNext();

    bool rename (int index, const juce::String& name);
    bool remove (int index);

    bool addTrack (int index, const juce::String& path);
    bool removeTrack (int index, const juce::String& path);
    bool contains (int index, const juce::String& path) const;

    /** Drops any path the library no longer holds. Returns how many went. */
    int pruneTo (const juce::StringArray& libraryPaths);

    bool load (const juce::File& file);
    bool save (const juce::File& file) const;

    juce::var toVar() const;
    void fromVar (const juce::var& value);

private:
    juce::Array<Crate> crates;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CrateModel)
};

} // namespace blendy
