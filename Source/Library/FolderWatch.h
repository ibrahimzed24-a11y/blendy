#pragma once

#include <juce_core/juce_core.h>

#include <map>

namespace blendy
{

/** What one look at the imported folder found. */
struct FolderChange
{
    juce::StringArray added;      // audio files on disk that the library does not hold
    juce::StringArray removed;    // library paths that are no longer on disk
    juce::StringArray modified;   // library paths whose size or timestamp changed

    bool isEmpty() const noexcept
    {
        return added.isEmpty() && removed.isEmpty() && modified.isEmpty();
    }

    int size() const noexcept { return added.size() + removed.size() + modified.size(); }
};

/**
    Watches the imported folder so a file dropped into it shows up in the library
    without a second import, and a file taken out of it leaves.

    JUCE has no cross-platform filesystem watcher, and FSEvents would mean an
    Objective-C++ translation unit, a run loop and a second code path that CI
    cannot run on Linux, so this is a timed rescan in two tiers:

    - every `pollSeconds` the root and the subdirectories the last listing found
      are stat-ed (a handful of stat calls, no listing, no audio file touched);
      only a directory whose modification time changed is listed again, because
      adding or removing a file is exactly what changes that time;
    - every `fileCheckSeconds` the files already known are stat-ed once, so a
      track replaced in place is re-analysed. Nothing is decoded here.

    A poll with nothing to do therefore costs a few stats and reads no directory.
    The counters are public so the proof can show that an idle minute is zero
    listings rather than a claim.
*/
class FolderWatch
{
public:
    struct Stats
    {
        int polls = 0;
        int listings = 0;        // directory walks performed
        int listingsSkipped = 0; // polls answered from directory stats alone
        int fileStats = 0;       // single-file stats performed
    };

    // Declared because the non-copyable macro below suppresses the implicit one.
    FolderWatch() = default;

    static constexpr int pollSeconds = 2;
    static constexpr int fileCheckSeconds = 30;

    /** Points the watch at a folder and returns the difference between what is
        on disk and the paths the library already holds. */
    FolderChange attach (const juce::File& rootToWatch, const juce::StringArray& knownPaths);

    void detach();

    bool isAttached() const noexcept { return root.isDirectory(); }
    juce::File getRoot() const noexcept { return root; }

    /** The timed rescan. Cheap when nothing changed; see the class comment. */
    FolderChange poll();

    const Stats& getStats() const noexcept { return stats; }

private:
    struct FileState
    {
        juce::int64 size = 0;
        double modifiedMs = 0.0;
    };

    /** Stats every directory the last listing saw. True when one changed. */
    bool refreshDirectoryTimes();

    /** Compares a fresh listing against what is known and updates it. */
    FolderChange diffAgainst (const juce::Array<juce::File>& onDisk);

    juce::Array<juce::File> list();

    juce::File root;
    std::map<juce::String, FileState> known;
    std::map<juce::String, double> directoryTimes;
    double lastFileCheckMs = 0.0;
    Stats stats;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FolderWatch)
};

} // namespace blendy
