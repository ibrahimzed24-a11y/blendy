#include "UI/LibraryView.h"

#include "UI/Tokens.h"

namespace blendy
{

using namespace tokens;

namespace
{
constexpr int rowHeight = metrics::libraryRow;
constexpr int thumbWidth = 96;
constexpr int numberWidth = 30;
constexpr int bpmWidth = 54;
constexpr int keyWidth = 104;   // room for the ambiguity marker
constexpr int durationWidth = 50;
constexpr int artistWidth = 150;
constexpr int genreWidth = 90;
constexpr int labelWidth = 120;   // the record label, as a sleeve would print it
constexpr int loadButtonWidth = 26;
constexpr int controlHeight = metrics::libraryHeader - 2;   // the 22 px header control
constexpr int crateButtonWidth = metrics::libraryCrateChip;

// The columns that are always there, and the least important one, which goes when the
// panel is too narrow to hold the title column at a readable width. Without this the
// title was left with 22 px at the narrow design size while the rows kept drawing a
// full title over the next column, and the header read "TI.".
constexpr int titleMinWidth = 120;

int fixedColumnsWidth (bool withGenre)
{
    return bpmWidth + keyWidth + durationWidth + labelWidth + artistWidth
         + (withGenre ? genreWidth : 0) + loadButtonWidth * 3 + metrics::space1 + metrics::space2;
}

bool fitsWithGenre (int rowWidth, int leftInset)
{
    return rowWidth - leftInset - fixedColumnsWidth (true) >= titleMinWidth;
}

juce::String chipLabel (const juce::String& text)
{
    return text.toUpperCase();
}

int textWidth (const juce::String& text)
{
    return juce::roundToInt (juce::GlyphArrangement::getStringWidth (type::label(), text));
}

/** A chip: a header button that stays lit while its state is the one in force. */
void styleChip (juce::Button& chip, const juce::String& id)
{
    chip.setComponentID (id);
    chip.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    chip.setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
    chip.setColour (juce::TextButton::textColourOffId, colour::textSecondary);
    chip.setColour (juce::TextButton::textColourOnId, colour::textPrimary);
}
} // namespace

// ---------------------------------------------------------------------------
// One row: number, overview, title, bpm, key, length, crate, load A / load B.
// ---------------------------------------------------------------------------
class LibraryView::Row final : public juce::Component
{
public:
    Row (LibraryView& ownerToUse, int entryIndexToUse, int rowNumberToUse)
        : owner (ownerToUse), entryIndex (entryIndexToUse), rowNumber (rowNumberToUse)
    {
        setInterceptsMouseClicks (true, true);

        for (auto* button : { &crateButton, &loadA, &loadB })
        {
            button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
            button->setColour (juce::TextButton::textColourOffId, colour::textSecondary);
            addAndMakeVisible (*button);
        }

        crateButton.setComponentID ("row-crate-" + juce::String (entryIndex));
        crateButton.setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
        crateButton.setColour (juce::TextButton::textColourOnId, colour::textPrimary);

        loadA.onClick = [this] { owner.handleRowClicked (entryIndex, 0); };
        loadB.onClick = [this] { owner.handleRowClicked (entryIndex, 1); };
        crateButton.onClick = [this] { owner.toggleRowCrate (entryIndex); };
    }

    void triggerLoad (int deck)
    {
        (deck == 0 ? loadA : loadB).triggerClick();
    }

    void setEntry (const LibraryEntry& entryToUse, bool inCrate, bool crateAvailable)
    {
        entry = entryToUse;
        crateButton.setToggleState (inCrate, juce::dontSendNotification);
        crateButton.setButtonText (inCrate ? "-" : "+");
        crateButton.setEnabled (crateAvailable);
        crateButton.setColour (juce::TextButton::textColourOffId,
                               crateAvailable ? colour::textSecondary : colour::textTertiary);
        repaint();
    }

