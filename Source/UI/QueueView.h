#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

#include "Queue/AutoMixQueue.h"

namespace blendy
{

/**
    The queue panel: the run of tracks the app will play, with the rule each
    transition will use and the clash markers from PLAN.md M2.0.

    It draws the plan; it does not decide anything. Every rule lives in
    AutoMixQueue so the harness can test it without a window.
*/
class QueueView final : public juce::Component
{
public:
    explicit QueueView (AutoMixQueue& queueToUse);
    ~QueueView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void refresh();

    std::function<void()> onAdd;         // add the library's selected track
    std::function<void()> onStart;
    std::function<void()> onStop;
    std::function<void()> onMixOut;      // mark the selected row's handover point
    std::function<void(int)> onBeats;    // 4, 8 or 16 beats: the queue's length follows the LENGTH control

    /** Called whenever the rows change, so the panel can be rebuilt. */
    void setRunning (bool running);

    /** Presses START the way a mouse does. */
    void clickStart() { startButton.triggerClick(); }
    void clickBars (int beats)
    {
        (beats == 4 ? bars4 : (beats == 16 ? bars16 : bars8)).triggerClick();
    }

    /** Shows a length chosen elsewhere, without firing the button again. */
    void setLengthDisplay (int beats)
    {
        (beats == 4 ? bars4 : (beats == 16 ? bars16 : bars8)).setToggleState (true, juce::dontSendNotification);
    }

    /** The queue's state line. It is drawn by the panel header, not by this tab, so
        it stays visible whichever tab is open. */
    juce::String headerText() const;

private:
    class Row;

    void rebuildRows();
    void updateControls();

    AutoMixQueue& queue;

    juce::TextButton addButton { "ADD" };
    juce::TextButton removeButton { "REMOVE" };
    juce::TextButton upButton { "UP" };
    juce::TextButton downButton { "DOWN" };
    juce::TextButton clearButton { "CLEAR" };
    juce::TextButton startButton { "START" };
    juce::TextButton mixOutButton { "MIX OUT" };
    juce::TextButton bars4 { "4" }, bars8 { "8" }, bars16 { "16" };
    juce::Label barsLabel { {}, "BARS" };
    juce::Label emptyLabel;

    juce::Viewport viewport;
    juce::Component content;
    juce::OwnedArray<Row> rows;

    bool running = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QueueView)
};

} // namespace blendy
