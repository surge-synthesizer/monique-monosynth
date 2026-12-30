/*
** Monique is Free and Open Source Software
**
** Monique is made available under the Gnu General Public License, v3.0
** https://www.gnu.org/licenses/gpl-3.0.en.html; The authors of the code
** reserve the right to re-license their contributions under the MIT license in the
** future at the discretion of the project maintainers.
**
** Copyright 2016-2022 by various individuals as described by the git transaction log
**
** All source at: https://github.com/surge-synthesizer/monique-monosynth.git
**
** Monique was a commercial product from 2016-2021, with copyright and ownership
** in that period held by Thomas Arndt at Monoplugs. Thomas made Monique
** open source in December 2021.
*/

#include <catch2/catch2.hpp>

#include <memory>

#include "core/monique_core_Datastructures.h"
#include "core/monique_core_Paths.h"
#include "core/monique_core_Processor.h"

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter();

#if !JUCE_WINDOWS // windows can't move its known folders to a scratch home

namespace
{
const juce::String our_folder = "Surge Synth Team/Monique";

juce::File home() { return juce::File(juce::SystemStats::getEnvironmentVariable("HOME", {})); }

struct Monique
{
    std::unique_ptr<juce::AudioProcessor> plugin{createPluginFilter()};
    MoniqueSynthData *data = dynamic_cast<MoniqueAudioProcessor &>(*plugin).synth_data;

    int count_programs() const { return plugin->getNumPrograms(); }
    void select(const juce::String &name)
    {
        data->set_current_bank(0);
        data->set_current_program(data->get_programms(0).indexOf(name));
    }
};

void delete_user_folder()
{
    const auto folder = monique_paths::user_folder();
    // never the real one
    if (folder.isAChildOf(home()) &&
        home().isAChildOf(juce::File::getSpecialLocation(juce::File::tempDirectory)))
    {
        folder.deleteRecursively();
    }
}

struct CleanUserFolder
{
    CleanUserFolder()
    {
        delete_user_folder();
        REQUIRE_FALSE(monique_paths::user_folder().exists());
    }
    ~CleanUserFolder() { delete_user_folder(); }
};

int count_files(const juce::File &folder, const juce::String &pattern)
{
    return folder.getNumberOfChildFiles(juce::File::findFiles, pattern);
}
} // namespace

TEST_CASE("Files live in the Surge Synth Team folders", "[paths]")
{
    CleanUserFolder clean;
#if JUCE_MAC
    REQUIRE(monique_paths::user_folder() == home().getChildFile("Music/" + our_folder));
    REQUIRE(monique_paths::factory_folder() ==
            home().getChildFile("Library/Application Support/" + our_folder));
#else
    REQUIRE(monique_paths::user_folder() == home().getChildFile("Documents/" + our_folder));
    REQUIRE(monique_paths::factory_folder() == home().getChildFile(".local/share/" + our_folder));
#endif

    {
        Monique monique;
    }
    REQUIRE(monique_paths::user_folder().getChildFile("session.mcfg").existsAsFile());
    REQUIRE(monique_paths::user_folder().getChildFile("patch.midi").existsAsFile());
    REQUIRE(home().findChildFiles(juce::File::findDirectories, true, "Monoplugs").isEmpty());
}

TEST_CASE("The installer carries every factory sound and theme", "[paths]")
{
    CleanUserFolder clean;
    const auto assets = juce::File(MONIQUE_INSTALLER_ASSETS).getChildFile(our_folder);
    REQUIRE(count_files(assets.getChildFile("Patches/A"), "*.mlprog") == 104);
    REQUIRE(count_files(assets.getChildFile("Patches/B"), "*.mlprog") == 39);
    REQUIRE(count_files(assets.getChildFile("Themes"), "*.mcol") == 17);

    Monique monique;
    REQUIRE(monique.count_programs() == 104 + 39);
    REQUIRE(monique.data->get_themes().size() == 17);
}

TEST_CASE("A leftover user level factory folder is ignored", "[paths]")
{
    const auto local = monique_paths::factory_folder();
    const auto patches = local.getChildFile("Patches");
    const auto aside = local.getChildFile("Aside");
    REQUIRE(patches.moveFileTo(aside));
    const auto without = monique_paths::factory_folder();
    REQUIRE(aside.moveFileTo(patches));

    REQUIRE(without != local);
    REQUIRE(without.getFullPathName().endsWith(our_folder));
}

TEST_CASE("Saving over a factory sound keeps the factory file", "[paths]")
{
    CleanUserFolder clean;
    const juce::String path = "Patches/A/BASS 1.mlprog";
    const auto factory_file = monique_paths::factory_folder().getChildFile(path);
    const auto user_file = monique_paths::user_folder().getChildFile(path);
    const auto before = factory_file.loadFileAsString();
    REQUIRE(before.isNotEmpty());

    {
        Monique monique;
        monique.select("BASS 1");
        REQUIRE(monique.data->load());
        REQUIRE(monique_paths::find_file(path) == factory_file);

        monique.data->volume.set_value(0.123f);
        REQUIRE(monique.data->replace());
    }

    REQUIRE(factory_file.loadFileAsString() == before);
    REQUIRE(user_file.existsAsFile());
    REQUIRE(monique_paths::find_file(path) == user_file);

    Monique monique;
    REQUIRE(monique.count_programs() == 104 + 39);
    monique.select("BASS 1");
    REQUIRE(monique.data->load());
    REQUIRE(monique.data->volume.get_value() == Approx(0.123f).margin(1e-3));
}

TEST_CASE("Renaming a factory sound makes a user copy", "[paths]")
{
    CleanUserFolder clean;
    Monique monique;
    const auto user_bank = monique_paths::user_folder().getChildFile("Patches/A");

    monique.select("BASS 1");
    REQUIRE(monique.data->rename("MINE"));
    REQUIRE(monique_paths::factory_folder().getChildFile("Patches/A/BASS 1.mlprog").existsAsFile());
    REQUIRE(user_bank.getChildFile("MINE.mlprog").existsAsFile());
    REQUIRE(monique.count_programs() == 104 + 39 + 1);

    REQUIRE(monique.data->rename("MINE TOO"));
    REQUIRE_FALSE(user_bank.getChildFile("MINE.mlprog").existsAsFile());
    REQUIRE(user_bank.getChildFile("MINE TOO.mlprog").existsAsFile());
    REQUIRE(monique.count_programs() == 104 + 39 + 1);
}

#endif
