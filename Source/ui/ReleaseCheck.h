#pragma once

#include <juce_core/juce_core.h>

namespace otter
{
class ReleaseCheck final
{
public:
    enum class State { idle, checking, upToDate, updateAvailable, noPublicRelease, unavailable };

    struct Result
    {
        State state = State::idle;
        juce::String version;
        juce::String releaseUrl;
    };

    // Call these from the message thread. The result is shared by all editors.
    static void checkOnce();
    static void recheck();
    static Result getResult();
    static bool claimNotification();

    static Result parseResponse (int statusCode, const juce::String& body);
};
}
