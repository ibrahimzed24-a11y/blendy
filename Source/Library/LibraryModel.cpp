#include "Library/LibraryModel.h"

#include "Diagnostics/TrailLog.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include "Analysis/TrackAnalyzer.h"

namespace blendy
{

namespace
{
constexpr const char* cacheVersionKey = "version";
// Bumped whenever the analyser's numbers change. A cache written by an older analyser is
// not a cache of this one: his library carried a BPM of 123 for a track this build reads
// at 82, and the two disagreed in the two places they were shown.
constexpr int cacheVersion = 2;
} // namespace

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
juce::StringArray LibraryModel::audioFilePatterns()
{
    juce::StringArray patterns;

    for (const auto& extension : audioExtensions())
        patterns.add ("*" + extension);

    return patterns;
}

juce::String LibraryModel::audioFileWildcard()
{
    return audioFilePatterns().joinIntoString (";");
}

juce::StringArray LibraryModel::audioExtensions()
{
    return { ".wav", ".aiff", ".aif", ".mp3", ".flac", ".ogg", ".m4a" };
}

bool LibraryModel::isAudioFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    const auto extension = file.getFileExtension().toLowerCase();
    return extension.isNotEmpty() && audioExtensions().contains (extension);
}

juce::Array<juce::File> LibraryModel::findAudioFiles (const juce::File& root, int maxFiles)
{
    juce::Array<juce::File> found;

    if (! root.isDirectory())
    {
        if (isAudioFile (root))
            found.add (root);

        return found;
    }

    for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles))
    {
        const auto file = entry.getFile();

        if (isAudioFile (file))
        {
            found.add (file);

            if (found.size() >= maxFiles)
                break;
        }
    }

    // A folder import should read the same way twice, so the order is the path.
    std::sort (found.begin(), found.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFullPathName().compareIgnoreCase (b.getFullPathName()) < 0;
    });

    return found;
}

// ---------------------------------------------------------------------------
// Entries
// ---------------------------------------------------------------------------
void LibraryModel::clear()
{
    const juce::ScopedLock scopedLock (lock);
    entries.clear();
    indexByPath.clear();
}

int LibraryModel::getNumEntries() const
{
    const juce::ScopedLock scopedLock (lock);
    return static_cast<int> (entries.size());
}

LibraryEntry LibraryModel::getEntry (int index) const
{
    const juce::ScopedLock scopedLock (lock);

    if (index < 0 || index >= static_cast<int> (entries.size()))
        return {};

    return entries[static_cast<size_t> (index)];
}

int LibraryModel::countAnalysed() const
{
    const juce::ScopedLock scopedLock (lock);

    int count = 0;
    for (const auto& entry : entries)
        if (entry.analysed)
            ++count;

    return count;
}

juce::Array<int> LibraryModel::addFiles (const juce::Array<juce::File>& files)
{
    juce::Array<int> needsAnalysis;
    const juce::ScopedLock scopedLock (lock);

    for (const auto& file : files)
    {
        if (! isAudioFile (file))
            continue;

        const auto path = file.getFullPathName();
        const auto modified = file.getLastModificationTime().toMilliseconds();
        const auto size = file.getSize();

        if (indexByPath.contains (path))
        {
            const int index = indexByPath[path];
            auto& entry = entries[static_cast<size_t> (index)];

            // Same file, unchanged: nothing to do. Changed on disk: analyse again.
            if (entry.fileModifiedMs != static_cast<double> (modified)
                || entry.fileSize != size
                || ! entry.analysed)
            {
                entry.fileModifiedMs = static_cast<double> (modified);
                entry.fileSize = size;
                entry.missing = false;
                needsAnalysis.add (index);
            }

            continue;
        }

        LibraryEntry entry;
        entry.path = path;
        entry.title = file.getFileNameWithoutExtension();
        entry.folder = file.getParentDirectory().getFileName();
        entry.fileModifiedMs = static_cast<double> (modified);
        entry.fileSize = size;

        entries.push_back (entry);
        const int index = static_cast<int> (entries.size()) - 1;
        indexByPath.set (path, index);
        needsAnalysis.add (index);
    }

    return needsAnalysis;
}

