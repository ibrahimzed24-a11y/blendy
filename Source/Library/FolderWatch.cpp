#include "Library/FolderWatch.h"

#include "Library/LibraryModel.h"

#include <algorithm>

namespace blendy
{

namespace
{
double modifiedMs (const juce::File& file)
{
    return static_cast<double> (file.getLastModificationTime().toMilliseconds());
}

double nowMs()
{
    return juce::Time::getMillisecondCounterHiRes();
}
} // namespace

FolderChange FolderWatch::attach (const juce::File& rootToWatch, const juce::StringArray& knownPaths)
{
    detach();

    root = rootToWatch;

    if (! root.isDirectory())
    {
        root = juce::File();
        return {};
    }

    // The library is the baseline, not the folder: a file that was dropped in
    // while Blendy was closed is an addition, not something to swallow.
    for (const auto& path : knownPaths)
    {
        const juce::File file (path);

        if (file.isAChildOf (root))
            known[path] = { file.getSize(), modifiedMs (file) };
    }

    const auto onDisk = list();
    lastFileCheckMs = nowMs();
    return diffAgainst (onDisk);
}

void FolderWatch::detach()
{
    root = juce::File();
    known.clear();
    directoryTimes.clear();
    lastFileCheckMs = 0.0;
}

juce::Array<juce::File> FolderWatch::list()
{
    juce::Array<juce::File> files;
    std::map<juce::String, double> times;

    if (root.isDirectory())
    {
        times[root.getFullPathName()] = modifiedMs (root);

        for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*",
                                                                juce::File::findFilesAndDirectories))
        {
            const auto file = entry.getFile();

            if (file.isDirectory())
            {
                times[file.getFullPathName()] = modifiedMs (file);
                continue;
            }

            if (LibraryModel::isAudioFile (file))
                files.add (file);
        }
    }

    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFullPathName().compareIgnoreCase (b.getFullPathName()) < 0;
    });

    directoryTimes = std::move (times);
    ++stats.listings;
    return files;
}

bool FolderWatch::refreshDirectoryTimes()
{
    if (! root.isDirectory())
        return true;

    bool changed = false;

    for (auto& [path, recorded] : directoryTimes)
    {
        ++stats.fileStats;

        const juce::File directory (path);

        if (! directory.isDirectory())
        {
            changed = true;
            continue;
        }

        const auto current = modifiedMs (directory);

        if (current != recorded)
        {
            recorded = current;
            changed = true;
        }
    }

    return changed;
}

FolderChange FolderWatch::diffAgainst (const juce::Array<juce::File>& onDisk)
{
    FolderChange change;
    std::map<juce::String, bool> seen;

    for (const auto& file : onDisk)
    {
        const auto path = file.getFullPathName();
        const FileState state { file.getSize(), modifiedMs (file) };
        seen[path] = true;

        const auto found = known.find (path);

        if (found == known.end())
        {
            known[path] = state;
            change.added.add (path);
            continue;
        }

        if (found->second.size != state.size || found->second.modifiedMs != state.modifiedMs)
        {
            found->second = state;
            change.modified.add (path);
        }
    }

    for (auto it = known.begin(); it != known.end();)
    {
        if (seen.find (it->first) == seen.end())
        {
            change.removed.add (it->first);
            it = known.erase (it);
        }
        else
        {
            ++it;
        }
    }

    return change;
}

FolderChange FolderWatch::poll()
{
    ++stats.polls;

    if (! isAttached())
        return {};

    const auto now = nowMs();

    if (refreshDirectoryTimes())
    {
        lastFileCheckMs = now;
        return diffAgainst (list());
    }

    ++stats.listingsSkipped;

    if ((now - lastFileCheckMs) < fileCheckSeconds * 1000.0)
        return {};

    lastFileCheckMs = now;

    FolderChange change;

    for (auto& [path, state] : known)
    {
        ++stats.fileStats;

        const juce::File file (path);

        if (! file.existsAsFile())
        {
            change.removed.add (path);
            continue;
        }

        const FileState current { file.getSize(), modifiedMs (file) };

        if (current.size != state.size || current.modifiedMs != state.modifiedMs)
        {
            state = current;
            change.modified.add (path);
        }
    }

    for (const auto& path : change.removed)
        known.erase (path);

    return change;
}

} // namespace blendy
