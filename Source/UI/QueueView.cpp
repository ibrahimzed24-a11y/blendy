#include "UI/QueueView.h"

#include "UI/Tokens.h"

namespace blendy
{

using namespace tokens;

namespace
{
constexpr int rowHeight = metrics::libraryRow;
constexpr int positionWidth = 34;
constexpr int bpmWidth = 60;
constexpr int keyWidth = 96;
constexpr int ruleWidth = 152;

juce::String clockText (double seconds)
{
    const int total = juce::jmax (0, juce::roundToInt (seconds));
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}
} // namespace

// ---------------------------------------------------------------------------
// One queue row
// ---------------------------------------------------------------------------
class QueueView::Row final : public juce::Component
{
public:
    Row (int indexToUse, const QueueTrack& trackToUse, const MixPlan& planToUse, int stateToUse,
         bool isLastRow)
        : index (indexToUse), track (trackToUse), plan (planToUse), state (stateToUse), last (isLastRow)
    {
        setInterceptsMouseClicks (false, false);
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds();

        if (state == 1)          // playing
        {
            g.setColour (colour::surfaceRaised);
            g.fillRect (bounds);
        }

        g.setColour (colour::lineHairline);
        g.fillRect (bounds.removeFromBottom (1));

        auto row = bounds;
        auto position = row.removeFromLeft (positionWidth).reduced (metrics::space3, 0);

        g.setFont (type::numericSm());
        g.setColour (state == 1 ? colour::accentSignal : (state == 2 ? colour::textPrimary : colour::textTertiary));
        g.drawText (juce::String (index + 1), position, juce::Justification::centredRight, false);

        auto ruleArea = row.removeFromRight (ruleWidth);
        auto keyArea = row.removeFromRight (keyWidth);
        auto bpmArea = row.removeFromRight (bpmWidth);

        g.setFont (type::numericSm());
        g.setColour (colour::textSecondary);
        g.drawText (track.bpm > 0.0 ? juce::String (track.bpm, 1) : juce::String ("--"), bpmArea,
                    juce::Justification::centredRight, false);

        g.setColour (track.key.isValid() ? colour::textSecondary : colour::textTertiary);
        g.drawText (track.key.isValid() ? track.key.name() + "  " + track.key.camelot() : juce::String ("--"),
                    keyArea, juce::Justification::centredRight, false);

        // The rule this row will use, and any clash it carries. The last track has
        // no transition after it, so it says so rather than reporting a clash with
        // a track that does not exist.
        juce::String rule;

        if (last)
            rule = "LAST";
        else if (plan.usesCueMarker)
        {
            // The length is the LENGTH setting; the marker is printed beside it as
            // information, so the row never implies the marker sets the length.
            rule = juce::String (plan.lengthSeconds, 1) + " S  MARK "
                   + clockText (track.cueMarkerSeconds);
        }
        else
            rule = juce::String (plan.lengthSeconds, 1) + " S";

        if (! last && plan.tempo == TempoVerdict::outsideWindow)
            rule << "  TEMPO!";

        if (! last && plan.key == KeyVerdict::clash)
            rule << "  KEY!";

        g.setColour (last ? colour::textTertiary
                          : (plan.canAutoMix ? colour::textTertiary : colour::stateWarn));
        g.drawText (rule, ruleArea, juce::Justification::centredRight, false);

        auto titleArea = row.reduced (metrics::space2, 0);
        g.setColour (state == 1 ? colour::accentSignal : (state == 3 ? colour::textTertiary : colour::textPrimary));
        g.setFont (type::body());
        g.drawText (track.title, titleArea, juce::Justification::centredLeft, true);

        if (state == 2)
        {
            g.setFont (type::label());
            g.setColour (colour::textSecondary);
            g.drawText ("NEXT", titleArea.removeFromRight (44), juce::Justification::centredRight, false);
        }
    }

private:
    int index = 0;
    QueueTrack track;
    MixPlan plan;
    int state = 0;   // 0 idle, 1 playing, 2 next, 3 played
    bool last = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Row)
};

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------
QueueView::QueueView (AutoMixQueue& queueToUse) : queue (queueToUse)
{
    for (auto* button : { &addButton, &removeButton, &upButton, &downButton, &clearButton, &mixOutButton })
    {
        button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        addAndMakeVisible (*button);
    }

    addButton.onClick = [this] { if (onAdd != nullptr) onAdd(); };

    removeButton.onClick = [this]
    {
        queue.removeTrack (queue.getCurrentIndex() >= 0 ? queue.getCurrentIndex() : 0);
        refresh();
    };

    upButton.onClick = [this]
    {
        const int index = queue.getCurrentIndex();
        queue.moveTrack (index, index - 1);
        queue.setCurrentIndex (index - 1);
        refresh();
    };

    downButton.onClick = [this]
    {
        const int index = queue.getCurrentIndex();
        queue.moveTrack (index, index + 1);
        queue.setCurrentIndex (index + 1);
        refresh();
    };

    clearButton.onClick = [this]
    {
        queue.clear();
        refresh();
    };

    mixOutButton.onClick = [this] { if (onMixOut != nullptr) onMixOut(); };

    startButton.setClickingTogglesState (true);
    startButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    startButton.setColour (juce::TextButton::buttonOnColourId, colour::accentDim);
    startButton.onClick = [this]
    {
        const bool shouldRun = startButton.getToggleState();

        if (shouldRun && onStart != nullptr)
            onStart();
        else if (! shouldRun && onStop != nullptr)
            onStop();
    };
    addAndMakeVisible (startButton);

    int bars = 4;
    for (auto* button : { &bars4, &bars8, &bars16 })
    {
        const int thisBars = bars;
        button->setClickingTogglesState (true);
        button->setRadioGroupId (9100);
        button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        button->onClick = [this, thisBars, button]
        {
            if (! button->getToggleState())
                return;

            if (onBeats != nullptr)
                onBeats (thisBars);
            else
                queue.setTransitionBeats (thisBars);

            refresh();
        };
        addAndMakeVisible (*button);
        bars *= 2;
    }

    bars8.setToggleState (true, juce::dontSendNotification);

    for (auto* label : { &barsLabel })
    {
        label->setFont (type::label());
        label->setColour (juce::Label::textColourId, colour::textSecondary);
        addAndMakeVisible (*label);
    }

    barsLabel.setText ("BARS", juce::dontSendNotification);

    emptyLabel.setFont (type::label());
    emptyLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    emptyLabel.setJustificationType (juce::Justification::centred);
    emptyLabel.setText ("QUEUE IS EMPTY. SELECT A TRACK IN THE LIBRARY AND PRESS ADD.",
                        juce::dontSendNotification);
    addChildComponent (emptyLabel);

    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (metrics::space2);
    addAndMakeVisible (viewport);

    refresh();
}