void LibraryModel::buildOverview (const juce::AudioBuffer<float>& audio,
                                  std::vector<float>& minValues, std::vector<float>& maxValues) const
{
    minValues.assign (static_cast<size_t> (overviewBuckets), 0.0f);
    maxValues.assign (static_cast<size_t> (overviewBuckets), 0.0f);

    const int numSamples = audio.getNumSamples();
    if (numSamples <= 0)
        return;

    const int samplesPerBucket = juce::jmax (1, numSamples / overviewBuckets);

    for (int bucket = 0; bucket < overviewBuckets; ++bucket)
    {
        const int start = bucket * samplesPerBucket;
        const int count = juce::jmin (samplesPerBucket, numSamples - start);

        if (count <= 0)
            break;

        float lo = 0.0f, hi = 0.0f;

        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            const auto range = audio.findMinMax (ch, start, count);
            lo = juce::jmin (lo, range.getStart());
            hi = juce::jmax (hi, range.getEnd());
        }

        minValues[static_cast<size_t> (bucket)] = lo;
        maxValues[static_cast<size_t> (bucket)] = hi;
    }
}

bool LibraryModel::analyseEntry (int index)
{
    juce::String path;

    {
        const juce::ScopedLock scopedLock (lock);

        if (index < 0 || index >= static_cast<int> (entries.size()))
            return false;

        path = entries[static_cast<size_t> (index)].path;
    }

    const juce::File file (path);

    if (! file.existsAsFile())
    {
        const juce::ScopedLock scopedLock (lock);
        entries[static_cast<size_t> (index)].missing = true;
        entries[static_cast<size_t> (index)].analysed = true;
        return false;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->lengthInSamples <= 0)
    {
        const juce::ScopedLock scopedLock (lock);
        entries[static_cast<size_t> (index)].analysed = true;
        return false;
    }

    const int numSamples = static_cast<int> (juce::jmin<juce::int64> (reader->lengthInSamples,
                                                                     static_cast<juce::int64> (reader->sampleRate * 60.0 * 30.0)));

    juce::AudioBuffer<float> audio (2, juce::jmax (1, numSamples));
    audio.clear();

    if (! reader->read (&audio, 0, audio.getNumSamples(), 0, true, true))
    {
        const juce::ScopedLock scopedLock (lock);
        entries[static_cast<size_t> (index)].analysed = true;
        return false;
    }

    const auto analysis = TrackAnalyzer::analyse (audio, reader->sampleRate);

    std::vector<float> minValues, maxValues;
    buildOverview (audio, minValues, maxValues);

    {
        const juce::ScopedLock scopedLock (lock);
        auto& entry = entries[static_cast<size_t> (index)];

        // The file's own tags, so the table can show an artist and a genre rather
        // than only a file name.
        entry.artist = reader->metadataValues.getValue ("artist", {});
        entry.genre = reader->metadataValues.getValue ("genre", {});

        // A record's label is what a DJ reads off a sleeve; most files carry it
        // under one of these keys, and the album is the honest fallback.
        for (const auto* key : { "label", "publisher", "organization", "album" })
        {
            entry.label = reader->metadataValues.getValue (key, {});

            if (entry.label.isNotEmpty())
                break;
        }
        entry.bpm = analysis.bpm;
        entry.key = analysis.key;
        entry.durationSeconds = static_cast<double> (reader->lengthInSamples) / reader->sampleRate;
        entry.overviewMin = std::move (minValues);
        entry.overviewMax = std::move (maxValues);
        entry.analysed = true;
        entry.missing = false;
    }

    return true;
}

juce::Array<int> LibraryModel::search (const juce::String& query) const
{
    juce::Array<int> results;
    const auto trimmed = query.trim();

    const juce::ScopedLock scopedLock (lock);

    for (int i = 0; i < static_cast<int> (entries.size()); ++i)
    {
        const auto& entry = entries[static_cast<size_t> (i)];

        if (trimmed.isEmpty()
            || entry.title.containsIgnoreCase (trimmed)
            || entry.folder.containsIgnoreCase (trimmed)
            || entry.path.containsIgnoreCase (trimmed))
        {
            results.add (i);
        }
    }

    return results;
}

