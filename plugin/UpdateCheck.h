#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>

namespace nebula
{

// Whether the version a is later than b. An alpha comes before its release, alpha.10 after alpha.9, and a build for tests,
// "-dev", counts as the version it is named after. False if either is not a version.
bool isLaterVersion (const juce::String& a, const juce::String& b);

// The latest version in GitHub's list of releases, for example 0.1.0-alpha.3, or nothing.
juce::String latestRelease (const juce::String& json);

// Looks for a newer version on the project's page, and only says so: it downloads and installs nothing. Every window in the
// same host shares one. It asks once after the plugin was loaded, and at most once a day for all hosts together, on a thread of
// its own. It stays silent when that fails. The choice to look, the time and the answer are kept in a file for the user, not in
// projects or presets.
class UpdateCheck final : public juce::ChangeBroadcaster, private juce::Thread
{
public:
    // Where the list comes from.
    struct Source
    {
        virtual ~Source() = default;
        virtual juce::String read() = 0;   // empty if it failed
        virtual void cancel() {}           // from another thread, makes read() return soon
    };

    UpdateCheck();   // GitHub, for this version
    UpdateCheck (const juce::File& settings, std::unique_ptr<Source>, const juce::String& currentVersion);
    ~UpdateCheck() override;

    // On the message thread. A change message follows when an answer has come.
    bool isOn();
    void setOn (bool);
    void look (juce::Time now = juce::Time::getCurrentTime());   // unless it is off, did so already, or any host did in the last 24 hours
    juce::String newerVersion();   // empty if none is known, or if it is off

private:
    void run() override;
    juce::PropertiesFile& settings();
    void keep (const char* key, const juce::var& value);

    const juce::File file;
    const std::unique_ptr<Source> source;
    const juce::String current;
    std::unique_ptr<juce::PropertiesFile> kept;   // opened when first needed
    bool looked = false;
    juce::CriticalSection lock;
    juce::String answer;   // not kept yet

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateCheck)
};

} // namespace nebula
