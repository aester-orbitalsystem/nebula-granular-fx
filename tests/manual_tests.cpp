#include "modulation/LfoShapes.h"
#include "Connections.h"
#include "NebulaProcessor.h"
#include "ui/Hints.h"

#include <doctest.h>

// docs/manual/index.html names every setting that a host sees, in data-p attributes. When this fails, give
// the new setting a place in tools/manual/book.py, describe it there, and run that script, which writes the page.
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
    // Set NEBULA_SETTINGS to a file to write them there, for tools/manual/book.py.
    if (const auto file = juce::SystemStats::getEnvironmentVariable ("NEBULA_SETTINGS", {}); file.isNotEmpty())
    {
        // The shapes of the LFOs are drawn from the engine's own values: each one, and three of them bent.
        const auto drawn = [] (nebula::LfoParams lfo, double cycles)
        {
            juce::Array<juce::var> values;
            for (int i = 0; i <= 240; ++i)
                values.add (std::round (1000.0 * nebula::lfoValue (lfo, 0, cycles * i / 240.0)) / 1000.0);
            return juce::var { values };
        };
        nebula::prepareLfoShapes();
        juce::Array<juce::var> shapes;
        for (int i = 0; i < nebula::numLfoShapes; ++i)
            shapes.add (drawn ({ .shape = static_cast<nebula::LfoShape> (i) }, i < nebula::firstLivingShape ? 1.0 : 6.0));

        auto* bent = new juce::DynamicObject;
        bent->setProperty ("leanLow", drawn ({ .shape = nebula::LfoShape::sine, .lean = -0.7f }, 2.0));
        bent->setProperty ("leanHigh", drawn ({ .shape = nebula::LfoShape::sine, .lean = 0.7f }, 2.0));
        bent->setProperty ("smoothLow", drawn ({ .shape = nebula::LfoShape::stairs }, 2.0));
        bent->setProperty ("smoothHigh", drawn ({ .shape = nebula::LfoShape::stairs, .smooth = 0.8f }, 2.0));
        bent->setProperty ("wildLow", drawn ({ .shape = nebula::LfoShape::floating, .wild = 0.1f }, 6.0));
        bent->setProperty ("wildHigh", drawn ({ .shape = nebula::LfoShape::floating, .wild = 1.0f }, 6.0));

        auto* all = new juce::DynamicObject;
        all->setProperty ("settings", juce::var { settings });
        all->setProperty ("shapes", juce::var { shapes });
        all->setProperty ("bent", juce::var { bent });
        juce::File { file }.replaceWithText (juce::JSON::toString (juce::var { all }));
    }
}
