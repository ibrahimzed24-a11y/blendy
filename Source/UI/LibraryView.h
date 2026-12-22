#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

#include "Library/Crates.h"
#include "Library/FolderWatch.h"
#include "Library/LibraryModel.h"

namespace blendy
{

/**
    The library panel: import a folder, search it, narrow it to a crate, order it
    by BPM or key, drag a track onto a deck.

    Rows are real components rather than a custom-drawn list so every row can be
    a drag source and carry its own A and B load buttons. The panel never reads
    the audio file: it draws the cached overview and the analysed numbers.

    The panel also owns the folder watch and the crates, because both are the
    library's business and nothing else in the app has to know they exist.
*/
class LibraryView final : public juce::Component
{
public:
    LibraryView (LibraryModel& modelToUse, LibraryScanner& scannerToUse);
    ~LibraryView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** The rects the list is built from, so a capture at a given size can be read
        against the layout rather than guessed at from the pixels. */
    juce::String proofLayout() const;

    /** Rebuilds the rows for the current query and entry count. */
    void refresh();

    /** Called from the application timer: scan progress, folder watch, crates. */
    void tick();

    juce::String getQuery() const;

    /** Types into the search box the way a user would, and rebuilds the rows. */
    void setSearchText (const juce::String& text);

    /** Presses a row's own A or B button. False when there is no such row. */
    bool activateRowLoad (int visibleRow, int deck);

    int getNumVisibleRows() const noexcept { return visible.size(); }

    /** The row the user last clicked, which is what ADD in the queue panel takes. */
    int getSelectedIndex() const noexcept { return selectedIndex; }

    /** The row the user has picked, or nullptr when nothing is selected. The
        copy is kept here because the model hands its entries out by value. */
    const LibraryEntry* getSelectedEntry() const;
    void selectRow (int index);

    /** Moves the selection down the visible list, for a controller's browse knob. */
    void moveSelection (int delta);

    // ---- crates ---------------------------------------------------------
    /** Creates a crate with this name and selects it. Returns the index, -1 on a
        name that is empty, taken or over the limit. */
    int createCrate (const juce::String& name);

    /** Creates "CRATE 1", "CRATE 2", ... and opens its name for typing. */
    int createCrateNext();

    bool renameCrate (int crateIndex, const juce::String& name);

    /** -1 shows every track again. */
    void selectCrate (int crateIndex);

    int getSelectedCrate() const noexcept { return selectedCrate; }

    /** The crate a row's + adds to: the last crate picked or made, which stays in
        force while ALL is showing, so a track can be added from the full list. */
    int getTargetCrate() const noexcept { return targetCrate; }
    int getNumCrates() const noexcept { return crates.getNumCrates(); }
    Crate getCrate (int index) const { return crates.getCrate (index); }

    /** Puts the row in the selected crate, or takes it out. False when no crate
        is selected or the row is out of range. */
    bool toggleRowCrate (int entryIndex);

    // ---- order and filters ----------------------------------------------
    void setSort (LibrarySort sortToUse, bool ascendingToUse);
    LibrarySort getSort() const noexcept { return sortMode; }
    bool isSortAscending() const noexcept { return sortAscending; }

    /** A Camelot match on one key, or off for every key. */
    void setKeyFilter (bool on, int root, bool minor);
    void setBpmFilter (int low, int high);   // low <= 0 turns the band off

    juce::String getKeyFilterText() const;
    juce::String getBpmFilterText() const;

    /** The entry index shown on that row, or -1. */
    int getVisibleEntryIndex (int visibleRow) const;
    juce::String getVisibleEntryPath (int visibleRow) const;

    /** What that row shows, analysed numbers included. */
    LibraryEntry getVisibleEntry (int visibleRow) const;

    /** One entry by its library index, for the proof's counts. */
    LibraryEntry getEntry (int entryIndex) const { return model.getEntry (entryIndex); }