QueueView::~QueueView() = default;

void QueueView::setRunning (bool isRunning)
{
    running = isRunning;
    startButton.setToggleState (running, juce::dontSendNotification);
    startButton.setButtonText (running ? "STOP" : "START");
    refresh();
}

juce::String QueueView::headerText() const
{
    if (queue.isEmpty())
        return "QUEUE EMPTY";

    const auto plan = queue.planFor (juce::jmax (0, queue.getCurrentIndex()));

    juce::String text = juce::String (queue.getNumTracks())
                        + (queue.getNumTracks() == 1 ? " TRACK" : " TRACKS");

    if (queue.getCurrentIndex() >= 0 && queue.getCurrentIndex() < queue.getNumTracks() - 1)
        text << "  NEXT: " << juce::String (plan.lengthSeconds, 1) << " S  "
             << AutoMixQueue::keyVerdictName (plan.key);

    return text;
}

void QueueView::rebuildRows()
{
    rows.clear();

    for (int i = 0; i < queue.getNumTracks(); ++i)
    {
        const auto plan = queue.planFor (i);
        const int state = i == queue.getCurrentIndex() ? 1
                          : (i == queue.getCurrentIndex() + 1 ? 2
                                                              : (i < queue.getCurrentIndex() ? 3 : 0));

        auto* row = new Row (i, queue.getTrack (i), plan, state, i == queue.getNumTracks() - 1);
        rows.add (row);
        content.addAndMakeVisible (row);
    }

    emptyLabel.setVisible (queue.isEmpty());
    emptyLabel.toFront (false);

    updateControls();
    resized();
}

void QueueView::updateControls()
{
    const int count = queue.getNumTracks();
    const int index = queue.getCurrentIndex();

    removeButton.setEnabled (count > 0);
    upButton.setEnabled (count > 0 && index > 0);
    downButton.setEnabled (count > 0 && index >= 0 && index < count - 1);
    clearButton.setEnabled (count > 0);
    startButton.setEnabled (count > 1);

    const bool marked = index >= 0 && index < count && queue.planFor (index).usesCueMarker;
    mixOutButton.setColour (juce::TextButton::buttonColourId, marked ? colour::accentDim : colour::surfaceRaised);
}

void QueueView::refresh()
{
    rebuildRows();
    repaint();
}

void QueueView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds();

    g.setColour (colour::surfacePanel);
    g.fillRoundedRectangle (bounds.toFloat(), metrics::radiusMedium);
    g.setColour (colour::lineHighlight);
    g.fillRect (bounds.toFloat().withHeight (2.0f));
    g.setColour (colour::lineHairline);
    g.drawRoundedRectangle (bounds.toFloat().reduced (0.5f), metrics::radiusMedium, 1.0f);
}

void QueueView::resized()
{
    auto bounds = getLocalBounds().reduced (metrics::space3);

    auto header = bounds.removeFromTop (metrics::libraryHeader);
    addButton.setBounds (header.removeFromLeft (56).withSizeKeepingCentre (56, 22));
    header.removeFromLeft (metrics::space1);
    removeButton.setBounds (header.removeFromLeft (72).withSizeKeepingCentre (72, 22));
    header.removeFromLeft (metrics::space1);
    upButton.setBounds (header.removeFromLeft (44).withSizeKeepingCentre (44, 22));
    header.removeFromLeft (metrics::space1);
    downButton.setBounds (header.removeFromLeft (52).withSizeKeepingCentre (52, 22));
    header.removeFromLeft (metrics::space1);
    clearButton.setBounds (header.removeFromLeft (56).withSizeKeepingCentre (56, 22));
    header.removeFromLeft (metrics::space2);
    mixOutButton.setBounds (header.removeFromLeft (78).withSizeKeepingCentre (78, 22));
    header.removeFromLeft (metrics::space3);
    startButton.setBounds (header.removeFromLeft (72).withSizeKeepingCentre (72, 22));

    auto barsArea = header.removeFromRight (120);
    startButton.toFront (false);
    barsLabel.setBounds (barsArea.removeFromLeft (36));

    for (auto* button : { &bars4, &bars8, &bars16 })
        button->setBounds (barsArea.removeFromLeft (26).withSizeKeepingCentre (26, 22));



    bounds.removeFromTop (metrics::space2);
    viewport.setBounds (bounds);
    emptyLabel.setBounds (bounds.withSizeKeepingCentre (bounds.getWidth(), 20));

    content.setSize (juce::jmax (0, viewport.getWidth() - viewport.getScrollBarThickness()),
                     juce::jmax (1, rows.size() * rowHeight));

    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * rowHeight, content.getWidth(), rowHeight);
}

} // namespace blendy
