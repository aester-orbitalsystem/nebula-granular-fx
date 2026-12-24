#include "Connections.h"
#include "NebulaProcessor.h"
#include "ui/Hints.h"

#include <doctest.h>

// docs/manual/index.html names every setting that a host sees, in data-p attributes. When this fails, run
// tools/manual/settings.py, which writes the list of settings again, and describe what is new in the text.
TEST_CASE ("the manual has every setting")
{
    NebulaProcessor processor;
    const auto page = juce::File { NEBULA_SOURCE_DIR }.getChildFile ("docs/manual/index.html").loadFileAsString();
    REQUIRE (page.isNotEmpty());

    juce::Array<juce::var> settings;
    for (auto* p : processor.getParameters())
    {
        auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p);
        REQUIRE (parameter != nullptr);
        const auto id = parameter->getParameterID();
        CAPTURE (id.toStdString());
        CHECK (page.contains ("data-p=\"" + id + "\""));

        auto* setting = new juce::DynamicObject;
        const auto& range = parameter->getNormalisableRange();
        setting->setProperty ("id", id);
        setting->setProperty ("name", parameter->getName (100));
        setting->setProperty ("unit", parameter->getLabel());
        setting->setProperty ("low", range.start);
        setting->setProperty ("high", range.end);
        setting->setProperty ("start", parameter->convertFrom0to1 (parameter->getDefaultValue()));
        setting->setProperty ("choices", juce::var { parameter->getAllValueStrings() });
        setting->setProperty ("place", parameter->getDefaultValue());
        setting->setProperty ("hint", nebula::ui::hintFor (id));
        juce::StringArray choiceHints;
        for (int i = 0; i < parameter->getAllValueStrings().size(); ++i)
            choiceHints.add (nebula::ui::hintForChoice (id, i));
        setting->setProperty ("choiceHints", juce::var { choiceHints });
        bool canMove = false;
        for (int t = 1; t < static_cast<int> (nebula::numModTargets); ++t)
            canMove = canMove || nebula::parameterOf (static_cast<nebula::ModTarget> (t)) == id;
        setting->setProperty ("lfo", canMove);
        settings.add (setting);
    }
    // Set NEBULA_SETTINGS to a file to write them there, for tools/manual/settings.py.
    if (const auto file = juce::SystemStats::getEnvironmentVariable ("NEBULA_SETTINGS", {}); file.isNotEmpty())
        juce::File { file }.replaceWithText (juce::JSON::toString (juce::var { settings }));
}
