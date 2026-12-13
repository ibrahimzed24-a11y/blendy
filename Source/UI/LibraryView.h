#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

#include "Library/LibraryModel.h"

namespace blendy
{

/**
    The library panel: import a folder, search it, drag a track onto a deck.

    Rows are real components rather than a custom-drawn list so every row can be
    a drag source and carry its own A and B load buttons. The panel never reads
    the audio file: it draws the cached overview and the analysed numbers.
*/
class LibraryView final : public juce::Component
{
public:
    LibraryView (LibraryModel& modelToUse, LibraryScanner& scannerToUse);
    ~LibraryView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Rebuilds the rows for the current query and entry count. */
    void refresh();

    /** Called from the application timer: scan progress and live updates. */
    void tick();

    juce::String getQuery() const;

    /** Types into the search box the way a user would, and rebuilds the rows. */
    void setSearchText (const juce::String& text);

    /** Presses a row's own A or B button. False when there is no such row. */
    bool activateRowLoad (int visibleRow, int deck);

    int getNumVisibleRows() const noexcept { return visible.size(); }

    /** The row the user last clicked, which is what ADD in the queue panel takes. */
    int getSelectedIndex() const noexcept { return selectedIndex; }
    void selectRow (int index);

    std::function<void()> onImportFolder;
    std::function<void (int index, int deck)> onLoadRequested;   // deck -1: pick one
    std::function<void()> onScanFinished;

private:
    class Row;

    void rebuildRows();
    void updateCountLabel();
    void handleRowClicked (int index, int deck);

    LibraryModel& model;
    LibraryScanner& scanner;

    juce::TextButton importButton { "IMPORT FOLDER" };
    juce::TextEditor search;
    juce::Label countLabel;
    juce::Label emptyLabel;

    juce::Viewport viewport;
    juce::Component content;
    juce::OwnedArray<Row> rows;

    juce::Array<int> visible;
    int selectedIndex = -1;
    int lastAnalysed = -1;
    int lastTotal = -1;
    bool wasScanning = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryView)
};

} // namespace blendy
