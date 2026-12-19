#pragma once

#include <juce_core/juce_core.h>

namespace blendy::trail
{

/** The trail: one line per thing the app did, flushed as it goes, so the last
    thing before an exit is on disk even when the exit is a crash.

    A native app that quits under a controller and a folder of real files used to
    leave nothing behind at all, which is why a crash was unexplainable. This
    file is written on the message thread, the loader thread, the library thread
    and the audio thread's failure path, so it takes a lock and never throws. */
void write (const juce::String& line) noexcept;

/** Where the trail lives, so it can be opened by hand after a crash. */
juce::File logFile();

/** A terminate handler and a crash handler: an exit that would otherwise be
    silent writes its own last line and a backtrace. */
void installCrashHandlers();

} // namespace blendy::trail
