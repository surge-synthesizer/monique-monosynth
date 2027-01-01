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

#include <atomic>
#include <memory>
#include <thread>

#include "core/monique_core_Datastructures.h"
#include "core/monique_core_Processor.h"
#include "core/monique_core_Synth.h"
#include "ui/monique_ui_ENVPopup.h"
#include "ui/monique_ui_MFOPopup.h"
#include "ui/monique_ui_MainWindow.h"
#include "ui/monique_ui_MidiLearnPopup.h"

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter();

namespace
{
constexpr double sample_rate = 48000;
constexpr int block_size = 256;

struct StoppedPlayHead : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm(120.0);
        info.setTimeSignature(TimeSignature{4, 4});
        info.setTimeInSamples(0);
        info.setPpqPosition(0.0);
        return info;
    }
};

struct Learning
{
    StoppedPlayHead play_head;
    std::unique_ptr<juce::AudioProcessor> plugin{createPluginFilter()};
    MoniqueAudioProcessor &monique = dynamic_cast<MoniqueAudioProcessor &>(*plugin);
    MoniqueSynthData &data = *monique.synth_data;
    MIDIControlHandler &learn = *monique.midi_control_handler;
    juce::AudioBuffer<float> buffer{2, block_size};
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    Monique_Ui_Mainwindow *window = nullptr;

    Learning()
    {
        plugin->setPlayHead(&play_head);
        plugin->setPlayConfigDetails(0, 2, sample_rate, block_size);
        plugin->prepareToPlay(sample_rate, block_size);
        open_editor();
    }
    ~Learning()
    {
        close_editor();
        // the map is saved for the next plugin
        for (auto *param : data.get_all_parameters())
        {
            param->midi_control->clear();
        }
    }
    void open_editor()
    {
        editor.reset(plugin->createEditorIfNeeded());
        window = dynamic_cast<Monique_Ui_Mainwindow *>(editor.get());
    }
    void close_editor()
    {
        if (editor)
        {
            plugin->editorBeingDeleted(editor.get());
            editor = nullptr;
            window = nullptr;
        }
    }
    void audio(int controller, int value)
    {
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(1, controller, value), 0);
        plugin->processBlock(buffer, midi);
    }
    void refresh() { monique.ui_refresher->timerCallback(); }
    void teach(Parameter &param, int controller, Parameter *back = nullptr)
    {
        learn.set_learn_param(&param, back);
        audio(controller, 64);
        // the popups stay shut while it waits for the next one
        learn.clear();
    }
};

int number_of(const Parameter &param) { return param.midi_control->get_midi_number(); }
} // namespace

TEST_CASE("Audio learns a controller without waiting for the editor", "[midi]")
{
    Learning l;
    const float before = l.data.volume.get_value();
    l.learn.set_learn_param(&l.data.volume);

    // this thread is the message thread, so audio hangs here if it waits for the ui
    std::thread audio([&] { l.audio(20, 127); });
    audio.join();
    REQUIRE(number_of(l.data.volume) == 20);
    REQUIRE(l.data.volume.get_value() == before);
    REQUIRE_FALSE(l.learn.is_learning());
    REQUIRE(l.learn.is_learn_mode());

    l.audio(20, 127);
    REQUIRE(l.data.volume.get_value() == l.data.volume.get_info().max_value);
    l.audio(20, 0);
    REQUIRE(l.data.volume.get_value() == l.data.volume.get_info().min_value);
}

TEST_CASE("The controller after a learn plays in the same block", "[midi]")
{
    Learning l;
    l.learn.set_learn_param(&l.data.volume);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 20, 64), 0);
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 20, 127), 1);
    l.plugin->processBlock(l.buffer, midi);
    REQUIRE(number_of(l.data.volume) == 20);
    REQUIRE(l.data.volume.get_value() == l.data.volume.get_info().max_value);
}

TEST_CASE("The editor stops highlighting a learned control", "[midi]")
{
    Learning l;
    auto &look = *l.monique.ui_look_and_feel;
    l.learn.set_learn_param(&l.data.volume);
    look.show_midi_learn(l.window);
    l.refresh();
    REQUIRE(look.midi_learn_comp == l.window);
    l.audio(20, 64);
    l.refresh();
    REQUIRE(look.midi_learn_comp == nullptr);
}

TEST_CASE("Channel 2 controllers are learned as their own numbers", "[midi]")
{
    Learning l;
    l.learn.set_learn_param(&l.data.volume);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::controllerEvent(2, 20, 64), 0);
    l.plugin->processBlock(l.buffer, midi);
    REQUIRE(number_of(l.data.volume) == 148);
}

TEST_CASE("A learned controller leaves the control it was on", "[midi]")
{
    Learning l;
    l.teach(l.data.volume, 20);
    l.teach(l.data.glide, 20);
    REQUIRE(number_of(l.data.glide) == 20);
    REQUIRE(number_of(l.data.volume) == -1);

    const float volume = l.data.volume.get_value();
    l.audio(20, 127);
    REQUIRE(l.data.glide.get_value() == l.data.glide.get_info().max_value);
    REQUIRE(l.data.volume.get_value() == volume);
}