    void setSelected (bool shouldBeSelected)
    {
        selected = shouldBeSelected;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds();

        // Every row is a card sitting on the striped panel, so the stripes never run
        // through the text. The selected one is a step lighter with a 3 px accent edge;
        // colour never fills the row.
        const auto card = bounds.reduced (2, 2).toFloat();

        g.setColour (selected ? colour::surfaceRaised
                              : (hover ? colour::surfaceInset.brighter (0.05f)
                                       : colour::surfaceInset));
        g.fillRoundedRectangle (card, metrics::radiusSmall);
        g.setColour (colour::lineHighlight.withAlpha (selected ? 0.8f : 0.35f));
        g.drawRoundedRectangle (card.reduced (0.5f), metrics::radiusSmall, 1.0f);

        if (selected)
        {
            juce::Path edge;
            edge.addRoundedRectangle (card.getX(), card.getY(), 3.0f, card.getHeight(),
                                      metrics::radiusSmall);
            g.setColour (colour::accentSignal);
            g.fillPath (edge);
        }

        const auto rowSecondary = colour::textSecondary;
        const auto rowTertiary = selected ? colour::textSecondary : colour::textTertiary;

        g.setColour (colour::lineHairline);
        g.fillRect (bounds.removeFromBottom (1));

        auto row = bounds.reduced (0, 0);
        auto number = row.removeFromLeft (numberWidth).reduced (metrics::space3, 0);

        g.setFont (type::numericSm());
        g.setColour (rowTertiary);
        g.drawText (juce::String (rowNumber), number, juce::Justification::centredRight, false);

        auto thumb = row.removeFromLeft (thumbWidth).reduced (0, metrics::space2);

        if (! entry.overviewMax.empty())
        {
            g.setColour (selected ? colour::textInverse.withAlpha (0.55f) : colour::waveUnplayed);
            const int columns = thumb.getWidth();
            const int centreY = thumb.getCentreY();
            const int halfHeight = juce::jmax (1, thumb.getHeight() / 2);

            for (int column = 0; column < columns; ++column)
            {
                const size_t index = static_cast<size_t> (
                    (static_cast<juce::int64> (column) * static_cast<juce::int64> (entry.overviewMax.size()))
                    / juce::jmax (1, columns));

                const float top = juce::jlimit (-1.0f, 1.0f, entry.overviewMax[juce::jmin (index, entry.overviewMax.size() - 1)]);
                const float bottom = juce::jlimit (-1.0f, 1.0f, entry.overviewMin[juce::jmin (index, entry.overviewMin.size() - 1)]);

                const int y1 = centreY - juce::roundToInt (top * halfHeight);
                const int y2 = centreY - juce::roundToInt (bottom * halfHeight);
                g.fillRect (thumb.getX() + column, juce::jmin (y1, y2),
                            1, juce::jmax (1, std::abs (y2 - y1)));
            }
        }
        else
        {
            g.setColour (colour::lineHairline);
            g.fillRect (thumb.withSizeKeepingCentre (thumb.getWidth(), 1));
        }

        row.removeFromLeft (metrics::space2);

        // The buttons themselves are placed in resized(); here their width is
        // only taken out of the row so the columns line up.
        row.removeFromRight (loadButtonWidth * 3 + metrics::space1);
        row.removeFromRight (metrics::space2);

        const bool withGenre = owner.showGenreColumn;

        auto genreArea = withGenre ? row.removeFromRight (genreWidth) : juce::Rectangle<int>();
        auto labelArea = row.removeFromRight (labelWidth);
        auto durationArea = row.removeFromRight (durationWidth);
        auto keyArea = row.removeFromRight (keyWidth);
        auto bpmArea = row.removeFromRight (bpmWidth);
        auto artistArea = row.removeFromRight (artistWidth);

        g.setFont (type::numericSm());
        g.setColour (entry.analysed ? rowSecondary : rowTertiary);
        g.drawText (entry.analysed ? entry.bpmText() : juce::String ("..."), bpmArea,
                    juce::Justification::centredRight, false);

        // The key sits in its own box, the way the reference prints Camelot codes.
        if (entry.analysed)
        {
            const auto box = keyArea.withSizeKeepingCentre (38, 16);
            // The key's own colour, the same one the deck's readout uses: a DJ finds the
            // compatible track by colour before he reads the number.
            const auto keyFill = colour::keyColour (entry.key.camelot());

            g.setColour (selected ? keyFill.brighter (0.25f) : keyFill);
            g.fillRoundedRectangle (box.toFloat(), metrics::radiusSmall);
            g.setColour (colour::surfaceBase);
            g.setFont (type::numericSm());
            // The Camelot code alone: the reference prints the number a DJ mixes
            // by, and "A min 8A" in a 38 px box is a clipped word.
            g.drawText (entry.key.camelot(), box, juce::Justification::centred, false);
        }
        else
        {
            g.setColour (rowTertiary);
            g.drawText ("--", keyArea, juce::Justification::centredRight, false);
        }

        g.setColour (rowTertiary);
        g.drawText (entry.analysed ? entry.durationText() : juce::String ("--"), durationArea,
                    juce::Justification::centredRight, false);

        g.setColour (rowSecondary);
        g.setFont (type::label());
        g.drawText (entry.artist, artistArea, juce::Justification::centredLeft, true);
        if (! genreArea.isEmpty())
            g.drawText (entry.genre, genreArea, juce::Justification::centredLeft, true);

        g.setColour (rowTertiary);
        g.drawText (entry.label, labelArea, juce::Justification::centredLeft, true);

        auto titleArea = row;

        if (entry.missing)
        {
            g.setColour (selected ? colour::textInverse : colour::stateError);
            g.setFont (type::body());
            g.drawText (entry.title + "   MISSING", titleArea, juce::Justification::centredLeft, true);
            return;
        }

        // The folder sits immediately after the title rather than against the
        // BPM column, so a row reads as one line and not three islands.
        if (entry.folder.isNotEmpty())
        {
            const int titleWidth = juce::jlimit (120, juce::jmax (120, titleArea.getWidth() - 110),
                                                 juce::roundToInt (juce::GlyphArrangement::getStringWidth (type::body(),
                                                                                                          entry.title)) + 12);
            g.setColour (colour::textTertiary);
            g.setFont (type::label());
            g.drawText (entry.folder, titleArea.removeFromRight (titleArea.getWidth() - titleWidth),
                        juce::Justification::centredLeft, true);
        }

        g.setColour (colour::textPrimary);
        g.setFont (type::body());
        g.drawText (entry.title, titleArea, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        // The buttons are placed here rather than in paint() so they keep their
        // hit areas when the window changes size.
        auto row = getLocalBounds().reduced (0, 0);
        row.removeFromLeft (numberWidth + thumbWidth + metrics::space2);
        auto loadBArea = row.removeFromRight (loadButtonWidth);
        auto loadAArea = row.removeFromRight (loadButtonWidth);
        auto crateArea = row.removeFromRight (loadButtonWidth);
        loadA.setBounds (loadAArea.reduced (0, 6));
        loadB.setBounds (loadBArea.reduced (0, 6));
        crateButton.setBounds (crateArea.reduced (0, 6));
    }

    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

    void mouseDown (const juce::MouseEvent&) override
    {
        owner.selectRow (entryIndex);
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        owner.handleRowClicked (entryIndex, -1);
    }

    void mouseDrag (const juce::MouseEvent& event) override
    {
        if (event.getDistanceFromDragStart() < 6 || dragStarted)
            return;

        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
        {
            if (! container->isDragAndDropActive())
            {
                dragStarted = true;
                container->startDragging ("library:" + juce::String (entryIndex), this);
            }
        }
    }

    void mouseUp (const juce::MouseEvent&) override { dragStarted = false; }

private:
    LibraryView& owner;
    int entryIndex = 0;
    int rowNumber = 0;
    LibraryEntry entry;
    bool hover = false;
    bool selected = false;
    bool dragStarted = false;

    juce::TextButton crateButton { "+" };
    juce::TextButton loadA { "A" };
    juce::TextButton loadB { "B" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Row)
};

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------
LibraryView::LibraryView (LibraryModel& modelToUse, LibraryScanner& scannerToUse)
    : model (modelToUse), scanner (scannerToUse)
{
    setComponentID ("library");

    importButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    importButton.onClick = [this] { if (onImportFolder != nullptr) onImportFolder(); };
    addAndMakeVisible (importButton);

    search.setFont (type::body());
    search.setTextToShowWhenEmpty ("SEARCH TITLE, ARTIST OR FOLDER", colour::textTertiary);
    search.setColour (juce::TextEditor::backgroundColourId, colour::surfaceWell);
    search.setColour (juce::TextEditor::outlineColourId, colour::lineHairline);
    search.setColour (juce::TextEditor::focusedOutlineColourId, colour::lineStrong);
    search.setColour (juce::TextEditor::textColourId, colour::textPrimary);
    search.setColour (juce::TextEditor::highlightColourId, colour::accentDim.withAlpha (0.35f));
    search.setColour (juce::CaretComponent::caretColourId, colour::accentSignal);
    search.setIndents (metrics::space2, 0);
    search.onTextChange = [this] { rebuildRows(); };
    addAndMakeVisible (search);

    countLabel.setFont (type::label());
    countLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    countLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (countLabel);

    for (auto* header : { &titleHeader, &artistHeader, &bpmHeader, &keyHeader, &timeHeader, &genreHeader,
                          &labelHeader })
    {
        header->setFont (type::label());
        header->setColour (juce::Label::textColourId, colour::textTertiary);
        addAndMakeVisible (*header);
    }

    titleHeader.setJustificationType (juce::Justification::centredLeft);
    bpmHeader.setJustificationType (juce::Justification::centredRight);
    keyHeader.setJustificationType (juce::Justification::centredRight);
    timeHeader.setJustificationType (juce::Justification::centredRight);
    artistHeader.setJustificationType (juce::Justification::centredLeft);
    genreHeader.setJustificationType (juce::Justification::centredLeft);
    labelHeader.setJustificationType (juce::Justification::centredLeft);

    emptyLabel.setFont (type::label());
    emptyLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    emptyLabel.setJustificationType (juce::Justification::centred);
    emptyLabel.setText ("NO TRACKS YET. IMPORT A FOLDER, OR DRAG FILES FROM THE FINDER.",
                        juce::dontSendNotification);
    addChildComponent (emptyLabel);

    // Crates.
    styleChip (allChip, "crate-all");
    allChip.setToggleState (true, juce::dontSendNotification);
    allChip.onClick = [this] { selectCrate (-1); };
    addAndMakeVisible (allChip);

    styleChip (newCrateButton, "crate-new");
    newCrateButton.onClick = [this] { createCrateNext(); };
    addAndMakeVisible (newCrateButton);

    crateNameEditor.setComponentID ("crate-name");
    crateNameEditor.setFont (type::body());
    crateNameEditor.setColour (juce::TextEditor::backgroundColourId, colour::surfaceWell);
    crateNameEditor.setColour (juce::TextEditor::outlineColourId, colour::lineStrong);
    crateNameEditor.setColour (juce::TextEditor::focusedOutlineColourId, colour::accentSignal);
    crateNameEditor.setColour (juce::TextEditor::textColourId, colour::textPrimary);
    crateNameEditor.setColour (juce::TextEditor::highlightColourId, colour::accentDim.withAlpha (0.35f));
    crateNameEditor.setColour (juce::CaretComponent::caretColourId, colour::accentSignal);
    crateNameEditor.setIndents (metrics::space2, 0);
    crateNameEditor.setInputRestrictions (CrateModel::maxNameLength);
    crateNameEditor.onReturnKey = [this] { commitCrateName(); };
    crateNameEditor.onEscapeKey = [this] { cancelCrateName(); };
    crateNameEditor.onFocusLost = [this] { commitCrateName(); };
    addChildComponent (crateNameEditor);

    // Order.
    struct SortChip { juce::TextButton* button; LibrarySort mode; const char* id; };

    for (const auto& chip : { SortChip { &addedChip, LibrarySort::added, "sort-added" },
                              SortChip { &titleChip, LibrarySort::title, "sort-title" },
                              SortChip { &bpmChip, LibrarySort::bpm, "sort-bpm" },
                              SortChip { &keyChip, LibrarySort::key, "sort-key" } })
    {
        styleChip (*chip.button, chip.id);
        const auto mode = chip.mode;
        chip.button->onClick = [this, mode]
        {
            // A second press on the chip in force turns the order round, which is
            // what the ASC/DESC button does too.
            setSort (mode, mode == sortMode ? ! sortAscending : true);
        };
        addAndMakeVisible (*chip.button);
    }

    styleChip (directionButton, "sort-direction");
    directionButton.onClick = [this] { setSort (sortMode, ! sortAscending); };
    addAndMakeVisible (directionButton);

    keyBox.setComponentID ("filter-key");
    keyBox.setColour (juce::ComboBox::backgroundColourId, colour::surfaceRaised);
    keyBox.setColour (juce::ComboBox::outlineColourId, colour::lineStrong);
    keyBox.setColour (juce::ComboBox::textColourId, colour::textSecondary);
    keyBox.setColour (juce::ComboBox::arrowColourId, colour::textTertiary);
    keyBox.onChange = [this]
    {
        const int index = keyBox.getSelectedId() - 1;

        if (index > 0 && index < keyOptions.size())
        {
            hasKeyFilter = true;
            keyFilterRoot = keyOptions[index].root;
            keyFilterMinor = keyOptions[index].isMinor;
        }
        else
        {
            hasKeyFilter = false;
            keyFilterRoot = -1;
            keyFilterMinor = false;
        }

        rebuildRows();
    };
    addAndMakeVisible (keyBox);

    bpmBox.setComponentID ("filter-bpm");
    bpmBox.setColour (juce::ComboBox::backgroundColourId, colour::surfaceRaised);
    bpmBox.setColour (juce::ComboBox::outlineColourId, colour::lineStrong);
    bpmBox.setColour (juce::ComboBox::textColourId, colour::textSecondary);
    bpmBox.setColour (juce::ComboBox::arrowColourId, colour::textTertiary);
    bpmBox.onChange = [this]
    {
        const int index = bpmBox.getSelectedId() - 1;

        if (index > 0 && index < bpmOptions.size())
        {
            bpmLow = bpmOptions[index].low;
            bpmHigh = bpmOptions[index].high;
        }
        else
        {
            bpmLow = 0;
            bpmHigh = 0;
        }

        rebuildRows();
    };
    addAndMakeVisible (bpmBox);

    filterLabel.setComponentID ("filter-state");
    filterLabel.setFont (type::label());
    filterLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    filterLabel.setJustificationType (juce::Justification::centredLeft);
    addChildComponent (filterLabel);

    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (metrics::space2);
    addAndMakeVisible (viewport);

    crates.load (juce::File (CrateModel::defaultPath()));

    rebuildCrateChips();
    rebuildFilterItems();
    rebuildRows();
}

LibraryView::~LibraryView() = default;

// ---------------------------------------------------------------------------
// Crates
// ---------------------------------------------------------------------------
void LibraryView::saveCrates()
{
    crates.save (juce::File (CrateModel::defaultPath()));
}

void LibraryView::rebuildCrateChips()
{
    crateChips.clear();

    for (int i = 0; i < crates.getNumCrates(); ++i)
    {
        // The count on the chip, so a crate never has to be opened to know whether
        // it holds two tracks or none.
        auto* chip = new juce::TextButton (chipLabel (crates.getCrate (i).name) + " "
                                           + juce::String (crates.getCrate (i).getNumTracks()));
        styleChip (*chip, "crate-chip-" + juce::String (i));
        chip->onClick = [this, i]
        {
            // A second press on the crate in force opens its name for typing.
            if (i == selectedCrate)
                beginCrateName (i);
            else
                selectCrate (i);
        };
        addAndMakeVisible (chip);
        crateChips.add (chip);
    }

    for (int i = 0; i < crateChips.size(); ++i)
        crateChips[i]->setToggleState (i == selectedCrate, juce::dontSendNotification);

    allChip.setToggleState (selectedCrate < 0, juce::dontSendNotification);
    resized();
}

int LibraryView::createCrate (const juce::String& name)
{
    const int index = crates.create (name);

    if (index < 0)
        return -1;

    saveCrates();
    selectedCrate = index;
    targetCrate = index;
    rebuildCrateChips();
    rebuildRows();
    return index;
}

int LibraryView::createCrateNext()
{
    const int index = crates.createNext();

    if (index < 0)
        return -1;

    saveCrates();
    selectedCrate = index;
    targetCrate = index;
    rebuildCrateChips();
    rebuildRows();
    beginCrateName (index);
    return index;
}

bool LibraryView::renameCrate (int crateIndex, const juce::String& name)
{
    if (! crates.rename (crateIndex, name))
        return false;

    saveCrates();
    rebuildCrateChips();
    rebuildRows();
    return true;
}

void LibraryView::selectCrate (int crateIndex)
{
    if (crateIndex >= crates.getNumCrates())
        crateIndex = -1;

    selectedCrate = crateIndex;

    if (crateIndex >= 0)
        targetCrate = crateIndex;

    rebuildCrateChips();
    rebuildRows();
}

bool LibraryView::toggleRowCrate (int entryIndex)
{
    if (targetCrate < 0 || targetCrate >= crates.getNumCrates()
        || entryIndex < 0 || entryIndex >= model.getNumEntries())
        return false;

    const auto entry = model.getEntry (entryIndex);
    const bool inCrate = crates.contains (targetCrate, entry.path);
    const bool changed = inCrate ? crates.removeTrack (targetCrate, entry.path)
                                 : crates.addTrack (targetCrate, entry.path);

    if (changed)
    {
        saveCrates();
        rebuildCrateChips();
        rebuildRows();
    }

    return changed;
}

void LibraryView::beginCrateName (int crateIndex)
{
    if (crateIndex < 0 || crateIndex >= crateChips.size())
        return;

    renamingCrate = crateIndex;
    auto bounds = crateChips[crateIndex]->getBounds();
    crateNameEditor.setBounds (bounds);
    crateNameEditor.setText (crates.getCrate (crateIndex).name, false);
    crateNameEditor.setVisible (true);
    crateNameEditor.toFront (true);
    crateNameEditor.grabKeyboardFocus();
    crateNameEditor.selectAll();
}

void LibraryView::commitCrateName()
{
    if (committingName || renamingCrate < 0)
        return;

    committingName = true;
    const auto typed = crateNameEditor.getText();
    const int target = renamingCrate;

    crateNameEditor.setVisible (false);
    renamingCrate = -1;

    // An empty or refused name leaves the crate as it was rather than deleting it.
    if (CrateModel::sanitiseName (typed).isNotEmpty())
        renameCrate (target, typed);

    committingName = false;
    resized();
}

void LibraryView::cancelCrateName()
{
    if (committingName)
        return;

    committingName = true;
    crateNameEditor.setVisible (false);
    renamingCrate = -1;
    committingName = false;
    resized();
}

// ---------------------------------------------------------------------------
// Order and filters
// ---------------------------------------------------------------------------
void LibraryView::setSort (LibrarySort sortToUse, bool ascendingToUse)
{
    sortMode = sortToUse;
    sortAscending = ascendingToUse;

    addedChip.setToggleState (sortMode == LibrarySort::added, juce::dontSendNotification);
    titleChip.setToggleState (sortMode == LibrarySort::title, juce::dontSendNotification);
    bpmChip.setToggleState (sortMode == LibrarySort::bpm, juce::dontSendNotification);
    keyChip.setToggleState (sortMode == LibrarySort::key, juce::dontSendNotification);
    directionButton.setButtonText (sortAscending ? "ASC" : "DESC");

    rebuildRows();
}

void LibraryView::setKeyFilter (bool on, int root, bool minor)
{
    hasKeyFilter = on;
    keyFilterRoot = on ? root : -1;
    keyFilterMinor = on && minor;

    // Restore the box to the entry that matches, or to ANY KEY.
    int selected = 1;

    if (hasKeyFilter)
        for (int i = 1; i < keyOptions.size(); ++i)
            if (keyOptions[i].root == keyFilterRoot && keyOptions[i].isMinor == keyFilterMinor)
                selected = i + 1;

    keyBox.setSelectedId (selected, juce::dontSendNotification);
    rebuildRows();
}

void LibraryView::setBpmFilter (int low, int high)
{
    bpmLow = low > 0 ? low : 0;
    bpmHigh = bpmLow > 0 ? juce::jmax (high, bpmLow + 1) : 0;

    int selected = 1;

    if (bpmLow > 0)
        for (int i = 1; i < bpmOptions.size(); ++i)
            if (bpmOptions[i].low == bpmLow && bpmOptions[i].high == bpmHigh)
                selected = i + 1;

    bpmBox.setSelectedId (selected, juce::dontSendNotification);
    rebuildRows();
}

juce::String LibraryView::getKeyFilterText() const
{
    if (! hasKeyFilter)
        return "ANY KEY";

    KeySignature key;
    key.root = keyFilterRoot;
    key.isMinor = keyFilterMinor;
    return key.name() + "  " + key.camelot();
}

juce::String LibraryView::getBpmFilterText() const
{
    if (bpmLow <= 0)
        return "ANY BPM";

    return juce::String (bpmLow) + "-" + juce::String (bpmHigh - 1);
}

void LibraryView::rebuildFilterItems()
{
    // Keys: the ones the library actually holds, in Camelot order.
    juce::Array<KeySignature> keys;
    const int total = model.getNumEntries();

    for (int i = 0; i < total; ++i)
    {
        const auto key = model.getEntry (i).key;

        if (! key.isValid())
            continue;

        bool known = false;

        for (const auto& existing : keys)
            if (existing.root == key.root && existing.isMinor == key.isMinor)
                known = true;

        if (! known)
            keys.add (key);
    }

    std::sort (keys.begin(), keys.end(), [] (const KeySignature& a, const KeySignature& b)
    {
        const int orderA = a.camelot().getIntValue() * 2 + (a.camelot().endsWithChar ('A') ? 0 : 1);
        const int orderB = b.camelot().getIntValue() * 2 + (b.camelot().endsWithChar ('A') ? 0 : 1);
        return orderA < orderB;
    });

    // Index 0 is the "any key" entry, so a combo id is always the option index
    // plus one and the two can never drift apart.
    keyOptions.clear();
    keyOptions.add (KeySignature());

    for (const auto& key : keys)
        keyOptions.add (key);

    keyBox.clear (juce::dontSendNotification);

    for (int i = 0; i < keyOptions.size(); ++i)
        keyBox.addItem (i == 0 ? juce::String ("ANY KEY")
                               : keyOptions[i].name() + "  " + keyOptions[i].camelot(),
                        i + 1);

    // BPM bands: ten wide, so a filter says something a DJ can read.
    if (bpmOptions.isEmpty())
    {
        bpmOptions.add ({ 0, 0 });
        bpmOptions.add ({ 1, 60 });

        for (int low = 60; low <= 170; low += 10)
            bpmOptions.add ({ low, low + 10 });

        bpmOptions.add ({ 180, 1000 });
    }

    if (bpmBox.getNumItems() == 0)
    {
        bpmBox.addItem ("ANY BPM", 1);

        for (int i = 1; i < bpmOptions.size(); ++i)
        {
            const auto band = bpmOptions[i];
            bpmBox.addItem (band.high >= 1000 ? "180 +"
                                              : (band.low < 60 ? "< 60"
                                                               : juce::String (band.low) + "-" + juce::String (band.high - 1)),
                            i + 1);
        }
    }

    // Restore both boxes to the state in force, which the rebuild can have moved.
    int selectedKey = 1;

    if (hasKeyFilter)
        for (int i = 1; i < keyOptions.size(); ++i)
            if (keyOptions[i].root == keyFilterRoot && keyOptions[i].isMinor == keyFilterMinor)
                selectedKey = i + 1;

    keyBox.setSelectedId (selectedKey, juce::dontSendNotification);

    int selectedBpm = 1;

    if (bpmLow > 0)
        for (int i = 1; i < bpmOptions.size(); ++i)
            if (bpmOptions[i].low == bpmLow && bpmOptions[i].high == bpmHigh)
                selectedBpm = i + 1;

    bpmBox.setSelectedId (selectedBpm, juce::dontSendNotification);
}

// ---------------------------------------------------------------------------
// Folder watch
// ---------------------------------------------------------------------------
void LibraryView::pollFolderNow()
{
    lastWatchPollMs = juce::Time::getMillisecondCounterHiRes();
    applyWatchChange (watch.poll());
}

void LibraryView::pumpFolderWatch()
{
    // This runs at the faceplate's timer rate, so nothing here may touch the disk
    // more often than the watch itself: the remembered folder is read on the same
    // two second beat as the poll, not thirty times a second.
    const double now = juce::Time::getMillisecondCounterHiRes();

    if ((now - lastWatchPollMs) < FolderWatch::pollSeconds * 1000.0)
        return;

    lastWatchPollMs = now;

    // The remembered folder is the one the app re-imports at launch, so it is
    // the one worth watching. It is read again whenever it changes on disk.
    const juce::File folderFile (LibraryModel::defaultFolderPath());
    const auto remembered = folderFile.existsAsFile() ? folderFile.loadFileAsString().trim()
                                                      : juce::String();

    if (remembered != watchedFolderPath)
    {
        watchedFolderPath = remembered;
        const juce::File folder (remembered);

        if (remembered.isNotEmpty() && folder.isDirectory())
            applyWatchChange (watch.attach (folder, model.getPaths()));
        else
            watch.detach();

        return;
    }

    if (! watch.isAttached())
        return;

    applyWatchChange (watch.poll());
}

void LibraryView::applyWatchChange (const FolderChange& change)
{
    if (change.isEmpty())
        return;

    if (! change.removed.isEmpty())
        pendingRemovals.addArray (change.removed);

    juce::Array<juce::File> changed;

    for (const auto& path : change.added)
        changed.add (juce::File (path));

    for (const auto& path : change.modified)
        changed.add (juce::File (path));

    if (! changed.isEmpty())
        model.addFiles (changed);

    // The rows follow the folder on the next tick; analysis lands a moment later.
    viewDirty = true;
}

void LibraryView::pumpPendingScan()
{
    if (scanner.isScanning())
        return;

    // Twice a second is enough to notice a new row, and it keeps the entry list
    // out of the thirty-a-second path.
    const double now = juce::Time::getMillisecondCounterHiRes();

    if ((now - lastScanCheckMs) < 500.0)
        return;

    lastScanCheckMs = now;

    if (! pendingRemovals.isEmpty())
    {
        const int removed = model.removePaths (pendingRemovals);
        pendingRemovals.clear();

        if (removed > 0)
        {
            crates.pruneTo (model.getPaths());
            saveCrates();
            rebuildRows();
            rebuildFilterItems();

            if (onScanFinished != nullptr)
                onScanFinished();
        }
    }

    // Anything not analysed yet — a new file, a replaced file, or a scan that was
    // stopped by another import — is picked up here rather than left as "...".
    const auto unanalysed = model.getUnanalysedIndices();

    if (! unanalysed.isEmpty())
        scanner.startScan (unanalysed);
}

// ---------------------------------------------------------------------------
// Rows
// ---------------------------------------------------------------------------
juce::String LibraryView::getQuery() const
{
    return search.getText();
}

void LibraryView::setSearchText (const juce::String& text)
{
    search.setText (text, juce::dontSendNotification);
    rebuildRows();
}

bool LibraryView::activateRowLoad (int visibleRow, int deck)
{
    if (visibleRow < 0 || visibleRow >= rows.size())
        return false;

    rows[visibleRow]->triggerLoad (deck);
    return true;
}

int LibraryView::getVisibleEntryIndex (int visibleRow) const
{
    if (visibleRow < 0 || visibleRow >= visible.size())
        return -1;

    return visible[visibleRow];
}

juce::String LibraryView::getVisibleEntryPath (int visibleRow) const
{
    const int index = getVisibleEntryIndex (visibleRow);
    return index >= 0 ? model.getEntry (index).path : juce::String();
}

LibraryEntry LibraryView::getVisibleEntry (int visibleRow) const
{
    const int index = getVisibleEntryIndex (visibleRow);
    return index >= 0 ? model.getEntry (index) : LibraryEntry();
}

void LibraryView::handleRowClicked (int index, int deck)
{
    if (onLoadRequested != nullptr)
        onLoadRequested (index, deck);
}

void LibraryView::rebuildRows()
{
    rows.clear();

    LibraryQuery request;
    request.text = search.getText();
    request.sort = sortMode;
    request.ascending = sortAscending;
    request.hasKeyFilter = hasKeyFilter;
    request.keyRoot = keyFilterRoot;
    request.keyMinor = keyFilterMinor;
    request.bpmLow = bpmLow;
    request.bpmHigh = bpmHigh;

    const auto crate = selectedCrate >= 0 ? crates.getCrate (selectedCrate) : Crate();

    if (selectedCrate >= 0)
        request.cratePaths = &crate.tracks;

    visible = model.query (request);

    for (int i = 0; i < visible.size(); ++i)
    {
        const int entryIndex = visible[i];
        auto* row = new Row (*this, entryIndex, i + 1);
        const bool inCrate = targetCrate >= 0 && crates.contains (targetCrate, model.getEntry (entryIndex).path);
        row->setEntry (model.getEntry (entryIndex), inCrate, targetCrate >= 0);
        rows.add (row);
        content.addAndMakeVisible (row);
    }

    content.setSize (juce::jmax (0, viewport.getWidth() - viewport.getScrollBarThickness()),
                     juce::jmax (1, rows.size() * rowHeight));

    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * rowHeight, content.getWidth(), rowHeight);

