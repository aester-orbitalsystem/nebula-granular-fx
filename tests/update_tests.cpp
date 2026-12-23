#include "NebulaEditor.h"
#include "UpdateCheck.h"

#include <doctest.h>

using namespace nebula;

namespace
{
const juce::String alpha3 = R"([ { "tag_name": "v0.1.0-alpha.3", "draft": false } ])";

struct Fake final : UpdateCheck::Source
{
    explicit Fake (juce::String a) : answer (std::move (a)) {}
    juce::String read() override
    {
        ++reads;
        if (waits)
            cancelled.wait (10000);
        return answer;
    }
    void cancel() override { cancelled.signal(); }

    juce::String answer;
    bool waits = false;
    std::atomic<int> reads { 0 };
    juce::WaitableEvent cancelled;
};

// What another thread does takes longer on a busy computer.
template <typename Condition> bool soon (Condition&& isTrue)
{
    for (int i = 0; i < 500; ++i)
    {
        if (isTrue())
            return true;
        juce::Thread::sleep (10);
    }
    return false;
}

struct Check
{
    explicit Check (const juce::String& answer = alpha3, const juce::File& f = {})
        : file (f == juce::File {} ? juce::File::createTempFile (".xml") : f), source (new Fake (answer)),
          check (std::make_unique<UpdateCheck> (file, std::unique_ptr<UpdateCheck::Source> (source), "0.1.0-alpha.2"))
    {
    }
    void look (juce::Time now)
    {
        check->look (now);
        deliver();
    }
    void deliver()   // the answer, as the message loop would
    {
        juce::Thread::sleep (100);
        check->dispatchPendingMessages();
    }

    const juce::File file;
    Fake* source;
    std::unique_ptr<UpdateCheck> check;
};

const juce::Time noon { 2026, 11, 22, 12, 0 };
}

TEST_CASE ("versions are in order: alphas by number, before their release")
{
    const juce::StringArray inOrder { "0.1.0-alpha.2", "0.1.0-alpha.3", "0.1.0-alpha.9", "0.1.0-alpha.10", "0.1.0-beta.1", "0.1.0", "0.1.1", "0.2.0-alpha.1", "0.10.0", "1.0.0" };
    for (int a = 0; a < inOrder.size(); ++a)
        for (int b = 0; b < inOrder.size(); ++b)
        {
            CAPTURE (a);
            CAPTURE (b);
            CHECK (isLaterVersion (inOrder[a], inOrder[b]) == (a > b));
        }
    // A build for tests knows the version it is named after, and hears of the next.
    CHECK_FALSE (isLaterVersion ("0.1.0-alpha.2", "0.1.0-alpha.2-dev"));
    CHECK (isLaterVersion ("0.1.0-alpha.3", "0.1.0-alpha.2-dev"));
    for (const char* odd : { "", "latest", "9", "9.9", "9.9.9.9", "9.9.x", "9.9.9-", "9.9.9-a/../b", "9.9.9-a b" })
        CHECK_FALSE (isLaterVersion (odd, "0.1.0"));
}

TEST_CASE ("the latest release is found among alphas, and nothing in a wrong answer")
{
    CHECK (latestRelease (R"([ {"tag_name":"v0.1.0-alpha.9","prerelease":true}, {"tag_name":"v0.1.0-alpha.10","prerelease":true},
                               {"tag_name":"v0.1.0-alpha.11","draft":true}, {"tag_name":"nightly"}, {}, 3 ])") == "0.1.0-alpha.10");
    for (const char* wrong : { "", "[]", "<html>", "{\"message\":\"API rate limit exceeded\"}", "[{\"tag_name\":" })
        CHECK (latestRelease (wrong).isEmpty());
}

TEST_CASE ("a new version is looked for once after loading, at most once a day for all hosts, and remembered")
{
    using juce::RelativeTime;
    Check c;
    CHECK (c.check->isOn());
    c.look (noon);
    CHECK (soon ([&] { return c.check->newerVersion() == "0.1.0-alpha.3"; }));
    CHECK (c.source->reads == 1);
    c.look (noon + RelativeTime::days (3));   // the same session
    CHECK (c.source->reads == 1);

    Check next { "", c.file };   // another host, or the same one started again
    next.look (noon + RelativeTime::hours (23));
    CHECK (next.source->reads == 0);
    CHECK (next.check->newerVersion() == "0.1.0-alpha.3");
    Check later { "", c.file };
    later.look (noon + RelativeTime::hours (25));
    CHECK (soon ([&] { return later.source->reads == 1; }));
    CHECK (later.check->newerVersion() == "0.1.0-alpha.3");   // a failure forgets nothing
    Check last { alpha3, c.file };
    last.look (noon + RelativeTime::hours (26));              // and waits a day too
    CHECK (last.source->reads == 0);
    c.file.deleteFile();
}

