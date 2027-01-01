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

#include <cstdlib>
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

juce::Rectangle<int> painted_area(juce::Component &component)
{
    const auto image = component.createComponentSnapshot(component.getLocalBounds(), false, 1.f);
    juce::RectangleList<int> painted;
    for (int y = 0; y < image.getHeight(); ++y)
    {
        for (int x = 0; x < image.getWidth(); ++x)
        {
            if (image.getPixelAt(x, y).getAlpha() > 0)
            {
                painted.addWithoutMerging({x, y, 1, 1});
            }
        }
    }
    return painted.getBounds();
}
} // namespace

// address sanitizer is what catches a popup touching a closed panel
TEST_CASE("Popups can outlive the panels they watch", "[editor]")
{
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

// linux ci has no display, so this covers both cases
TEST_CASE("Editor opens with or without a display", "[editor]")
{
    Editor e;
    REQUIRE(e.window.getWidth() > 0);
    REQUIRE(e.window.getHeight() > 0);

    auto &look = juce::LookAndFeel::getDefaultLookAndFeel();
    REQUIRE(look.getAlertWindowButtonHeight() > 0);
    REQUIRE(look.getAlertWindowMessageFont().getHeight() > 0);
    REQUIRE(look.getAlertWindowFont().getHeight() > 0);

    if (!juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const float scale = e.data->ui_scale_factor.get_value();
        REQUIRE(e.window.getWidth() == int(e.window.original_w * scale));
        REQUIRE(e.window.getHeight() == int(e.window.original_h * scale));
        REQUIRE(look.getAlertWindowButtonHeight() == 30);
    }
}

// juce's standalone draws its settings with monique's look and feel
TEST_CASE("Audio settings can be read", "[editor]")
{
    Editor e;
    SECTION("check boxes show their names")
    {
        juce::ToggleButton button;
        button.setSize(300, 22);
        const auto unnamed = painted_area(button);
        REQUIRE(std::abs(unnamed.getCentreX() - 150) < 3);

        button.setButtonText("MIDI KEYBOARD");
        const auto named = painted_area(button);
        REQUIRE(named.getX() < 10);
        REQUIRE(named.getWidth() > 80);
    }
    SECTION("names of tall lists are a normal size")
    {
        juce::AudioDeviceManager manager;
        juce::AudioDeviceSelectorComponent settings(manager, 0, 0, 0, 2, true, true, true, false);
        settings.setSize(500, 550);
        juce::Label label({}, "Active MIDI inputs:");
        settings.addAndMakeVisible(label);
        label.setBounds(0, 0, 150, 140);
        const auto text = painted_area(label);
        REQUIRE(text.getHeight() > 5);
        REQUIRE(text.getHeight() < 20);
    }
}