    lastAnalysed = model.countAnalysed();
    lastTotal = model.getNumEntries();

    for (int i = 0; i < rows.size() && i < visible.size(); ++i)
        rows[i]->setSelected (visible[i] == selectedIndex);

    const bool empty = rows.isEmpty();
    emptyLabel.setVisible (empty);

    if (empty)
    {
        if (model.getNumEntries() == 0)
            emptyLabel.setText ("NO TRACKS YET. IMPORT A FOLDER, OR DRAG FILES FROM THE FINDER.",
                                juce::dontSendNotification);
        else if (selectedCrate >= 0)
            emptyLabel.setText ("THIS CRATE IS EMPTY. PICK ALL, THEN PRESS + ON A TRACK.",
                                juce::dontSendNotification);
        else
            emptyLabel.setText ("NOTHING MATCHES THAT SEARCH AND FILTER.",
                                juce::dontSendNotification);

        emptyLabel.toFront (false);
    }

    // With nothing picked, the first track is picked for him: the row is lit, the
    // well fills, and LOAD has something to load without a click first.
    //
    // And when the picked row leaves the list - a search narrows past it, a crate does
    // not hold it, a filter excludes it - the pick moves to the first row that is there.
    // It used to stay on the row that was gone: nothing was lit in the list while the
    // well beside it still named the track that had been picked, which reads as a well
    // showing a track that is not in the library.
    if (visible.isEmpty())
    {
        if (selectedIndex >= 0)
            selectRow (-1);
    }
    else if (std::find (visible.begin(), visible.end(), selectedIndex) == visible.end())
    {
        selectRow (visible[0]);
    }