TEST_CASE ("switched off, nothing is asked and nothing is shown, in every host")
{
    Check c;
    c.check->setOn (false);
    c.look (noon);
    CHECK (c.source->reads == 0);
    Check other { alpha3, c.file };
    CHECK_FALSE (other.check->isOn());
    other.check->setOn (true);
    other.look (noon);
    CHECK (soon ([&] { return other.check->newerVersion() == "0.1.0-alpha.3"; }));
    other.check->setOn (false);
    CHECK (other.check->newerVersion().isEmpty());
    c.file.deleteFile();
}

TEST_CASE ("looking never holds up the window, nor the plugin's end")
{
    Check c;
    c.source->waits = true;
    const auto start = juce::Time::getMillisecondCounter();
    c.check->look (noon);
    CHECK (c.check->newerVersion().isEmpty());
    CHECK (juce::Time::getMillisecondCounter() - start < 500);
    juce::Thread::sleep (30);
    c.check.reset();
    CHECK (juce::Time::getMillisecondCounter() - start < 2000);
    c.file.deleteFile();
}

TEST_CASE ("an answer that comes late does not undo a choice made in another host")
{
    Check first;
    first.source->waits = true;
    first.look (noon);
    Check second { alpha3, first.file };
    second.check->setOn (false);
    first.source->cancelled.signal();
    REQUIRE (soon ([&] { first.check->newerVersion(); return first.file.loadFileAsString().contains ("alpha.3"); }));
    CHECK (first.check->newerVersion().isEmpty());
    CHECK_FALSE (Check (alpha3, first.file).check->isOn());
    first.file.deleteFile();
}

TEST_CASE ("the version panel and the logo tell of a new version, once the window shows, and keeps the choice")
{
    Check c;
    NebulaProcessor processor;
    const std::unique_ptr<ui::NebulaEditor> editor { static_cast<ui::NebulaEditor*> (processor.createEditor()) };
    editor->setNebulaMode (ui::NebulaMode::off);
    editor->useUpdates (*c.check);
    juce::StringArray opened;
    const std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& in, const juce::String& id) -> juce::Component*
    {
        if (in.getComponentID() == id)
            return &in;
        for (auto* child : in.getChildren())
            if (auto* found = find (*child, id))
                return found;
        return nullptr;
    };
    auto& panel = dynamic_cast<ui::AboutPanel&> (*find (*editor, "about"));
    auto& notice = dynamic_cast<juce::Button&> (*find (*editor, "new version"));
    auto& versions = dynamic_cast<juce::Button&> (*find (*editor, "look for new versions"));
    panel.browse = [&] (const juce::URL& page) { opened.add (page.toString (true)); };
    auto& logo = dynamic_cast<ui::AboutButton&> (*find (*editor, "about nebula"));
    const auto tick = [&]
    {
        juce::Thread::sleep (30);
        juce::Timer::callPendingTimersSynchronously();
        c.deliver();
    };
    tick();
    CHECK (c.source->reads == 0);   // not before the window shows: hosts also make it to scan plugins
    CHECK_FALSE (notice.isVisible());
    CHECK_FALSE (logo.hasNews());

    editor->addToDesktop (0);
    editor->setVisible (true);
    CHECK (soon ([&] { tick(); return logo.hasNews(); }));
    CHECK (c.source->reads == 1);
    const auto pictureAt = [&] (double seconds)
    {
        logo.twinkle (seconds);
        const auto picture = logo.createComponentSnapshot (logo.getLocalBounds());
        juce::MemoryOutputStream bytes;
        juce::PNGImageFormat().writeImageToStream (picture, bytes);
        return bytes.getMemoryBlock();
    };
    CHECK (pictureAt (0.0) != pictureAt (0.55));
    editor->showAbout (true);
    tick();
    CHECK (c.source->reads == 1);
    CHECK (notice.isVisible());
    CHECK (notice.getButtonText() == "0.1.0-alpha.3 is available");
    notice.onClick();
    CHECK (opened[0] == "https://github.com/aester-orbitalsystem/nebula-granular-fx/releases/tag/v0.1.0-alpha.3");

    versions.setToggleState (false, juce::dontSendNotification);
    versions.onClick();
    CHECK_FALSE (c.check->isOn());
    CHECK_FALSE (notice.isVisible());
    CHECK_FALSE (logo.hasNews());
    CHECK (pictureAt (0.0) == pictureAt (0.55));
    c.file.deleteFile();
}