    // ---- folder watch ----------------------------------------------------
    /** Runs a folder watch poll now instead of waiting for the timer. */
    void pollFolderNow();
    const FolderWatch::Stats& getWatchStats() const noexcept { return watch.getStats(); }
    juce::String getWatchedFolder() const { return watch.getRoot().getFullPathName(); }

    int getNumEntries() const { return model.getNumEntries(); }
    bool isScanning() const { return scanner.isScanning(); }

    std::function<void()> onImportFolder;
    std::function<void (int index, int deck)> onLoadRequested;   // deck -1: pick one
    std::function<void()> onScanFinished;
    std::function<void (const LibraryEntry*)> onSelectionChanged;

private:
    class Row;

    void rebuildRows();
    void rebuildCrateChips();
    void rebuildFilterItems();
    void updateCountLabel();
    void updateFilterLabel();
    void handleRowClicked (int index, int deck);

    void pumpFolderWatch();
    void pumpPendingScan();
    void applyWatchChange (const FolderChange& change);
    void saveCrates();

    void beginCrateName (int crateIndex);
    void commitCrateName();
    void cancelCrateName();

    LibraryModel& model;
    LibraryScanner& scanner;

    juce::TextButton importButton { "IMPORT FOLDER" };
    juce::TextEditor search;
    juce::Label countLabel;

    // The column header row, aligned with the columns the rows draw.
    juce::Label titleHeader { {}, "TITLE" };
    juce::Label artistHeader { {}, "ARTIST" };
    juce::Label genreHeader { {}, "GENRE" };
    juce::Label labelHeader { {}, "LABEL" };
    juce::Label bpmHeader { {}, "BPM" };
    juce::Label keyHeader { {}, "KEY" };
    juce::Label timeHeader { {}, "TIME" };
    juce::Label emptyLabel;

    // Second header row: crates on the left, order and filters on the right.
    juce::TextButton allChip { "ALL" };
    juce::OwnedArray<juce::TextButton> crateChips;
    juce::TextButton newCrateButton { "+ CRATE" };
    juce::TextButton addedChip { "ADDED" };
    juce::TextButton titleChip { "TITLE" };
    juce::TextButton bpmChip { "BPM" };
    juce::TextButton keyChip { "KEY" };
    juce::TextButton directionButton { "ASC" };
    juce::ComboBox keyBox;
    juce::ComboBox bpmBox;
    juce::Label filterLabel;
    juce::TextEditor crateNameEditor;

    juce::Viewport viewport;
    juce::Component content;
    juce::OwnedArray<Row> rows;

    juce::Array<int> visible;
    int selectedIndex = -1;
    LibraryEntry selectedEntryCopy;
    bool hasSelectedEntryCopy = false;
    int lastAnalysed = -1;
    int lastTotal = -1;
    bool wasScanning = false;
    bool viewDirty = false;

    CrateModel crates;

    // The rail is drawn only when the panel is tall enough to hold it; at the
    // minimum height the playlists fall back to the chip strip in the header.
    juce::Rectangle<int> railBounds;
    juce::Rectangle<int> listLaneBounds;
    juce::Rectangle<int> railCaptionBounds;

    /** False when the panel is too narrow to hold the genre column and a readable
        title. The rows and the header read this one flag, so they cannot disagree. */
    bool showGenreColumn = true;
    int selectedCrate = -1;
    int targetCrate = -1;
    int renamingCrate = -1;
    bool committingName = false;

    LibrarySort sortMode = LibrarySort::added;
    bool sortAscending = true;

    bool hasKeyFilter = false;
    int keyFilterRoot = -1;
    bool keyFilterMinor = false;
    juce::Array<KeySignature> keyOptions;      // combo id = index + 1, index 0 = any

    int bpmLow = 0;
    int bpmHigh = 0;
    struct BpmBand { int low = 0; int high = 0; };
    juce::Array<BpmBand> bpmOptions;           // index 0 = any

    FolderWatch watch;
    juce::String watchedFolderPath;
    double lastWatchPollMs = 0.0;
    double lastScanCheckMs = 0.0;
    juce::StringArray pendingRemovals;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryView)
};

} // namespace blendy