// ---------------------------------------------------------------------------
// Query: search, crate, key and BPM filters, then order
// ---------------------------------------------------------------------------
namespace
{
/** 1A, 1B, 2A, 2B ... 12B: the order the Camelot wheel is read in. */
int camelotOrder (const KeySignature& key)
{
    if (! key.isValid())
        return -1;

    const auto code = key.camelot();
    const int number = code.getIntValue();
    const bool minor = code.endsWithChar ('A');
    return number * 2 + (minor ? 0 : 1);
}

bool matchesQuery (const LibraryEntry& entry, const LibraryQuery& request)
{
    if (request.cratePaths != nullptr && ! request.cratePaths->contains (entry.path))
        return false;

    const auto text = request.text.trim();

    if (text.isNotEmpty()
        && ! entry.title.containsIgnoreCase (text)
        && ! entry.folder.containsIgnoreCase (text)
        && ! entry.path.containsIgnoreCase (text))
        return false;

    if (request.hasKeyFilter)
    {
        if (! entry.key.isValid()
            || entry.key.root != request.keyRoot
            || entry.key.isMinor != request.keyMinor)
            return false;
    }

    if (request.bpmLow > 0)
    {
        // A track with no tempo yet cannot be said to be in the band, so the
        // filter says so rather than putting it at 0 BPM.
        if (entry.bpm <= 0.0 || entry.bpm < request.bpmLow || entry.bpm >= request.bpmHigh)
            return false;
    }

    return true;
}
} // namespace

juce::Array<int> LibraryModel::query (const LibraryQuery& request) const
{
    struct Row
    {
        int index = 0;
        double bpm = 0.0;
        int keyOrder = -1;
        juce::String title;
    };

    std::vector<Row> rows;

    {
        const juce::ScopedLock scopedLock (lock);
        rows.reserve (entries.size());

        for (int i = 0; i < static_cast<int> (entries.size()); ++i)
        {
            const auto& entry = entries[static_cast<size_t> (i)];

            if (matchesQuery (entry, request))
                rows.push_back ({ i, entry.bpm, camelotOrder (entry.key), entry.title });
        }
    }

    const bool ascending = request.ascending;

    std::stable_sort (rows.begin(), rows.end(), [&] (const Row& a, const Row& b)
    {
        auto less = [ascending] (auto lhs, auto rhs) { return ascending ? lhs < rhs : rhs < lhs; };

        switch (request.sort)
        {
            case LibrarySort::bpm:
                if (a.bpm != b.bpm)
                {
                    const bool aKnown = a.bpm > 0.0;
                    const bool bKnown = b.bpm > 0.0;

                    if (aKnown != bKnown)
                        return aKnown;

                    return less (a.bpm, b.bpm);
                }
                break;

            case LibrarySort::key:
                if (a.keyOrder != b.keyOrder)
                {
                    const bool aKnown = a.keyOrder >= 0;
                    const bool bKnown = b.keyOrder >= 0;

                    if (aKnown != bKnown)
                        return aKnown;

                    return less (a.keyOrder, b.keyOrder);
                }
                break;

            case LibrarySort::title:
            {
                const int byTitle = a.title.compareIgnoreCase (b.title);

                if (byTitle != 0)
                    return ascending ? byTitle < 0 : byTitle > 0;

                break;
            }

            case LibrarySort::added:
            default:
                return ascending ? a.index < b.index : a.index > b.index;
        }

        // A tie keeps import order, so two tracks at 128 BPM never swap places
        // between two rebuilds of the list.
        return a.index < b.index;
    });

    juce::Array<int> results;
    results.ensureStorageAllocated (static_cast<int> (rows.size()));

    for (const auto& row : rows)
        results.add (row.index);

    return results;
}

juce::Array<int> LibraryModel::getUnanalysedIndices() const
{
    juce::Array<int> results;
    const juce::ScopedLock scopedLock (lock);

    for (int i = 0; i < static_cast<int> (entries.size()); ++i)
        if (! entries[static_cast<size_t> (i)].analysed)
            results.add (i);

    return results;
}

juce::StringArray LibraryModel::getPaths() const
{
    juce::StringArray paths;
    const juce::ScopedLock scopedLock (lock);

    for (const auto& entry : entries)
        paths.add (entry.path);

    return paths;
}

int LibraryModel::indexOfPath (const juce::String& path) const
{
    const juce::ScopedLock scopedLock (lock);
    return indexByPath.contains (path) ? indexByPath[path] : -1;
}

