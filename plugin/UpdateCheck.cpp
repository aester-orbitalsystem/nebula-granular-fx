#include "UpdateCheck.h"

#include "About.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>

namespace nebula
{

namespace
{
const char* const onKey = "lookForNewVersions";
const char* const timeKey = "lastLook";
const char* const versionKey = "latestVersion";
const char* const hostsLock = "Nebula new version";

struct Version
{
    std::array<int, 3> number {};
    juce::StringArray stage;   // "alpha", "3"; empty for a release

    static std::optional<Version> from (juce::String text)
    {
        text = text.trim();
        if (text.startsWithIgnoreCase ("v"))
            text = text.substring (1);
        if (text.endsWith ("-dev"))
            text = text.dropLastCharacters (4);
        if (text.length() > 40)
            return {};
        Version v;
        const auto parts = juce::StringArray::fromTokens (text.upToFirstOccurrenceOf ("-", false, false), ".", "");
        if (parts.size() != 3)
            return {};
        for (int i = 0; i < 3; ++i)
        {
            if (! isNumber (parts[i]))
                return {};
            v.number[static_cast<std::size_t> (i)] = parts[i].getIntValue();
        }
        if (text.containsChar ('-'))
        {
            v.stage = juce::StringArray::fromTokens (text.fromFirstOccurrenceOf ("-", false, false), ".", "");
            if (v.stage.isEmpty())
                return {};
            for (const auto& word : v.stage)
                if (word.isEmpty() || ! word.containsOnly ("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-"))
                    return {};
        }
        return v;
    }

    static bool isNumber (const juce::String& s) { return s.isNotEmpty() && s.length() < 9 && s.containsOnly ("0123456789"); }

    bool isLaterThan (const Version& other) const
    {
        if (number != other.number)
            return number > other.number;
        if (stage.isEmpty() || other.stage.isEmpty())
            return stage.isEmpty() && ! other.stage.isEmpty();
        for (int i = 0; i < juce::jmin (stage.size(), other.stage.size()); ++i)
        {
            const auto &mine = stage[i], &its = other.stage[i];
            if (mine == its)
                continue;
            if (isNumber (mine) && isNumber (its))
                return mine.getIntValue() > its.getIntValue();
            return isNumber (its) || (! isNumber (mine) && mine.compare (its) > 0);
        }
        return stage.size() > other.stage.size();
    }
};

// The request carries no more than any visit to a page: no version, no setup, no cookie.
class GitHub final : public UpdateCheck::Source
{
public:
    juce::String read() override
    {
       #if JUCE_LINUX
        // JUCE would crash without it.
        juce::DynamicLibrary curl;
        const char* const names[] { "libcurl.so", "libcurl.so.4", "libcurl.so.3", "libcurl-gnutls.so.4", "libcurl-gnutls.so.3" };   // JUCE's own list
        if (std::none_of (std::begin (names), std::end (names), [&] (const char* name) { return curl.open (name); }))
            return {};
       #endif
        {
            const juce::ScopedLock l (lock);
            if (cancelled)
                return {};
            stream = std::make_unique<juce::WebInputStream> (releasesList(), false);
            stream->withConnectionTimeout (5000);
            stream->withNumRedirectsToFollow (0);   // JUCE would also follow one to a page without encryption
        }
        juce::MemoryBlock list;
        if (stream->connect (nullptr) && stream->getStatusCode() == 200)
            stream->readIntoMemoryBlock (list, 512 * 1024);
        const juce::ScopedLock l (lock);
        stream.reset();
        return list.toString();
    }

    void cancel() override
    {
        const juce::ScopedLock l (lock);
        cancelled = true;
        if (stream != nullptr)
            stream->cancel();
    }

private:
    juce::CriticalSection lock;
    std::unique_ptr<juce::WebInputStream> stream;
    bool cancelled = false;
};
}

bool isLaterVersion (const juce::String& a, const juce::String& b)
{
    const auto first = Version::from (a), second = Version::from (b);
    return first.has_value() && second.has_value() && first->isLaterThan (*second);
}

juce::String latestRelease (const juce::String& json)
{
    juce::String latest;
    const auto list = juce::JSON::parse (json);
    if (const auto* releases = list.getArray())
        for (const auto& release : *releases)
        {
            const auto tag = release.getProperty ("tag_name", {}).toString().trim();
            const auto version = tag.startsWithIgnoreCase ("v") ? tag.substring (1) : tag;
            if (! static_cast<bool> (release.getProperty ("draft", false)) && Version::from (version).has_value()
                && (latest.isEmpty() || isLaterVersion (version, latest)))
                latest = version;
        }
    return latest;
}

UpdateCheck::UpdateCheck()
    : UpdateCheck (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("ORBITAL SYSTEM/Nebula/settings.xml"),
                   std::make_unique<GitHub>(), pluginVersion())
{
}

UpdateCheck::UpdateCheck (const juce::File& f, std::unique_ptr<Source> s, const juce::String& currentVersion)
    : Thread ("Nebula new version"), file (f), source (std::move (s)), current (currentVersion)
{
}

UpdateCheck::~UpdateCheck()
{
    source->cancel();
    stopThread (-1);   // its code goes away with the plugin
}

juce::PropertiesFile& UpdateCheck::settings()
{
    if (kept == nullptr)
    {
        juce::PropertiesFile::Options options;
        options.millisecondsBeforeSaving = 0;
        options.storageFormat = juce::PropertiesFile::storeAsXML;
        kept = std::make_unique<juce::PropertiesFile> (file, options);
    }
    return *kept;
}

bool UpdateCheck::isOn() { return settings().getBoolValue (onKey, true); }
void UpdateCheck::setOn (bool on) { keep (onKey, on); }

// Saving writes the whole file, so what another host has changed since is read first.
void UpdateCheck::keep (const char* key, const juce::var& value)
{
    juce::InterProcessLock hosts { hostsLock };
    const juce::InterProcessLock::ScopedLockType l (hosts);
    settings().reload();
    settings().setValue (key, value);
}

void UpdateCheck::look (juce::Time now)
{
    if (looked)
        return;
    juce::InterProcessLock hosts { hostsLock };
    const juce::InterProcessLock::ScopedLockType l (hosts);
    settings().reload();   // another host may have changed it
    if (! isOn())
        return;
    looked = true;
    const auto time = now.toMilliseconds();
    const auto last = settings().getValue (timeKey).getLargeIntValue();
    if (last <= time && time - last < juce::RelativeTime::days (1).inMilliseconds())
        return;
    settings().setValue (timeKey, juce::String (time));   // before the answer, so that a failure waits a day too
    startThread (Priority::background);
}

juce::String UpdateCheck::newerVersion()
{
    juce::String found;
    {
        const juce::ScopedLock l (lock);
        found = std::exchange (answer, {});
    }
    if (found.isNotEmpty())
        keep (versionKey, found);
    const auto latest = settings().getValue (versionKey);
    return isOn() && isLaterVersion (latest, current) ? latest : juce::String {};
}

void UpdateCheck::run()
{
    const auto latest = latestRelease (source->read());
    if (latest.isEmpty() || threadShouldExit())
        return;
    {
        const juce::ScopedLock l (lock);
        answer = latest;
    }
    sendChangeMessage();
}

} // namespace nebula
