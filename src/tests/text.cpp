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

#include <array>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>
#include <vector>

#include "core/monique_core_Datastructures.h"
#include "core/monique_core_Processor.h"
#include "ui/monique_ui_MainWindow.h"
#include "ui/monique_ui_ModulationSlider.h"

#include "parameter_text.h"

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter();

namespace
{
constexpr std::array<float, 5> positions{0.f, 0.25f, 0.5f, 0.75f, 1.f};

struct Plugin
{
    std::unique_ptr<juce::AudioProcessor> plugin{createPluginFilter()};
    MoniqueAudioProcessor &processor = dynamic_cast<MoniqueAudioProcessor &>(*plugin);
    MoniqueSynthData *data = processor.synth_data;

    struct Slot
    {
        Parameter *param;
        bool is_modulation;
        juce::HostedAudioProcessorParameter *host;

        float natural() const
        {
            return is_modulation ? param->get_modulation_amount() : param->get_value();
        }
    };
    std::vector<Slot> slots;
    std::vector<float> before;

    Plugin()
    {
        plugin->setPlayConfigDetails(0, 2, 48000, 512);
        plugin->prepareToPlay(48000, 512);
        int position = 0;
        const auto add = [&](Parameter *param, bool modulation) {
            slots.push_back({param, modulation,
                             dynamic_cast<juce::HostedAudioProcessorParameter *>(
                                 plugin->getParameters()[position++])});
        };
        for (auto *param : data->get_atomateable_parameters())
        {
            add(param, false);
            if (has_modulation(param))
            {
                add(param, true);
            }
        }
        REQUIRE(position == plugin->getParameters().size());
        for (const auto &slot : slots)
        {
            before.push_back(slot.host->getValue());
        }
    }
    // the next plugin loads the global settings this one saves
    ~Plugin()
    {
        for (size_t i = 0; i < before.size(); ++i)
        {
            slots[i].host->setValue(before[i]);
        }
    }
};

struct Editor : Plugin
{
    std::unique_ptr<juce::AudioProcessorEditor> editor{plugin->createEditorIfNeeded()};
    std::map<std::pair<const Parameter *, bool>, Monique_Ui_DualSlider *> sliders;

    Editor()
    {
        for (auto *child : editor->getChildren())
        {
            if (auto *slider = dynamic_cast<Monique_Ui_DualSlider *>(child))
            {
                auto *front = slider->get_front_parameter();
                sliders[{front, false}] = slider;
                if (auto *back = slider->get_back_parameter())
                {
                    sliders[{back, false}] = slider;
                }
                else if (has_modulation(front))
                {
                    sliders[{front, true}] = slider;
                }
            }
        }
    }
    ~Editor()
    {
        plugin->editorBeingDeleted(editor.get());
        editor = nullptr;
    }

    // what the slider shows on top while it moves
    juce::String slider_text(const Slot &slot)
    {
        const auto found = sliders.find({slot.param, slot.is_modulation});
        if (found == sliders.end())
        {
            return {};
        }
        auto *slider = found->second;
        const bool is_back = slot.is_modulation || slot.param != slider->get_front_parameter();
        const auto *config = slider->_config;
        if (config->show_slider_value_on_top_on_change() ==
                ModulationSliderConfigBase::DEFAULT_SHOW_SLIDER_VAL_ON_CHANGE &&
            !config->get_is_linear())
        {
            return juce::String(auto_round(slot.natural() * 100)) + (is_back ? "%" : "");
        }
        slider->set_shift_view_mode(is_back);
        const auto text =
            config->get_center_value() + juce::String(config->get_center_suffix().text);
        slider->set_shift_view_mode(false);
        return text;
    }
};

bool print_golden() { return std::getenv("MONIQUE_PRINT_GOLDEN") != nullptr; }
} // namespace

// MONIQUE_PRINT_GOLDEN=1 prints the table for parameter_text.h
TEST_CASE("Parameters keep their mapping and text", "[parameters][golden]")
{
    Editor e;
    if (!print_golden())
    {
        REQUIRE(e.slots.size() == std::size(expected_parameter_text));
    }

    for (size_t i = 0; i < e.slots.size(); ++i)
    {
        const auto &slot = e.slots[i];
        auto *host = slot.host;
        const float before = host->getValue();

        std::array<float, 5> values;
        std::array<juce::String, 5> host_text, slider_text;
        for (size_t p = 0; p < positions.size(); ++p)
        {
            host->setValue(positions[p]);
            values[p] = slot.natural();
            host_text[p] = host->getText(positions[p], 128);
            slider_text[p] = e.slider_text(slot);
        }
        host->setValue(before);

        if (print_golden())
        {
            const auto quoted = [](const std::array<juce::String, 5> &texts) {
                juce::StringArray all;
                for (const auto &text : texts)
                {
                    all.add(text.replace("\\", "\\\\").quoted());
                }
                return all.joinIntoString(", ");
            };
            std::printf("    {\"%s\", %.9g, %d, {%.9g, %.9g, %.9g, %.9g, %.9g}, {%s}, {%s}},\n",
                        host->getParameterID().toRawUTF8(), host->getDefaultValue(),
                        host->getNumSteps(), values[0], values[1], values[2], values[3], values[4],
                        quoted(host_text).toRawUTF8(), quoted(slider_text).toRawUTF8());
            continue;
        }

        const auto &expected = expected_parameter_text[i];
        INFO("parameter " << i << " " << expected.id);
        REQUIRE(host->getParameterID() == expected.id);
        REQUIRE(host->getDefaultValue() == Approx(expected.default_position).margin(1e-6));
        REQUIRE(host->getNumSteps() == expected.steps);
        for (size_t p = 0; p < positions.size(); ++p)
        {
            INFO("at " << positions[p]);
            REQUIRE(values[p] == Approx(expected.values[p]).margin(1e-5));
            CHECK(host_text[p] == expected.host_text[p]);
            CHECK(slider_text[p] == expected.slider_text[p]);
        }
    }
}