int LibraryModel::removePaths (const juce::StringArray& paths)
{
    if (paths.isEmpty())
        return 0;

    const juce::ScopedLock scopedLock (lock);

    std::vector<LibraryEntry> kept;
    kept.reserve (entries.size());

    for (auto& entry : entries)
        if (! paths.contains (entry.path))
            kept.push_back (std::move (entry));

    const int removed = static_cast<int> (entries.size() - kept.size());

    if (removed == 0)
        return 0;

    entries = std::move (kept);
    indexByPath.clear();

    for (int i = 0; i < static_cast<int> (entries.size()); ++i)
        indexByPath.set (entries[static_cast<size_t> (i)].path, i);

    return removed;
}

// ---------------------------------------------------------------------------
// Cache
// ---------------------------------------------------------------------------
juce::String LibraryModel::defaultCachePath()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Blendy")
               .getChildFile ("library.json")
               .getFullPathName();
}

juce::String LibraryModel::defaultFolderPath()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Blendy")
               .getChildFile ("library-folder.txt")
               .getFullPathName();
}

juce::var LibraryModel::toVar() const
{
    const juce::ScopedLock scopedLock (lock);

    auto* root = new juce::DynamicObject();
    root->setProperty (cacheVersionKey, cacheVersion);

    juce::Array<juce::var> list;

    for (const auto& entry : entries)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("path", entry.path);
        object->setProperty ("artist", entry.artist);
        object->setProperty ("genre", entry.genre);
        object->setProperty ("label", entry.label);
        object->setProperty ("bpm", entry.bpm);
        object->setProperty ("duration", entry.durationSeconds);
        object->setProperty ("root", entry.key.root);
        object->setProperty ("minor", entry.key.isMinor);
        object->setProperty ("altRoot", entry.key.alternativeRoot);
        object->setProperty ("altMinor", entry.key.alternativeIsMinor);
        object->setProperty ("confidence", static_cast<double> (entry.key.confidence));
        object->setProperty ("modified", entry.fileModifiedMs);
        object->setProperty ("size", static_cast<juce::int64> (entry.fileSize));
        object->setProperty ("analysed", entry.analysed);

        if (! entry.overviewMin.empty())
        {
            // 192 min/max pairs as 8-bit values: the shape survives a restart
            // without re-reading a single audio file.
            juce::MemoryBlock bytes;
            const auto count = entry.overviewMin.size() + entry.overviewMax.size();
            bytes.setSize (count);

            auto* data = static_cast<juce::uint8*> (bytes.getData());
            size_t position = 0;

            for (const auto value : entry.overviewMin)
                data[position++] = static_cast<juce::uint8> (juce::jlimit (0, 255,
                    juce::roundToInt ((value * 0.5f + 0.5f) * 255.0f)));

            for (const auto value : entry.overviewMax)
                data[position++] = static_cast<juce::uint8> (juce::jlimit (0, 255,
                    juce::roundToInt ((value * 0.5f + 0.5f) * 255.0f)));

            object->setProperty ("overview", bytes.toBase64Encoding());
        }

        list.add (juce::var (object));
    }

    root->setProperty ("entries", list);
    return juce::var (root);
}