    updateCountLabel();
    updateFilterLabel();
    resized();
}

void LibraryView::refresh()
{
    rebuildCrateChips();
    rebuildFilterItems();
    rebuildRows();
}

void LibraryView::selectRow (int index)
{
    selectedIndex = index;

    for (int i = 0; i < rows.size() && i < visible.size(); ++i)
        rows[i]->setSelected (visible[i] == selectedIndex);

    hasSelectedEntryCopy = false;

    for (int i = 0; i < static_cast<int> (visible.size()); ++i)
    {
        if (visible[static_cast<size_t> (i)] == selectedIndex)
        {
            selectedEntryCopy = model.getEntry (selectedIndex);
            hasSelectedEntryCopy = true;
            break;
        }
    }

    if (onSelectionChanged != nullptr)
        onSelectionChanged (getSelectedEntry());
}

const LibraryEntry* LibraryView::getSelectedEntry() const
{
    return hasSelectedEntryCopy ? &selectedEntryCopy : nullptr;
}

void LibraryView::moveSelection (int delta)
{
    if (visible.isEmpty() || delta == 0)
        return;

    int position = 0;

    for (int i = 0; i < static_cast<int> (visible.size()); ++i)
        if (visible[static_cast<size_t> (i)] == selectedIndex)
            position = i;

    position = juce::jlimit (0, static_cast<int> (visible.size()) - 1, position + delta);
    selectRow (visible[static_cast<size_t> (position)]);

    // Keep the picked row on screen, or the knob appears to do nothing.
    const int rowY = position * rowHeight;
    const auto view = viewport.getViewPositionY();
    const int viewHeight = viewport.getViewHeight();

    if (rowY < view)
        viewport.setViewPosition (0, rowY);
    else if (rowY + rowHeight > view + viewHeight)
        viewport.setViewPosition (0, rowY + rowHeight - viewHeight);
}

void LibraryView::updateFilterLabel()
{
    juce::StringArray parts;

    // The strip speaks in upper case, so the readout does too, rather than
    // shouting FILTERED at a key that is written D min.
    if (hasKeyFilter)
        parts.add (getKeyFilterText().toUpperCase());

    if (bpmLow > 0)
        parts.add (getBpmFilterText());

    const auto text = parts.isEmpty() ? juce::String()
                                      : "FILTERED  " + parts.joinIntoString ("  ");

    filterLabel.setText (text, juce::dontSendNotification);
    filterLabel.setVisible (text.isNotEmpty());
}

void LibraryView::updateCountLabel()
{
    if (scanner.isScanning())
    {
        countLabel.setText ("ANALYSING " + juce::String (scanner.getDone()) + "/" + juce::String (scanner.getTotal()),
                            juce::dontSendNotification);
        return;
    }

    const int total = model.getNumEntries();
    const auto query = search.getText().trim();

    juce::String text = juce::String (total) + (total == 1 ? " TRACK" : " TRACKS");

    if (selectedCrate >= 0)
        text = juce::String (visible.size()) + " IN " + chipLabel (crates.getCrate (selectedCrate).name);
    else if (query.isNotEmpty() || hasKeyFilter || bpmLow > 0)
        text = juce::String (visible.size()) + " OF " + text;

    countLabel.setText (text, juce::dontSendNotification);
}

void LibraryView::tick()
{
    pumpFolderWatch();
    pumpPendingScan();

    const int analysed = model.countAnalysed();
    const int total = model.getNumEntries();
    const bool dirty = viewDirty;
    viewDirty = false;

    if (scanner.isScanning())
    {
        wasScanning = true;

        if (dirty)
        {
            rebuildFilterItems();
            rebuildRows();
        }

        updateCountLabel();

        // A row that just finished shows its numbers without a rebuild.
        if (analysed != lastAnalysed)
        {
            lastAnalysed = analysed;

            for (int i = 0; i < rows.size() && i < visible.size(); ++i)
                rows[i]->setEntry (model.getEntry (visible[i]),
                                   targetCrate >= 0 && crates.contains (targetCrate, model.getEntry (visible[i]).path),
                                   targetCrate >= 0);
        }

        return;
    }

    // The scan can finish between two ticks, so the finished state is detected
    // from the model rather than from a transition this timer happened to see.
    if (dirty || wasScanning || analysed != lastAnalysed || total != lastTotal)
    {
        const bool finishedScan = wasScanning;
        wasScanning = false;
        lastAnalysed = analysed;
        lastTotal = total;
        rebuildFilterItems();
        rebuildRows();

        if (finishedScan && onScanFinished != nullptr)
            onScanFinished();
    }
}

void LibraryView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds();

