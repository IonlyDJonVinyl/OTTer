#include "ReleaseCheck.h"

#include <juce_events/juce_events.h>

#include <array>
#include <atomic>
#include <cstring>
#include <optional>
#include <regex>
#include <string>
#include <system_error>
#include <thread>

namespace otter
{
namespace
{
using State = ReleaseCheck::State;
using Result = ReleaseCheck::Result;

constexpr auto apiUrl = "https://api.github.com/repos/IonlyDJonVinyl/OTTer/releases/latest";
constexpr auto releaseBase = "https://github.com/IonlyDJonVinyl/OTTer/releases/tag/";
constexpr int requestTimeoutMs = 3000;
constexpr double responseDeadlineMs = 6000.0;
constexpr int maxResponseBytes = 256 * 1024;
constexpr int maxTagLength = 128;
const Result unavailable { State::unavailable, {}, {} };

struct Version
{
    std::array<std::string, 3> core;
    bool prerelease;
};

std::optional<Version> parseVersion (const juce::String& text)
{
    if (text.isEmpty() || text.getNumBytesAsUTF8() > maxTagLength)
        return {};

    static const std::regex syntax (
        R"(v?(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?)");
    const auto tag = text.toStdString();
    std::smatch match;
    if (! std::regex_match (tag, match, syntax))
        return {};

    for (const auto& identifier : juce::StringArray::fromTokens (juce::String (match[4].str()), ".", ""))
        if (identifier.length() > 1 && identifier.startsWithChar ('0')
            && identifier.containsOnly ("0123456789"))
            return {};

    return Version { { match[1].str(), match[2].str(), match[3].str() }, match[4].matched };
}

bool isNewer (const Version& release, const Version& installed)
{
    for (size_t i = 0; i < release.core.size(); ++i)
    {
        const auto& left = release.core[i];
        const auto& right = installed.core[i];
        if (left.size() != right.size())
            return left.size() > right.size();
        if (left != right)
            return left > right;
    }

    return installed.prerelease;
}

struct Cache
{
    juce::CriticalSection lock;
    Result result;
    bool notificationClaimed = false;
};

Cache& cache()
{
    static Cache shared;
    return shared;
}

class Worker final : private juce::DeletedAtShutdown
{
public:
    static void request (bool manual)
    {
        auto& shared = cache();
        const juce::ScopedLock lock (shared.lock);
        if (shared.result.state == State::checking || (! manual && shared.result.state != State::idle))
            return;

        if (instance == nullptr)
            instance = new Worker;

        shared.result = { State::checking, {}, {} };
        if (! instance->start())
        {
            shared.result = unavailable;
            return;
        }

        instance->work.signal();
    }

private:
    Worker() = default;

    bool start()
    {
        if (thread.joinable())
            return true;

        try
        {
            thread = std::thread ([this] { run(); });
            return true;
        }
        catch (const std::system_error&)
        {
            return false;
        }
    }

    ~Worker() override
    {
        // JUCE calls this on shutdown before the host can unload the module.
        // The worker observes the exit request between bounded blocking I/O calls.
        stopping.store (true);
        work.signal();
        if (thread.joinable())
            thread.join();
        instance = nullptr;

        auto& shared = cache();
        const juce::ScopedLock lock (shared.lock);
        if (shared.result.state == State::checking)
            shared.result = unavailable;
    }

    void run()
    {
        while (! stopping.load())
        {
            work.wait();
            if (stopping.load())
                break;

            auto result = unavailable;
            try
            {
                result = fetch();
            }
            catch (const std::exception&)
            {
                // A failed check is recoverable on the next manual attempt.
            }

            auto& shared = cache();
            const juce::ScopedLock lock (shared.lock);
            shared.result = std::move (result);
        }
    }

