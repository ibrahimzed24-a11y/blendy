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
constexpr int loadButtonWidth = 26;
} // namespace

// ---------------------------------------------------------------------------
// One row: number, overview, title, bpm, key, length, load A / load B.
// ---------------------------------------------------------------------------
class LibraryView::Row final : public juce::Component
{
public:
    Row (LibraryView& ownerToUse, int entryIndexToUse, int rowNumberToUse)
        : owner (ownerToUse), entryIndex (entryIndexToUse), rowNumber (rowNumberToUse)
    {
        setInterceptsMouseClicks (true, true);

        for (auto* button : { &loadA, &loadB })
        {
            button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
            button->setColour (juce::TextButton::textColourOffId, colour::textSecondary);
            addAndMakeVisible (*button);
        }

        loadA.onClick = [this] { owner.handleRowClicked (entryIndex, 0); };
        loadB.onClick = [this] { owner.handleRowClicked (entryIndex, 1); };
    }

    void triggerLoad (int deck)
    {
        (deck == 0 ? loadA : loadB).triggerClick();
    }

    void setEntry (const LibraryEntry& entryToUse)
    {
        entry = entryToUse;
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

        if (selected || hover)
        {
            g.setColour (colour::surfaceRaised);
            g.fillRect (bounds);
        }

        if (selected)
        {
            g.setColour (colour::accentDim);
            g.fillRect (getLocalBounds().removeFromLeft (2));
        }

        g.setColour (colour::lineHairline);
        g.fillRect (bounds.removeFromBottom (1));

        auto row = bounds.reduced (0, 0);
        auto number = row.removeFromLeft (numberWidth).reduced (metrics::space3, 0);

        g.setFont (type::numericSm());
        g.setColour (colour::textTertiary);
        g.drawText (juce::String (rowNumber), number, juce::Justification::centredRight, false);

        auto thumb = row.removeFromLeft (thumbWidth).reduced (0, metrics::space2);

        if (! entry.overviewMax.empty())
        {
            g.setColour (colour::waveUnplayed);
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
        row.removeFromRight (loadButtonWidth * 2);
        row.removeFromRight (metrics::space2);

        auto durationArea = row.removeFromRight (durationWidth);
        auto keyArea = row.removeFromRight (keyWidth);
        auto bpmArea = row.removeFromRight (bpmWidth);

        g.setFont (type::numericSm());
        g.setColour (entry.analysed ? colour::textSecondary : colour::textTertiary);
        g.drawText (entry.analysed ? entry.bpmText() : juce::String ("..."), bpmArea,
                    juce::Justification::centredRight, false);
        g.drawText (entry.analysed ? entry.keyText() : juce::String ("--"), keyArea,
                    juce::Justification::centredRight, false);
        g.setColour (colour::textTertiary);
        g.drawText (entry.analysed ? entry.durationText() : juce::String ("--"), durationArea,
                    juce::Justification::centredRight, false);

        auto titleArea = row;

        if (entry.missing)
        {
            g.setColour (colour::stateError);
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
        // The buttons are placed in paint(); resized() keeps them in step with
        // the row width when the window changes size.
        auto row = getLocalBounds().reduced (0, 0);
        row.removeFromLeft (numberWidth + thumbWidth + metrics::space2);
        auto loadBArea = row.removeFromRight (loadButtonWidth);
        auto loadAArea = row.removeFromRight (loadButtonWidth);
        loadA.setBounds (loadAArea.reduced (0, 6));
        loadB.setBounds (loadBArea.reduced (0, 6));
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

    emptyLabel.setFont (type::label());
    emptyLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    emptyLabel.setJustificationType (juce::Justification::centred);
    emptyLabel.setText ("NO TRACKS YET. IMPORT A FOLDER, OR DRAG FILES FROM THE FINDER.",
                        juce::dontSendNotification);
    addChildComponent (emptyLabel);

    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (metrics::space2);
    addAndMakeVisible (viewport);

    rebuildRows();
}

LibraryView::~LibraryView() = default;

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

void LibraryView::handleRowClicked (int index, int deck)
{
    if (onLoadRequested != nullptr)
        onLoadRequested (index, deck);
}

void LibraryView::rebuildRows()
{
    rows.clear();
    visible = model.search (search.getText());

    for (int i = 0; i < visible.size(); ++i)
    {
        const int entryIndex = visible[i];
        auto* row = new Row (*this, entryIndex, i + 1);
        row->setEntry (model.getEntry (entryIndex));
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
    emptyLabel.setVisible (empty && model.getNumEntries() == 0);
    emptyLabel.toFront (false);

    updateCountLabel();
    resized();
}

void LibraryView::refresh()
{
    rebuildRows();
}

void LibraryView::selectRow (int index)
{
    selectedIndex = index;

    for (int i = 0; i < rows.size() && i < visible.size(); ++i)
        rows[i]->setSelected (visible[i] == selectedIndex);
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

    if (query.isNotEmpty())
        text = juce::String (visible.size()) + " OF " + text;

    countLabel.setText (text, juce::dontSendNotification);
}

void LibraryView::tick()
{
    const int analysed = model.countAnalysed();
    const int total = model.getNumEntries();

    if (scanner.isScanning())
    {
        wasScanning = true;
        updateCountLabel();

        // A row that just finished shows its numbers without a rebuild.
        if (analysed != lastAnalysed)
        {
            lastAnalysed = analysed;

            for (int i = 0; i < rows.size() && i < visible.size(); ++i)
                rows[i]->setEntry (model.getEntry (visible[i]));
        }

        return;
    }

    // The scan can finish between two ticks, so the finished state is detected
    // from the model rather than from a transition this timer happened to see.
    if (wasScanning || analysed != lastAnalysed || total != lastTotal)
    {
        const bool finishedScan = wasScanning;
        wasScanning = false;
        lastAnalysed = analysed;
        lastTotal = total;
        rebuildRows();

        if (finishedScan && onScanFinished != nullptr)
            onScanFinished();
    }
}

void LibraryView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds();

    g.setColour (colour::surfacePanel);
    g.fillRoundedRectangle (bounds.toFloat(), metrics::radiusMedium);
    g.setColour (colour::lineHighlight);
    g.fillRect (bounds.toFloat().withHeight (2.0f));
    g.setColour (colour::lineHairline);
    g.drawRoundedRectangle (bounds.toFloat().reduced (0.5f), metrics::radiusMedium, 1.0f);
}

void LibraryView::resized()
{
    auto bounds = getLocalBounds().reduced (metrics::space3);

    auto header = bounds.removeFromTop (metrics::libraryHeader);
    importButton.setBounds (header.removeFromLeft (128).withSizeKeepingCentre (128, 22));
    header.removeFromLeft (metrics::space3);
    countLabel.setBounds (header.removeFromLeft (200));
    search.setBounds (header.removeFromRight (juce::jmin (240, header.getWidth())).withSizeKeepingCentre (
                          juce::jmin (240, header.getWidth()), 22));

    bounds.removeFromTop (metrics::space2);
    viewport.setBounds (bounds);
    emptyLabel.setBounds (bounds.withSizeKeepingCentre (bounds.getWidth(), 20));

    content.setSize (juce::jmax (0, viewport.getWidth() - viewport.getScrollBarThickness()),
                     juce::jmax (1, rows.size() * rowHeight));

    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * rowHeight, content.getWidth(), rowHeight);
}

} // namespace blendy