void LibraryModel::fromVar (const juce::var& value)
{
    auto* root = value.getDynamicObject();

    if (root == nullptr)
        return;

    const auto list = root->getProperty ("entries");

    if (! list.isArray())
        return;

    const juce::ScopedLock scopedLock (lock);
    entries.clear();
    indexByPath.clear();

    for (const auto& item : *list.getArray())
    {
        auto* object = item.getDynamicObject();

        if (object == nullptr)
            continue;

        LibraryEntry entry;
        entry.path = object->getProperty ("path").toString();

        if (entry.path.isEmpty())
            continue;

        const juce::File file (entry.path);
        entry.title = file.getFileNameWithoutExtension();
        entry.folder = file.getParentDirectory().getFileName();
        entry.artist = object->getProperty ("artist").toString();
        entry.genre = object->getProperty ("genre").toString();
        entry.label = object->getProperty ("label").toString();
        entry.bpm = static_cast<double> (object->getProperty ("bpm"));
        entry.durationSeconds = static_cast<double> (object->getProperty ("duration"));
        entry.key.root = static_cast<int> (object->getProperty ("root"));
        entry.key.isMinor = static_cast<bool> (object->getProperty ("minor"));

        const auto altRoot = object->getProperty ("altRoot");

        if (! altRoot.isVoid())
        {
            entry.key.alternativeRoot = juce::jlimit (-1, 11, static_cast<int> (altRoot));
            entry.key.alternativeIsMinor = static_cast<bool> (object->getProperty ("altMinor"));
        }
        entry.key.confidence = static_cast<float> (static_cast<double> (object->getProperty ("confidence")));
        entry.fileModifiedMs = static_cast<double> (object->getProperty ("modified"));
        entry.fileSize = static_cast<juce::int64> (static_cast<double> (object->getProperty ("size")));
        entry.analysed = static_cast<bool> (object->getProperty ("analysed"));
        entry.missing = ! file.existsAsFile();

        const auto overview = object->getProperty ("overview").toString();

        if (overview.isNotEmpty())
        {
            juce::MemoryBlock bytes;
            bytes.fromBase64Encoding (overview);

            const auto expected = static_cast<size_t> (overviewBuckets) * 2;

            if (bytes.getSize() == expected)
            {
                const auto* data = static_cast<const juce::uint8*> (bytes.getData());
                entry.overviewMin.resize (static_cast<size_t> (overviewBuckets));
                entry.overviewMax.resize (static_cast<size_t> (overviewBuckets));

                for (int i = 0; i < overviewBuckets; ++i)
                {
                    entry.overviewMin[static_cast<size_t> (i)] = (data[i] / 255.0f) * 2.0f - 1.0f;
                    entry.overviewMax[static_cast<size_t> (i)] = (data[overviewBuckets + i] / 255.0f) * 2.0f - 1.0f;
                }
            }
        }

        entries.push_back (entry);
        indexByPath.set (entry.path, static_cast<int> (entries.size()) - 1);
    }
}

bool LibraryModel::loadCache (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse (file.loadFileAsString());

    if (parsed.getDynamicObject() == nullptr)
        return false;

    // The version was written and never read, so every cache was accepted for ever and a
    // row analysed by an older build kept its old numbers. A cache of another version is
    // not this build's cache: the folder is scanned again instead.
    if (static_cast<int> (parsed.getProperty (cacheVersionKey, 0)) != cacheVersion)
        return false;

    fromVar (parsed);
    return true;
}

bool LibraryModel::saveCache (const juce::File& file) const
{
    file.getParentDirectory().createDirectory();
    return file.replaceWithText (juce::JSON::toString (toVar()));
}

// ---------------------------------------------------------------------------
// Scanner
// ---------------------------------------------------------------------------
LibraryScanner::LibraryScanner (LibraryModel& modelToUse)
    : juce::Thread ("blendy-library"), model (modelToUse)
{
}

LibraryScanner::~LibraryScanner()
{
    signalThreadShouldExit();
    stopThread (5000);
}

void LibraryScanner::startScan (const juce::Array<int>& indices)
{
    if (indices.isEmpty())
    {
        total.store (0);
        done.store (0);
        return;
    }

    bool tookTheSlot = false;

    {
        const juce::SpinLock::ScopedLockType lock (queueLock);

        // A batch the thread has not picked up yet is replaced in place; the
        // count of outstanding work only grows when a new slot is filled.
        tookTheSlot = pending == nullptr;
        pending = std::make_shared<const juce::Array<int>> (indices);
    }

    total.store (indices.size());
    done.store (0);

    if (tookTheSlot)
        outstanding.fetch_add (1);

    if (! indices.isEmpty() && ! isThreadRunning())
        startThread();
}

void LibraryScanner::run()
{
    while (! threadShouldExit())
    {
        std::shared_ptr<const juce::Array<int>> batch;

        {
            const juce::SpinLock::ScopedLockType lock (queueLock);
            batch = pending;
            pending.reset();
        }

        if (batch == nullptr)
        {
            wait (25);
            continue;
        }

        for (const auto index : *batch)
        {
            if (threadShouldExit())
                return;

            // One unreadable file must not take the app with it: the analysis of a
            // file nobody has opened before is where a decode throws.
            try
            {
                model.analyseEntry (index);
            }
            catch (...)
            {
                trail::write ("LIBRARY  analysis threw on entry " + juce::String (index));
            }

            done.fetch_add (1);
        }

        outstanding.fetch_sub (1);
    }
}

} // namespace blendy
