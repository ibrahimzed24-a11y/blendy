// The JUCE CMake helpers generate these two symbols into JuceHeader; the plain
// harness target compiles the modules directly, so it defines them here.
namespace juce
{
extern const char* const juce_compilationDate;
extern const char* const juce_compilationTime;

const char* const juce_compilationDate = __DATE__;
const char* const juce_compilationTime = __TIME__;
} // namespace juce
