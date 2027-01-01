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
#include "ui/monique_ui_GlobalSettings.h"
#include "ui/monique_ui_MainWindow.h"

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter();

#if !JUCE_WINDOWS // windows can't move its known folders to a scratch home

#if JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
#else
namespace juce::detail
{
bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages);
}
#endif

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

// the mac trash is always the real one
struct ScratchTrash
{
    bool (*const original)(const juce::File &) = monique_paths::move_to_trash;
    static juce::File folder() { return home().getChildFile("Trash"); }

    ScratchTrash()
    {
        folder().createDirectory();
        monique_paths::move_to_trash = [](const juce::File &file) {
            return file.moveFileTo(folder().getChildFile(file.getFileName()));
        };
    }
    ~ScratchTrash()
    {
        monique_paths::move_to_trash = original;
        folder().deleteRecursively();
    }
};

// juce can't make an alert without one
bool has_display()
{
    return juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr;
}

struct MoniqueWithEditor : Monique
{
    std::unique_ptr<juce::AudioProcessorEditor> editor{plugin->createEditorIfNeeded()};
    Monique_Ui_Mainwindow &window = dynamic_cast<Monique_Ui_Mainwindow &>(*editor);

    ~MoniqueWithEditor() { close(); }
    void close()
    {
        if (editor)
        {
            plugin->editorBeingDeleted(editor.get());
            editor = nullptr;
        }
        run_messages();
    }

    // each round lets a message post one more
    static void run_messages()
    {
        for (int round = 0; round < 8; ++round)
        {
            auto done = std::make_shared<bool>(false);
            juce::MessageManager::callAsync([done] { *done = true; });
            const auto end = juce::Time::getMillisecondCounter() + 10000;
            while (!*done)
            {
                REQUIRE(juce::Time::getMillisecondCounter() < end);
#if JUCE_MAC
                CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);
#else
                if (!juce::detail::dispatchNextMessageOnSystemQueue(true))
                {
                    juce::Thread::sleep(1);
                }
#endif
            }
        }
    }

    static void click(juce::Component &parent, const juce::String &tooltip_start)
    {
        for (auto *child : parent.getChildren())
        {
            auto *button = dynamic_cast<juce::Button *>(child);
            if (button && button->getTooltip().startsWith(tooltip_start))
            {
                button->triggerClick();
                run_messages();
                return;
            }
        }
        FAIL("no button for " << tooltip_start);
    }
    void click_delete_program()
    {
        // the button is off until the editor sees a program
        window.refresh();
        click(window, "Delete the selected program.");
    }
    void click_delete_theme()
    {
        click(window, "Open/Close the setup.");
        REQUIRE(window.editor_global_settings);
        click(*window.editor_global_settings, "Delete selected theme.");
    }

    juce::AlertWindow *question()
    {
        for (auto *child : window.getChildren())
        {
            if (auto *alert = dynamic_cast<juce::AlertWindow *>(child))
            {
                return alert;
            }
        }
        return nullptr;
    }
    void answer(const juce::String &button)
    {
        REQUIRE(question());
        question()->triggerButtonClick(button);
        run_messages();
    }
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

TEST_CASE("A name in use never overwrites the other sound", "[paths]")
{
    CleanUserFolder clean;
    Monique monique;
    const auto bank = monique_paths::user_folder().getChildFile("Patches/A");
    const auto other = bank.getChildFile("OTHER.mlprog");

    monique.select("BASS 1");
    REQUIRE(monique.data->create_new("OTHER"));
    const auto before = other.loadFileAsString();
    REQUIRE(before.isNotEmpty());

    SECTION("when renaming")
    {
        REQUIRE(monique.data->create_new("MINE"));
        REQUIRE(monique.data->rename("OTHER"));
        REQUIRE_FALSE(bank.getChildFile("MINE.mlprog").exists());
    }
    SECTION("when creating") { REQUIRE(monique.data->create_new("OTHER")); }

    REQUIRE(monique.data->get_current_program_name_abs() == "OTHER - 1");
    REQUIRE(monique.data->alternative_program_name == "OTHER - 1");

    monique.data->volume.set_value(0.123f);
    REQUIRE(monique.data->replace());
    REQUIRE(other.loadFileAsString() == before);
    REQUIRE(bank.getChildFile("OTHER - 1.mlprog").loadFileAsString() != before);
}