    tokens::surfaces::panel (g, getLocalBounds(), metrics::radiusMedium);

    // The list sits in a recessed striped lane inside the panel, not on the panel itself.
    if (! listLaneBounds.isEmpty())
    {
        g.setColour (colour::surfaceInset);
        g.fillRoundedRectangle (listLaneBounds.toFloat(), metrics::radiusSmall);

        // The stripes mark rows, so they stop where the rows stop. Running them down the
        // whole lane turned two tracks in a tall window into two tracks over a striped
        // void, which reads as a loading failure rather than as empty space.
        const int rowsHeight = juce::jmin (listLaneBounds.getHeight(),
                                           rows.size() * rowHeight + metrics::space1 * 2);
        tokens::surfaces::stripes (g, listLaneBounds.withHeight (rowsHeight),
                                   metrics::radiusSmall, 6, colour::surfaceWell);
    }

    if (! railBounds.isEmpty())
    {
        g.setColour (colour::surfaceWell);
        g.fillRoundedRectangle (railBounds.toFloat(), metrics::radiusSmall);

        g.setColour (colour::lineHairline);
        g.fillRect (railBounds.getX() + metrics::space2,
                    railBounds.getY() + metrics::libraryRailCaption - 1,
                    railBounds.getWidth() - metrics::space4, 1);
    }