TEST_CASE("Whole numbers survive a trip through the host", "[parameters]")
{
    Plugin p;
    for (const auto &slot : p.slots)
    {
        const auto &info = slot.param->get_info();
        if (info.type != IS_INT)
        {
            continue;
        }
        for (float value = info.min_value; value <= info.max_value; ++value)
        {
            // what we report, and what a host works out from the step count
            slot.param->set_value(value);
            const float reported = slot.host->getValue();
            const float worked_out = (value - info.min_value) / float(slot.host->getNumSteps());
            for (const float position : {reported, worked_out})
            {
                slot.host->setValue(position);
                INFO(slot.host->getParameterID() << " " << value << " at " << position);
                CHECK(slot.param->get_value() == value);
            }
        }
    }
}

TEST_CASE("Every host parameter has metadata", "[parameters][text]")
{
    Plugin p;
    for (const auto &slot : p.slots)
    {
        INFO(slot.host->getParameterID());
        CHECK(slot.param->pmd != nullptr);
        // clap never shows a label, so a unit there would be lost
        CHECK(slot.host->getLabel().isEmpty());
        for (const float position : positions)
        {
            CHECK(slot.host->getText(position, 128).isNotEmpty());
        }
    }
}

TEST_CASE("Typing the text shown gives the same value back", "[parameters][text]")
{
    Plugin p;
    for (const auto &slot : p.slots)
    {
        const bool whole = !slot.is_modulation && slot.param->get_info().type != IS_FLOAT;
        for (int i = 0; i <= 200; ++i)
        {
            slot.host->setValue(i / 200.f);
            const float value = slot.natural();
            const auto text = slot.host->getText(slot.host->getValue(), 128);
            const float typed = slot.host->getValueForText(text);
            slot.host->setValue(typed);
            INFO(slot.host->getParameterID() << " " << value << " shows " << text);
            CHECK(slot.host->getText(typed, 128) == text);
            CHECK(typed == Approx(i / 200.f).margin(whole ? 1 : 0.0015));
            // several popup slots are closed
            if (whole && text != "Closed")
            {
                CHECK(slot.natural() == value);
            }
        }
    }
}

TEST_CASE("Typing past the end of a range stops at the end", "[parameters][text]")
{
    Plugin p;
    for (const auto &slot : p.slots)
    {
        auto *host = slot.host;
        INFO(host->getParameterID());
        host->setValue(0.5f);
        const float before = host->getValue();
        CHECK(host->getValueForText("nonsense") == before);
        CHECK(host->getValueForText("") == before);

        // a list of names has no end to stop at
        const auto last = host->getText(1, 128);
        const bool is_number = slot.is_modulation || slot.param->get_info().type == IS_FLOAT ||
                               last.contains("semitones") || last.contains("octaves") ||
                               last.contains("ms");
        if (is_number)
        {
            CHECK(host->getValueForText("99999999") == 1.f);
            CHECK(host->getValueForText("-99999999") == 0.f);
        }
    }
}

TEST_CASE("Hosts can type the ways people write values", "[parameters][text]")
{
    Plugin p;
    const auto type = [&](const char *id, const char *text) {
        for (const auto &slot : p.slots)
        {
            if (slot.host->getParameterID() == id)
            {
                slot.host->setValue(slot.host->getValueForText(text));
                return slot.natural();
            }
        }
        FAIL("no parameter " << id);
        return 0.f;
    };
    CHECK(type("FLT_0_cutoff", "35") == 0);
    CHECK(type("FLT_0_cutoff", "2653.3Hz") == Approx(0.5).margin(1e-4));
    CHECK(type("ENV_100_decay", "off") == 0);
    CHECK(type("ENV_100_retrigger", "OFF") == 1);
    CHECK(type("ENV_100_attack", "596.9 ms") == Approx(0.5).margin(1e-4));
    CHECK(type("FLT_0_pan", "c") == 0);
    CHECK(type("FLT_0_pan", "-50") == -0.5f);
    CHECK(type("LFO_0_speed", "1/2") == 8);
    CHECK(type("ARP_2_tune_0", "+7") == 7);
    CHECK(type("ARP_2_speed_multi", "x13") == 12);
    CHECK(type("ARP_2_speed_multi", "x16") == 15);
    CHECK(type("OSC_0_wave", "saw") == 1);
    CHECK(type("OSC_1_sync", "0") == 0);
    CHECK(type("OSC_1_sync", "on") == 1);
    // saved as hold, so active is zero
    CHECK(type("FLT_0_input_hold_0", "On") == 0);
    CHECK(type("FLT_0_input_hold_0", "0") == 1);
    CHECK(type("FLT_0_cutoff_mod", "25") == 0.25f);
}