TEST_CASE("Shift moves a learned controller to the back of a slider", "[midi]")
{
    Learning l;
    Parameter &front = l.data.volume;
    Parameter &back = l.data.glide;
    l.teach(front, 20, &back);
    REQUIRE(number_of(front) == 20);
    REQUIRE(number_of(back) == 20);

    l.audio(20, 0);
    REQUIRE(front.get_value() == front.get_info().min_value);

    front.midi_control->set_ctrl_mode(true);
    back.midi_control->set_ctrl_mode(true);
    l.audio(20, 127);
    REQUIRE(front.get_value() == front.get_info().min_value);
    REQUIRE(back.get_value() == back.get_info().max_value);
}

TEST_CASE("Learned controllers are saved", "[midi]")
{
    Learning l;
    l.teach(l.data.volume, 20, &l.data.glide);
    l.data.save_midi();
    l.data.volume.midi_control->clear();
    l.data.glide.midi_control->clear();
    l.data.read_midi();
    REQUIRE(number_of(l.data.volume) == 20);
    REQUIRE(number_of(l.data.glide) == 20);
    REQUIRE(l.data.volume.midi_control->get_is_ctrl_version_of() == nullptr);
    REQUIRE(l.data.glide.midi_control->get_is_ctrl_version_of() == &l.data.volume);
}

TEST_CASE("Cancelling stops a controller being learned", "[midi]")
{
    Learning l;
    l.learn.set_learn_param(&l.data.volume);
    SECTION("by closing the editor") { l.close_editor(); }
    SECTION("by turning learning off") { l.learn.toggle_midi_learn(); }
    REQUIRE_FALSE(l.learn.is_learning());
    REQUIRE_FALSE(l.learn.is_learn_mode());
    l.audio(20, 127);
    REQUIRE(number_of(l.data.volume) == -1);
}

// address sanitizer is what catches a control used after it has gone
TEST_CASE("A control can go away while it is learning", "[midi]")
{
    Learning l;
    auto &look = *l.monique.ui_look_and_feel;
    auto slider = std::make_unique<juce::Slider>();
    l.window->addAndMakeVisible(*slider);
    l.learn.set_learn_param(&l.data.volume);
    look.show_midi_learn(slider.get());
    l.window->show_info_popup(slider.get(), l.data.volume.midi_control);
    REQUIRE(l.window->popup);

    slider = nullptr;
    REQUIRE(look.midi_learn_comp == nullptr);
    l.window->popup->update_positions();
    l.audio(20, 64);
    l.refresh();
    REQUIRE(number_of(l.data.volume) == 20);
}

TEST_CASE("Controllers edit the envelope or LFO whose popup is open", "[midi]")
{
    Learning l;
    SECTION("envelope")
    {
        l.teach(l.data.midi_env_attack, 20);
        l.data.midi_env_popup.set_value(1);
        l.window->open_env_or_lfo_popup_by_midi(&l.data.midi_env_popup);
        REQUIRE(l.window->env_popup);
        auto *env = const_cast<ENVData *>(l.window->env_popup->is_open_for());
        REQUIRE(l.data.midi_env_shape.get_value() == Approx(env->shape.get_value()));

        l.audio(20, 127);
        REQUIRE(env->attack.get_value() == 1.f);
        l.window->open_env_popup(nullptr, nullptr, nullptr, nullptr, false);
        l.audio(20, 0);
        REQUIRE(env->attack.get_value() == 1.f);
    }
    SECTION("lfo")
    {
        l.teach(l.data.midi_lfo_wave, 20);
        l.data.midi_lfo_popup.set_value(1);
        l.window->open_env_or_lfo_popup_by_midi(&l.data.midi_lfo_popup);
        REQUIRE(l.window->mfo_popup);
        auto *lfo = const_cast<LFOData *>(l.window->mfo_popup->is_open_for());

        l.audio(20, 127);
        REQUIRE(lfo->wave.get_value() == 1.f);
        l.window->open_mfo_popup(nullptr, nullptr, nullptr, COLOUR_THEMES::DUMMY_THEME);
        l.audio(20, 0);
        REQUIRE(lfo->wave.get_value() == 1.f);
    }
}

// the thread sanitizer is what catches the map changing under audio
TEST_CASE("Controllers can arrive while the editor learns", "[midi]")
{
    Learning l;
    std::atomic<bool> stop{false};
    std::thread audio([&] {
        for (int block = 0; !stop; ++block)
        {
            l.audio(20 + block % 4, block % 128);
        }
    });

    Parameter *const params[] = {&l.data.volume, &l.data.glide, &l.data.midi_env_attack,
                                 &l.data.delay, &l.data.midi_lfo_wave};
    int learned = 0, popups = 0;
    for (int i = 0; i < 60; ++i)
    {
        auto &param = *params[i % 5];
        l.learn.set_learn_param(&param, i % 3 ? nullptr : params[(i + 1) % 5]);
        // no wait, so some are cancelled just as the controller arrives
        juce::Thread::sleep(i % 4 ? 5 : 0);
        l.refresh();
        learned += number_of(param) != -1;
        param.midi_control->set_ctrl_mode(i % 2);
        l.learn.clear();
        l.data.midi_env_popup.set_value(1 + i % 3);
        l.refresh();
        popups += l.window->env_popup != nullptr;
        l.data.midi_lfo_popup.set_value(1 + i % 3);
        l.refresh();
        popups += l.window->mfo_popup != nullptr;
    }
    l.close_editor();
    stop = true;
    audio.join();
    REQUIRE(learned > 0);
    REQUIRE(popups > 0);
}