TEST_CASE("Restoring state only keeps the sound it came from selected", "[paths][state]")
{
    CleanUserFolder clean;
    Monique monique;
    const auto save_state = [&monique] {
        juce::MemoryBlock state;
        monique.plugin->getStateInformation(state);
        return state;
    };
    const auto restore = [&monique](const juce::MemoryBlock &state) {
        monique.plugin->setStateInformation(state.getData(), (int)state.getSize());
    };
    const auto load = [&monique](int bank, const juce::String &name) {
        monique.data->set_current_bank(bank);
        monique.data->set_current_program(monique.data->get_programms(bank).indexOf(name));
        REQUIRE(monique.data->get_current_program_name_abs() == name);
        REQUIRE(monique.data->load());
    };

    SECTION("another sound")
    {
        load(0, "BASS 1");
        const auto state = save_state();
        load(0, "TOM");
        REQUIRE(monique.data->replace());
        const auto file = monique_paths::user_folder().getChildFile("Patches/A/TOM.mlprog");
        const auto before = file.loadFileAsString();
        REQUIRE(before.isNotEmpty());

        restore(state);
        REQUIRE(monique.data->get_current_program() == -1);
        REQUIRE(monique.plugin->getCurrentProgram() == -1);
        REQUIRE(monique.data->alternative_program_name == "0RIGINAL WAS: BASS 1");
        REQUIRE_FALSE(monique.data->replace());
        REQUIRE(file.loadFileAsString() == before);
    }
    SECTION("the same name in another bank")
    {
        load(0, "BASS 1");
        const auto state = save_state();
        monique.data->set_current_bank(1);
        REQUIRE(monique.data->create_new("BASS 1"));
        REQUIRE(monique.data->get_current_program_name_abs() == "BASS 1");

        restore(state);
        REQUIRE(monique.data->get_current_program() == -1);
    }
    SECTION("a state with no sound selected")
    {
        const auto state = save_state();
        load(0, "BASS 1");
        restore(state);
        REQUIRE(monique.data->get_current_program() == -1);
    }
    SECTION("the same sound, edited")
    {
        load(0, "BASS 1");
        monique.data->volume.set_value(0.123f);
        const auto state = save_state();
        monique.data->volume.set_value(0.5f);

        restore(state);
        REQUIRE(monique.data->get_current_program_name_abs() == "BASS 1");
        REQUIRE(monique.data->volume.get_value() == Approx(0.123f).margin(1e-3));
        REQUIRE(monique.data->replace());

        // again, now that the name says it was restored
        restore(save_state());
        REQUIRE(monique.data->get_current_program_name_abs() == "BASS 1");
    }
    SECTION("data that is not a state")
    {
        load(0, "BASS 1");
        restore(juce::MemoryBlock("nonsense", 8));
        REQUIRE(monique.data->get_current_program_name_abs() == "BASS 1");
    }
}

TEST_CASE("Deleted files go to the trash", "[paths][delete]")
{
    CleanUserFolder clean;
    ScratchTrash trash;
    Monique monique;

    monique.select("BASS 1");
    REQUIRE_FALSE(monique.data->remove("A", "BASS 1"));
    REQUIRE(monique.data->create_new("MINE"));
    REQUIRE(monique.data->remove("A", "MINE"));
    REQUIRE(trash.folder().getChildFile("MINE.mlprog").existsAsFile());
    REQUIRE(monique.data->get_current_program() == -1);
    REQUIRE(monique.count_programs() == 104 + 39);

    const juce::String factory_theme = monique.data->get_themes()[0];
    REQUIRE_FALSE(monique.data->remove_theme(factory_theme));
    REQUIRE(monique.data->create_new_theme("MINE"));
    REQUIRE(monique.data->remove_theme("MINE"));
    REQUIRE(trash.folder().getChildFile("MINE.mcol").existsAsFile());
    REQUIRE(monique.data->get_themes().size() == 17);
}

