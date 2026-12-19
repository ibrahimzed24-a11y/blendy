#include "Diagnostics/TrailLog.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <mutex>

namespace blendy::trail
{

namespace
{
std::mutex& trailLock()
{
    static std::mutex lock;
    return lock;
}

FILE*& trailStream()
{
    static FILE* stream = nullptr;
    return stream;
}

constexpr long long maxBytes = 2 * 1024 * 1024;

juce::File logPath()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);

   #if JUCE_MAC
    dir = dir.getChildFile ("Logs");
   #endif

    return dir.getChildFile ("Blendy").getChildFile ("trail.log");
}

void rotateIfHuge()
{
    const auto path = logPath();

    if (path.getSize() < maxBytes)
        return;

    auto previous = path.getSiblingFile ("trail.1.log");
    previous.deleteFile();
    path.moveFileTo (previous);
}

FILE* openStream()
{
    auto& stream = trailStream();

    if (stream != nullptr)
        return stream;

    const auto path = logPath();
    path.getParentDirectory().createDirectory();
    rotateIfHuge();

    stream = std::fopen (path.getFullPathName().toRawUTF8(), "a");

    return stream;
}

/** The crash path cannot wait for a lock: if the crashed thread already held it,
    a blocking lock would hang the handler and lose the line. */
void writeUnlocked (const char* text)
{
    auto* stream = openStream();

    if (stream == nullptr)
        return;

    std::fputs (text, stream);
    std::fputc ('\n', stream);
    std::fflush (stream);
}
} // namespace

juce::File logFile()
{
    return logPath();
}

void write (const juce::String& line) noexcept
{
    try
    {
        std::unique_lock<std::mutex> guard (trailLock(), std::defer_lock);

        if (! guard.try_lock())
            return;

        auto* stream = openStream();

        if (stream == nullptr)
            return;

        const auto stamp = juce::Time::getCurrentTime().toString (false, true, true, true);
        const auto text = stamp + "  " + line + "\n";

        std::fwrite (text.toRawUTF8(), 1, static_cast<size_t> (text.getNumBytesAsUTF8()), stream);
        std::fflush (stream);
    }
    catch (...)
    {
    }
}

void installCrashHandlers()
{
    juce::SystemStats::setApplicationCrashHandler ([] (void*)
    {
        // A fixed line first, because the backtrace below can itself fail.
        writeUnlocked ("CRASH  the process was killed by a signal");

        try
        {
            const auto backtrace = "CRASH  " + juce::SystemStats::getStackBacktrace();
            writeUnlocked (backtrace.toRawUTF8());
        }
        catch (...)
        {
        }
    });

    std::set_terminate ([]
    {
        // An exception nobody caught: without this the process exits with no word.
        writeUnlocked ("TERMINATE  an exception reached the top of a thread");

        try
        {
            const auto backtrace = "TERMINATE  " + juce::SystemStats::getStackBacktrace();
            writeUnlocked (backtrace.toRawUTF8());
        }
        catch (...)
        {
        }

        std::abort();
    });

    write ("TRAIL  installed crash handlers");
}

} // namespace blendy::trail