    // The caption belongs to the crates wherever they are: down the rail when the panel
    // is tall enough, in the header strip when it is not.
    if (! railCaptionBounds.isEmpty())
    {
        g.setColour (colour::textTertiary);
        g.setFont (type::label());
        g.drawText ("PLAYLISTS", railCaptionBounds, juce::Justification::centredLeft, false);
    }
}

juce::String LibraryView::proofLayout() const
{
    const auto rect = [] (const juce::Component& component)
    {
        const auto bounds = component.getBounds();
        return juce::String ("[") + juce::String (bounds.getX()) + ", " + juce::String (bounds.getY())
             + ", " + juce::String (bounds.getWidth()) + ", " + juce::String (bounds.getHeight()) + "]";
    };

    return juce::String ("{\"panel\": ") + rect (*this)
         + ", \"headerLine\": " + rect (titleHeader)
         + ", \"headerFont\": " + juce::String (titleHeader.getFont().getHeight(), 1)
         + ", \"viewport\": " + rect (viewport)
         + ", \"rows\": " + juce::String (rows.size())
         + ", \"rowHeight\": " + juce::String (rowHeight)
         + ", \"genreColumn\": " + (showGenreColumn ? "true" : "false")
         + ", \"rail\": [" + juce::String (railBounds.getX()) + ", " + juce::String (railBounds.getY())
         + ", " + juce::String (railBounds.getWidth()) + ", " + juce::String (railBounds.getHeight()) + "]" 
         + "}";
}