    Result fetch() const
    {
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + responseDeadlineMs;
        const auto cancelledOrExpired = [this, deadline]
        {
            return stopping.load() || juce::Time::getMillisecondCounterHiRes() >= deadline;
        };

        juce::WebInputStream stream (juce::URL (apiUrl), false);
        stream.withConnectionTimeout (requestTimeoutMs)
              .withNumRedirectsToFollow (0)
              .withExtraHeaders ("Accept: application/vnd.github+json\r\n"
                                 "X-GitHub-Api-Version: 2022-11-28\r\n"
                                 "User-Agent: OTTer-Release-Check\r\n");

        if (! stream.connect (nullptr) || cancelledOrExpired())
            return unavailable;

        const auto statusCode = stream.getStatusCode();
        if (statusCode != 200)
            return ReleaseCheck::parseResponse (statusCode, {});

        const auto contentLength = stream.getTotalLength();
        if (contentLength > maxResponseBytes)
            return unavailable;

        juce::MemoryBlock body;
        char buffer[4096];
        while (! stream.isExhausted())
        {
            if (cancelledOrExpired())
                return unavailable;

            const auto remaining = maxResponseBytes - static_cast<int> (body.getSize());
            const auto count = stream.read (buffer, juce::jmin (static_cast<int> (sizeof buffer), remaining + 1));
            if (count < 0 || count > remaining)
                return unavailable;
            if (count == 0)
                break;
            if (std::memchr (buffer, 0, static_cast<size_t> (count)) != nullptr)
                return unavailable;

            body.append (buffer, static_cast<size_t> (count));
        }

        if (cancelledOrExpired() || stream.isError() || body.isEmpty()
            || (contentLength >= 0 && static_cast<juce::int64> (body.getSize()) != contentLength))
            return unavailable;

        return ReleaseCheck::parseResponse (statusCode, juce::String::fromUTF8 (
            static_cast<const char*> (body.getData()), static_cast<int> (body.getSize())));
    }

    inline static Worker* instance = nullptr;
    std::atomic<bool> stopping { false };
    juce::WaitableEvent work;
    std::thread thread;
};
}

void ReleaseCheck::checkOnce()
{
    JUCE_ASSERT_MESSAGE_THREAD
    Worker::request (false);
}

void ReleaseCheck::recheck()
{
    JUCE_ASSERT_MESSAGE_THREAD
    Worker::request (true);
}

ReleaseCheck::Result ReleaseCheck::getResult()
{
    JUCE_ASSERT_MESSAGE_THREAD
    auto& shared = cache();
    const juce::ScopedLock lock (shared.lock);
    return shared.result;
}

bool ReleaseCheck::claimNotification()
{
    JUCE_ASSERT_MESSAGE_THREAD
    auto& shared = cache();
    const juce::ScopedLock lock (shared.lock);
    if (shared.result.state != State::updateAvailable || shared.notificationClaimed)
        return false;

    shared.notificationClaimed = true;
    return true;
}

ReleaseCheck::Result ReleaseCheck::parseResponse (int statusCode, const juce::String& body)
{
    if (statusCode == 404)
        return { State::noPublicRelease, {}, {} };
    if (statusCode != 200 || body.getNumBytesAsUTF8() > maxResponseBytes)
        return unavailable;

    juce::var parsed;
    if (juce::JSON::parse (body, parsed).failed() || ! parsed.isObject())
        return unavailable;

    const auto draft = parsed.getProperty ("draft", {});
    const auto prerelease = parsed.getProperty ("prerelease", {});
    const auto tag = parsed.getProperty ("tag_name", {});
    if (! draft.isBool() || ! prerelease.isBool() || ! tag.isString())
        return unavailable;
    if (static_cast<bool> (draft) || static_cast<bool> (prerelease))
        return { State::noPublicRelease, {}, {} };

    const auto tagText = tag.toString();
    const auto version = parseVersion (tagText);
    if (! version)
        return unavailable;
    if (version->prerelease)
        return { State::noPublicRelease, {}, {} };

    const auto installed = parseVersion (OTTER_VERSION);
    if (! installed)
        return unavailable;

    const auto display = juce::String (version->core[0] + "." + version->core[1] + "." + version->core[2]);
    if (! isNewer (*version, *installed))
        return { State::upToDate, display, {} };

    return { State::updateAvailable, display, releaseBase + juce::URL::addEscapeChars (tagText, false) };
}
}
