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
#include "core/monique_core_Processor.h"
#include "ui/monique_ui_ENVPopup.h"
#include "ui/monique_ui_GlobalSettings.h"
#include "ui/monique_ui_MFOPopup.h"
#include "ui/monique_ui_MainWindow.h"
#include "ui/monique_ui_Morph.h"

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter();

namespace
{
// the editor can't open without a screen, see issue 153
bool has_display()
{
    return juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr;
}

struct Editor
{
    std::unique_ptr<juce::AudioProcessor> plugin{createPluginFilter()};
    MoniqueSynthData *data = dynamic_cast<MoniqueAudioProcessor &>(*plugin).synth_data;
    std::unique_ptr<juce::AudioProcessorEditor> editor{plugin->createEditorIfNeeded()};
    Monique_Ui_Mainwindow &window = dynamic_cast<Monique_Ui_Mainwindow &>(*editor);

    ~Editor()
    {
        plugin->editorBeingDeleted(editor.get());
        editor = nullptr;
    }

    void click(const juce::String &tooltip_start)
    {
        for (auto *child : window.getChildren())
        {
            auto *button = dynamic_cast<juce::Button *>(child);
            if (button && button->getTooltip().startsWith(tooltip_start))
            {
                window.buttonClicked(button);
                return;
            }
        }
        FAIL("no button for " << tooltip_start);
    }

    void open_env_popup()
    {
        data->midi_env_popup.set_value(1);
        window.open_env_or_lfo_popup_by_midi(&data->midi_env_popup);
    }
    void open_mfo_popup()
    {
        data->midi_lfo_popup.set_value(1);
        window.open_env_or_lfo_popup_by_midi(&data->midi_lfo_popup);
    }
};

const juce::String morph = "Open/Close the morph editor.";
const juce::String setup = "Open/Close the setup.";
} // namespace

// address sanitizer is what catches a popup touching a closed panel
TEST_CASE("Popups can outlive the panels they watch", "[editor]")
{
    if (!has_display())
    {
        WARN("no display, so not tested");
        return;
    }

    Editor e;

    SECTION("envelope popup over the morph editor")
    {
        e.click(morph);
        REQUIRE(e.window.editor_morph);
        e.open_env_popup();
        REQUIRE(e.window.env_popup);
        e.click(morph);
        REQUIRE_FALSE(e.window.editor_morph);
        e.window.open_env_popup(nullptr, nullptr, nullptr, nullptr, false);
        REQUIRE_FALSE(e.window.env_popup);
    }
    SECTION("envelope popup over the setup")
    {
        e.click(setup);
        REQUIRE(e.window.editor_global_settings);
        e.open_env_popup();
        REQUIRE(e.window.env_popup);
        e.click(setup);
        REQUIRE_FALSE(e.window.editor_global_settings);
        e.window.open_env_popup(nullptr, nullptr, nullptr, nullptr, false);
        REQUIRE_FALSE(e.window.env_popup);
    }
    SECTION("lfo popup over the setup")
    {
        e.click(setup);
        REQUIRE(e.window.editor_global_settings);
        e.open_mfo_popup();
        REQUIRE(e.window.mfo_popup);
        e.click(setup);
        REQUIRE_FALSE(e.window.editor_global_settings);
        e.window.open_mfo_popup(nullptr, nullptr, nullptr, COLOUR_THEMES::DUMMY_THEME);
        REQUIRE_FALSE(e.window.mfo_popup);
    }
    SECTION("popups still open when the editor closes")
    {
        e.click(morph);
        e.open_env_popup();
        e.open_mfo_popup();
        e.click(morph);
        REQUIRE(e.window.env_popup);
        REQUIRE(e.window.mfo_popup);
    }
}
