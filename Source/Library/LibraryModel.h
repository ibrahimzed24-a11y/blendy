#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>
#include <vector>

#include "Model/TrackInfo.h"

namespace blendy
{

/**
    One row in the library.

    The overview peaks are stored so a row can draw its shape without touching
    the audio file again: they are cached to disk as base64 bytes and survive a
    restart, so reopening Blendy never re-decodes a folder.
*/
struct LibraryEntry
{
    juce::String path;
    juce::String title;          // file name without extension
    juce::String artist;         // from the file's own tags, when it has them
    juce::String genre;
    juce::String label;          // record label, or the album when the file names no label
    juce::String folder;         // parent folder name, for the row subtitle
    double bpm = 0.0;
    double durationSeconds = 0.0;
    KeySignature key;
    double fileModifiedMs = 0.0;
    juce::int64 fileSize = 0;
    bool analysed = false;
    bool missing = false;

    std::vector<float> overviewMin;
    std::vector<float> overviewMax;

    juce::String bpmText() const
    {
        return bpm > 0.0 ? juce::String (bpm, 1) : juce::String ("--");
    }

    juce::String keyText() const
    {
        if (! key.isValid())
            return "--";

        return key.name() + "  " + key.camelot() + (key.isAmbiguous() ? " *" : "");
    }

    juce::String keyDetailText() const { return key.detailText(); }

    juce::String durationText() const
    {
        if (durationSeconds <= 0.0)
            return "--";

        const int total = static_cast<int> (durationSeconds + 0.5);
        return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
    }
};

/** How the library list is ordered. */
enum class LibrarySort
{
    added = 0,   // the order the files were imported in
    title,
    bpm,
    key          // Camelot order, the way a DJ reads the wheel
};

/**
    Everything the library list is asked for in one place: the text search, the
    order, and the two filters. A crate narrows it to its own paths.
*/
struct LibraryQuery
{
    juce::String text;
    LibrarySort sort = LibrarySort::added;
    bool ascending = true;

    bool hasKeyFilter = false;
    int keyRoot = -1;            // pitch class, 0 = C .. 11 = B
    bool keyMinor = false;

    int bpmLow = 0;              // 0 means no BPM band
    int bpmHigh = 0;

    const juce::StringArray* cratePaths = nullptr;   // nullptr: every track
};

/**
    The track library: files on disk, what Blendy knows about them, and a cache
    so the knowledge survives a restart.

    Nothing here touches the GUI, the audio device or the network. The scanner
    thread writes through this class under its own lock, so the message thread
    can read an entry at any time.
*/
class LibraryModel
{
public:
    static constexpr int overviewBuckets = 192;

    LibraryModel() = default;

    // ---- files ----------------------------------------------------------
    /** "*.wav", "*.mp3", ... in the order the file chooser wants them. */
    static juce::StringArray audioExtensions();      // ".wav", ".mp3", ...
    static juce::StringArray audioFilePatterns();    // "*.wav", "*.mp3", ...
    static juce::String audioFileWildcard();
    static bool isAudioFile (const juce::File& file);

    /** Every audio file under a folder, recursively, sorted by path. */
    static juce::Array<juce::File> findAudioFiles (const juce::File& root, int maxFiles = 4000);

    // ---- entries --------------------------------------------------------
    void clear();

    int getNumEntries() const;
    LibraryEntry getEntry (int index) const;

    /** Adds files that are not already known. Returns the indices that still
        need analysis: new files, or files whose size or timestamp changed. */
    juce::Array<int> addFiles (const juce::Array<juce::File>& files);

    /** Decodes and analyses one entry. Blocking, so call it off the message
        thread. Returns false when the file cannot be read. */
    bool analyseEntry (int index);

    /** Indices whose title, folder or path contains the query, case
        insensitive. An empty query returns every entry. */
    juce::Array<int> search (const juce::String& query) const;

    /** The list the panel shows: search, crate, key and BPM filters applied,
        then ordered. Unanalysed tracks sort last in both directions, because a
        track with no BPM yet is not a track at 0 BPM. */
    juce::Array<int> query (const LibraryQuery& request) const;

    int countAnalysed() const;

    /** Indices that still need analysis: new files, changed files, and anything
        a stopped scan left behind. */
    juce::Array<int> getUnanalysedIndices() const;

    /** Every path the library holds, for a crate to prune itself against. */
    juce::StringArray getPaths() const;

    /** -1 when the library does not hold that path. */
    int indexOfPath (const juce::String& path) const;

    /** Drops these paths and closes the gap, so row numbers stay valid. Only
        call it while the scanner is idle: the scanner holds row numbers. */
    int removePaths (const juce::StringArray& paths);

    // ---- cache ----------------------------------------------------------
    bool loadCache (const juce::File& file);
    bool saveCache (const juce::File& file) const;

    juce::var toVar() const;
    void fromVar (const juce::var& value);

    static juce::String defaultCachePath();

    /** `<app data>/Blendy/library-folder.txt`, the folder the app remembers it
        imported. The folder watch reads it, so it watches the same folder the
        app re-imports at launch. */
    static juce::String defaultFolderPath();

private:
    void buildOverview (const juce::AudioBuffer<float>& audio,
                        std::vector<float>& minValues, std::vector<float>& maxValues) const;

    mutable juce::CriticalSection lock;
    std::vector<LibraryEntry> entries;
    juce::HashMap<juce::String, int> indexByPath;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryModel)
};

/**
    Analyses the library queue on a background thread.

    Progress is published through atomics so the UI can poll it from its own
    timer: no message-thread callback, no allocation on the audio path, and the
    same code runs headless in the harness.
*/
class LibraryScanner final : public juce::Thread
{
public:
    explicit LibraryScanner (LibraryModel& modelToUse);
    ~LibraryScanner() override;

    /** Queues these entry indices. The thread is never stopped from here: it owns
        the batch it is working through, and a new batch is handed over under a
        lock. Stopping a thread that was inside a decode used to mean replacing the
        array it was reading underneath it. */
    void startScan (const juce::Array<int>& indices);

    void run() override;

    int getTotal() const noexcept { return total.load(); }
    int getDone() const noexcept { return done.load(); }

    /** Work outstanding, not "the thread is alive": the thread now lives for the
        life of the app, and a capture waits for this to be false. */
    bool isScanning() const noexcept { return outstanding.load() > 0; }

private:
    LibraryModel& model;
    juce::SpinLock queueLock;
    std::shared_ptr<const juce::Array<int>> pending;
    std::atomic<int> outstanding { 0 };
    std::atomic<int> total { 0 };
    std::atomic<int> done { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryScanner)
};

} // namespace blendy