void LibraryView::resized()
{
    // A short panel spends nothing on decoration: the column header and the wider
    // padding go, and the two control rows keep their height, so a panel that is only
    // given room for two rows actually shows two rows.
    const bool compact = getHeight() < 240;

    auto bounds = getLocalBounds().reduced (compact ? metrics::space2 : metrics::space3);

    auto header = bounds.removeFromTop (metrics::libraryHeader);
    importButton.setBounds (header.removeFromLeft (128).withSizeKeepingCentre (128, controlHeight));
    header.removeFromLeft (metrics::space3);
    countLabel.setBounds (header.removeFromLeft (170));
    search.setBounds (header.removeFromRight (juce::jmin (240, header.getWidth())).withSizeKeepingCentre (
                          juce::jmin (240, header.getWidth()), controlHeight));

    // Second header row: crates left, order and filters right.
    auto strip = bounds.removeFromTop (metrics::libraryHeader);
    auto right = strip;

    auto place = [&right] (juce::Component& component, int width)
    {
        component.setBounds (right.removeFromRight (width).withSizeKeepingCentre (width, controlHeight));
        right.removeFromRight (metrics::space2);
    };

    place (bpmBox, metrics::libraryComboWide);
    place (keyBox, metrics::libraryCombo);
    place (directionButton, metrics::libraryChip - 6);
    place (keyChip, metrics::libraryChip);
    place (bpmChip, metrics::libraryChip);
    place (titleChip, metrics::libraryChip);
    place (addedChip, metrics::libraryChip);

    if (filterLabel.isVisible())
    {
        const int width = juce::jmin (250, textWidth (filterLabel.getText()) + metrics::space4);
        place (filterLabel, width);
    }
    else
    {
        filterLabel.setBounds ({});
    }

    bounds.removeFromTop (metrics::space2);

    // The playlists stand as a column down the left, the way the reference lists
    // them, whenever the panel is tall enough to hold them. At the minimum panel
    // height they stay in the header strip so no playlist is ever out of reach.
    railBounds = {};
    const int railNeeded = metrics::libraryRailCaption + 2 * (metrics::libraryRailRow + 2)
                           + controlHeight + metrics::space2;
    const bool verticalRail = ! compact && bounds.getHeight() >= railNeeded;

    railCaptionBounds = {};

    if (verticalRail)
    {
        railBounds = bounds.removeFromLeft (metrics::libraryRail);
        railCaptionBounds = railBounds.withHeight (metrics::libraryRailCaption).reduced (metrics::space2, 0);
        bounds.removeFromLeft (metrics::space3);
        auto rail = railBounds;
        rail.removeFromRight (metrics::space2);
        rail.removeFromTop (metrics::libraryRailCaption);

        auto placeRow = [&rail] (juce::Component& chip)
        {
            if (rail.getHeight() < metrics::libraryRailRow)
            {
                chip.setVisible (false);
                return;
            }

            chip.setVisible (true);
            chip.setBounds (rail.removeFromTop (metrics::libraryRailRow));
            rail.removeFromTop (2);
        };

        placeRow (allChip);

        for (auto* chip : crateChips)
            placeRow (*chip);

        if (rail.getHeight() >= controlHeight)
            newCrateButton.setBounds (rail.removeFromTop (controlHeight).withTrimmedRight (metrics::space2));
        else
            newCrateButton.setBounds ({});
    }
    else
    {
        auto chipArea = strip.removeFromLeft (right.getWidth());
        chipArea.removeFromRight (metrics::space3);

        // The caption the rail would have carried, sat in front of the chips.
        railCaptionBounds = chipArea.removeFromLeft (juce::jmin (70, chipArea.getWidth()));

        auto newArea = chipArea.removeFromRight (metrics::libraryNewCrate);
        newCrateButton.setBounds (newArea.withSizeKeepingCentre (metrics::libraryNewCrate, controlHeight));
        chipArea.removeFromRight (metrics::space1);

        const int chipY = chipArea.getY() + (metrics::libraryHeader - controlHeight) / 2;
        int x = chipArea.getX();

        auto placeChip = [&] (juce::Component& chip, const juce::String& text)
        {
            const int width = juce::jlimit (44, 160, textWidth (text) + metrics::space5);

            if (x + width > chipArea.getRight())
            {
                chip.setVisible (false);
                return;
            }

            chip.setVisible (true);
            chip.setBounds (x, chipY, width, controlHeight);
            x += width + metrics::space1;
        };

        placeChip (allChip, "ALL");

        for (auto* chip : crateChips)
            placeChip (*chip, chip->getButtonText());
    }

    // One decision for the whole table, taken before either the header or the rows are
    // laid out, from the width the rows will have.
    showGenreColumn = fitsWithGenre (juce::jmax (0, bounds.getWidth() - viewport.getScrollBarThickness()),
                                     numberWidth + thumbWidth + metrics::space2);

    // A real header row over the list, sitting on the same column edges the rows
    // use, so the panel reads as a table rather than a list with chips.
    if (! compact)
    {
        auto headerLine = bounds.removeFromTop (16);
        headerLine.removeFromLeft (numberWidth + thumbWidth);
        headerLine.removeFromRight (loadButtonWidth * 3 + metrics::space1 + metrics::space2);

        genreHeader.setVisible (showGenreColumn);

        if (showGenreColumn)
            genreHeader.setBounds (headerLine.removeFromRight (genreWidth));
        labelHeader.setBounds (headerLine.removeFromRight (labelWidth));
        timeHeader.setBounds (headerLine.removeFromRight (durationWidth));
        keyHeader.setBounds (headerLine.removeFromRight (keyWidth));
        bpmHeader.setBounds (headerLine.removeFromRight (bpmWidth));
        artistHeader.setBounds (headerLine.removeFromRight (artistWidth));
        titleHeader.setBounds (headerLine);
    }

    // Whole rows only: a viewport that ends mid-row draws a row sliced in half against
    // the panel's edge, which reads as a clipped list rather than a short one.
    const int rowsThatFit = juce::jmax (0, bounds.getHeight() / rowHeight);
    viewport.setBounds (bounds.withHeight (rowsThatFit * rowHeight));
    listLaneBounds = viewport.getBounds().expanded (metrics::space1, metrics::space1);
    emptyLabel.setBounds (bounds.withSizeKeepingCentre (bounds.getWidth(), 20));

    content.setSize (juce::jmax (0, viewport.getWidth() - viewport.getScrollBarThickness()),
                     juce::jmax (1, rows.size() * rowHeight));

    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * rowHeight, content.getWidth(), rowHeight);

    if (crateNameEditor.isVisible() && renamingCrate >= 0 && renamingCrate < crateChips.size())
        crateNameEditor.setBounds (crateChips[renamingCrate]->getBounds());
}

} // namespace blendy