TEST_CASE("Deleting a program", "[paths][delete]")
{
    if (!has_display())
    {
        WARN("no display, so no questions");
        return;
    }
    CleanUserFolder clean;
    ScratchTrash trash;
    const auto user_bank = monique_paths::user_folder().getChildFile("Patches/A");
    const auto trashed = trash.folder().getChildFile("MINE.mlprog");
    MoniqueWithEditor monique;

    SECTION("asks first")
    {
        monique.select("BASS 1");
        REQUIRE(monique.data->create_new("MINE"));

        monique.click_delete_program();
        monique.answer("NO");
        REQUIRE_FALSE(monique.question());
        REQUIRE(user_bank.getChildFile("MINE.mlprog").existsAsFile());
        REQUIRE(monique.data->get_current_program_name_abs() == "MINE");

        monique.click_delete_program();
        REQUIRE(user_bank.getChildFile("MINE.mlprog").existsAsFile());
        monique.answer("YES");
        REQUIRE_FALSE(monique.question());
        REQUIRE_FALSE(user_bank.getChildFile("MINE.mlprog").exists());
        REQUIRE(trashed.existsAsFile());
        REQUIRE(monique.count_programs() == 104 + 39);
        REQUIRE(monique.data->get_current_program() == -1);
        REQUIRE(monique.data->alternative_program_name == "REMOVED: MINE");
    }
    SECTION("deletes what it asked about")
    {
        monique.select("BASS 1");
        REQUIRE(monique.data->create_new("MINE"));
        monique.click_delete_program();
        // sorts after the deleted one, so its index moves
        monique.select("TOM");
        const juce::String selected = monique.data->get_current_program_name_abs();
        const int index = monique.data->get_current_program();
        monique.answer("YES");
        REQUIRE(trashed.existsAsFile());
        REQUIRE(monique.data->get_current_program_name_abs() == selected);
        REQUIRE(monique.data->get_current_program() == index - 1);
    }
    SECTION("brings back the factory program it was hiding")
    {
        monique.select("BASS 1");
        REQUIRE(monique.data->replace());
        monique.click_delete_program();
        REQUIRE(monique.question());
        monique.answer("YES");
        REQUIRE_FALSE(user_bank.getChildFile("BASS 1.mlprog").exists());
        REQUIRE(monique.data->get_programms(0).contains("BASS 1"));
    }
    SECTION("leaves factory programs alone")
    {
        monique.select("BASS 1");
        monique.click_delete_program();
        monique.answer("OK");
        REQUIRE_FALSE(monique.question());
        REQUIRE(monique.count_programs() == 104 + 39);
        REQUIRE(monique.data->get_current_program_name_abs() == "BASS 1");
        REQUIRE(count_files(trash.folder(), "*") == 0);
    }
    SECTION("does nothing with no program selected")
    {
        REQUIRE(monique.data->get_current_program() == -1);
        monique.click_delete_program();
        REQUIRE_FALSE(monique.question());
    }
    SECTION("says so when the trash fails")
    {
        monique.select("BASS 1");
        REQUIRE(monique.data->create_new("MINE"));
        monique_paths::move_to_trash = [](const juce::File &) { return false; };
        monique.click_delete_program();
        monique.answer("YES");
        monique.answer("OK");
        REQUIRE(user_bank.getChildFile("MINE.mlprog").existsAsFile());
        REQUIRE(monique.data->get_current_program_name_abs() == "MINE");
    }
    SECTION("is cancelled by closing the editor")
    {
        monique.select("BASS 1");
        REQUIRE(monique.data->create_new("MINE"));
        monique.click_delete_program();
        const juce::Component::SafePointer<juce::Component> question{monique.question()};
        REQUIRE(question);
        monique.close();
        REQUIRE_FALSE(question);
        REQUIRE(user_bank.getChildFile("MINE.mlprog").existsAsFile());
    }
}

TEST_CASE("Deleting a theme", "[paths][delete]")
{
    if (!has_display())
    {
        WARN("no display, so no questions");
        return;
    }
    CleanUserFolder clean;
    ScratchTrash trash;
    const auto user_themes = monique_paths::user_folder().getChildFile("Themes");
    MoniqueWithEditor monique;

    SECTION("of the user's own")
    {
        REQUIRE(monique.data->create_new_theme("MINE"));
        monique.click_delete_theme();
        REQUIRE(user_themes.getChildFile("MINE.mcol").existsAsFile());
        monique.answer("YES");
        REQUIRE_FALSE(user_themes.getChildFile("MINE.mcol").exists());
        REQUIRE(trash.folder().getChildFile("MINE.mcol").existsAsFile());
        REQUIRE(monique.data->get_themes().size() == 17);
    }
    SECTION("that hides a factory theme")
    {
        const juce::String name = monique.data->get_themes()[0];
        REQUIRE(monique.data->load_theme(name));
        auto &colour = dynamic_cast<UiLookAndFeel &>(juce::LookAndFeel::getDefaultLookAndFeel())
                           .colours.get_theme(COLOUR_THEMES::BG_THEME)
                           .area_colour;
        const auto factory_colour = colour;
        colour = factory_colour.contrasting();
        REQUIRE(monique.data->replace_theme(name));
        monique.click_delete_theme();
        monique.answer("YES");
        REQUIRE_FALSE(user_themes.getChildFile(name + ".mcol").exists());
        REQUIRE(monique.data->get_current_theme() == name);
        REQUIRE(colour == factory_colour);
    }
    SECTION("from the factory is refused")
    {
        const juce::String name = monique.data->get_themes()[0];
        REQUIRE(monique.data->load_theme(name));
        monique.click_delete_theme();
        monique.answer("OK");
        REQUIRE(monique.data->get_themes().size() == 17);
        REQUIRE(count_files(trash.folder(), "*") == 0);
    }
}

#endif
