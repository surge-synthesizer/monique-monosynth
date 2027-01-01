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

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <set>
#include <thread>
#include <vector>

#include "core/monique_core_Datastructures.h"
#include "core/monique_core_Processor.h"
#include "core/monique_core_Synth.h"
#include "core/monique_core_Visuals.h"
#include "ui/monique_ui_AmpPainter.h"
#include "ui/monique_ui_MainWindow.h"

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

struct Playing
{
    StoppedPlayHead play_head;
    std::unique_ptr<juce::AudioProcessor> plugin{createPluginFilter()};
    MoniqueAudioProcessor &monique = dynamic_cast<MoniqueAudioProcessor &>(*plugin);
    juce::AudioBuffer<float> buffer{2, block_size};

    Playing()
    {
        plugin->setPlayHead(&play_head);
        plugin->setPlayConfigDetails(0, 2, sample_rate, block_size);
        plugin->prepareToPlay(sample_rate, block_size);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.8f), 0);
        plugin->processBlock(buffer, midi);
    }
    void render(int blocks)
    {
        for (int i = 0; i < blocks; ++i)
        {
            juce::MidiBuffer midi;
            plugin->processBlock(buffer, midi);
        }
    }
};

juce::AudioProcessorParameter &host_param(juce::AudioProcessor &plugin, const juce::String &name)
{
    for (auto *param : plugin.getParameters())
    {
        if (param->getName(100) == name)
        {
            return *param;
        }
    }
    FAIL("no parameter " << name);
    throw;
}

void toggle_scope(Monique_Ui_Mainwindow &window)
{
    for (auto *child : window.getChildren())
    {
        auto *button = dynamic_cast<juce::Button *>(child);
        if (button && button->getTooltip().startsWith("Open/Close the oscilloscope."))
        {
            window.buttonClicked(button);
            return;
        }
    }
    FAIL("no scope button");
}

void update_scope(Monique_Ui_Mainwindow &window)
{
    static_cast<juce::Timer *>(window.amp_painter)->timerCallback();
    window.amp_painter->createComponentSnapshot(window.amp_painter->getLocalBounds());
}
} // namespace

// the sanitizers are what catch audio using a deleted meter or scope
TEST_CASE("The editor and scope can open and close while audio runs", "[visuals]")
{
    Playing p;
    std::atomic<bool> stop{false};
    std::thread audio([&] {
        while (!stop)
        {
            p.render(1);
        }
    });

    for (int i = 0; i < 25; ++i)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor{p.plugin->createEditorIfNeeded()};
        auto &window = dynamic_cast<Monique_Ui_Mainwindow &>(*editor);
        for (int toggles = 0; toggles < 5; ++toggles)
        {
            window.refresh();
            if (window.amp_painter)
            {
                update_scope(window);
            }
            toggle_scope(window);
        }
        p.plugin->editorBeingDeleted(editor.get());
        editor = nullptr;
    }

    stop = true;
    audio.join();
}

TEST_CASE("The level meter feed keeps the peak until it is taken", "[visuals]")
{
    PeakFeed feed;
    const float loud[] = {0.1f, -0.9f, 0.2f};
    const float quiet[] = {0.3f, 0.f, -0.1f};
    feed.add(loud, 3);
    feed.add(quiet, 3);
    REQUIRE(feed.take() == 0.9f);
    REQUIRE(feed.take() == 0.f);
    feed.add(quiet, 3);
    REQUIRE(feed.take() == 0.3f);
}

TEST_CASE("The scope feed delivers every sample in order", "[visuals]")
{
    ScopeFeed feed;
    std::vector<float> block(700);
    float next_in = 1;
    const auto write = [&] {
        for (auto &sample : block)
        {
            sample = next_in++;
        }
        const bool recording = feed.begin_block((int)block.size());
        for (int trace = 0; trace != ScopeFeed::SUM_TRACES; ++trace)
        {
            feed.add(trace, block.data());
        }
        feed.end_block();
        return recording;
    };

    int samples = 0;
    float next_out = 0;
    const auto drain = [&] {
        samples = 0;
        bool in_order = true;
        feed.drain([&](int start, int count) {
            for (int s = start; s != start + count; ++s, ++next_out, ++samples)
            {
                for (int trace = 0; trace != ScopeFeed::SUM_TRACES; ++trace)
                {
                    in_order = in_order && *feed.read(trace, s) == next_out;
                }
            }
        });
        REQUIRE(in_order);
    };

    REQUIRE_FALSE(write());
    feed.open();
    next_out = next_in;

    // enough to wrap a few times
    for (int i = 0; i < 200; ++i)
    {
        REQUIRE(write());
        REQUIRE(write());
        drain();
        REQUIRE(samples == 1400);
    }

    SECTION("a stalled reader loses the newest samples")
    {
        for (int i = 0; i < 100; ++i)
        {
            write();
        }
        drain();
        REQUIRE(samples == ScopeFeed::CAPACITY - 1);
    }
    SECTION("opening again starts from now")
    {
        write();
        feed.close();
        REQUIRE_FALSE(write());
        feed.open();
        next_out = next_in;
        write();
        drain();
        REQUIRE(samples == 700);
    }
}

TEST_CASE("Audio reaches the level meter and the scope", "[visuals]")
{
    Playing p;
    p.render(20);
    REQUIRE(p.monique.peak_feed.take() > 1e-4f);

    // no single program uses everything
    int samples = 0;
    std::vector<float> peaks(ScopeFeed::SUM_TRACES);
    p.monique.scope_feed.open();
    for (const int program : {0, 20, 40, 60})
    {
        p.plugin->setCurrentProgram(program);
        p.render(20);
        p.monique.scope_feed.drain([&](int start, int count) {
            samples += count;
            for (int trace = 0; trace != ScopeFeed::SUM_TRACES; ++trace)
            {
                const float *const run = p.monique.scope_feed.read(trace, start);
                for (int s = 0; s != count; ++s)
                {
                    peaks[trace] = std::max(peaks[trace], std::abs(run[s]));
                }
            }
        });
    }
    REQUIRE(samples == 4 * 20 * block_size);
    for (int trace = 0; trace != ScopeFeed::SUM_TRACES; ++trace)
    {
        INFO("trace " << trace);
        REQUIRE(peaks[trace] > 1e-4f);
    }
}

// the thread sanitizer is what catches a shared value that isn't atomic
TEST_CASE("Audio can automate while the editor runs", "[visuals]")
{
    Playing p;
    std::atomic<bool> stop{false};
    std::thread audio([&] {
        const auto &params = p.plugin->getParameters();
        for (int block = 0; !stop; ++block)
        {
            auto *param = params[block * 7 % params.size()];
            // these morph many others, see issue 152
            if (!param->getName(100).contains("*meta"))
            {
                param->setValue(float(block % 11) / 10.f);
            }
            juce::MidiBuffer midi;
            midi.addEvent(block % 2 ? juce::MidiMessage::noteOff(1, 50)
                                    : juce::MidiMessage::noteOn(1, 50, 0.8f),
                          0);
            p.plugin->processBlock(p.buffer, midi);
        }
    });

    std::unique_ptr<juce::AudioProcessorEditor> editor{p.plugin->createEditorIfNeeded()};
    auto &window = dynamic_cast<Monique_Ui_Mainwindow &>(*editor);
    for (int i = 0; i < 40; ++i)
    {
        window.refresh();
        p.monique.reset_pending_notes();
        window.clear_record_buffer();
        if (i % 10 == 0)
        {
            p.plugin->setCurrentProgram(i);
        }
    }
    stop = true;
    audio.join();
    p.plugin->editorBeingDeleted(editor.get());
}

TEST_CASE("Two threads can move the same morph", "[visuals]")
{
    Playing p;
    auto &state = host_param(*p.plugin, "M_OSC State *meta");
    auto &toggle = host_param(*p.plugin, "M_OSC Toggle *meta");
    std::vector<float> settled[2];
    const auto settle = [&](float to) {
        toggle.setValue(0.f);
        toggle.setValue(1.f);
        state.setValue(0.5f);
        state.setValue(to);
        std::vector<float> values;
        for (auto *param : p.plugin->getParameters())
        {
            values.push_back(param->getValue());
        }
        return values;
    };
    settled[0] = settle(0.f);
    settled[1] = settle(1.f);
    REQUIRE(settled[0] != settled[1]);

    std::atomic<bool> stop{false};
    std::thread audio([&] {
        for (int block = 0; !stop; ++block)
        {
            state.setValue(float(block % 11) / 10.f);
            toggle.setValue(float(block % 2));
            p.render(1);
        }
    });
    for (int i = 0; i < 2000; ++i)
    {
        state.setValue(float(i % 7) / 6.f);
        toggle.setValue(float(i % 3 == 0));
    }
    stop = true;
    audio.join();

    // whatever mix they left, the next move puts right
    REQUIRE(settle(0.f) == settled[0]);
    REQUIRE(settle(1.f) == settled[1]);
}

TEST_CASE("The editor sees the running voice", "[visuals]")
{
    Playing p;
    const auto &voice = *p.monique.get_synth_data()->voice;
    REQUIRE(voice.get_current_note() == 48);

    // a stopped host still steps the arp, 16ths at 120 bpm
    std::set<int> steps;
    for (int i = 0; i < 16 * 24; ++i)
    {
        p.render(1);
        int lit = 0;
        for (int step = 0; step != SUM_ENV_ARP_STEPS; ++step)
        {
            if (voice.get_arp_sequence_amp(step) > 0)
            {
                ++lit;
                steps.insert(step);
            }
        }
        REQUIRE(lit == 1);
    }
    REQUIRE(steps.size() == SUM_ENV_ARP_STEPS);
}

TEST_CASE("The envelope and LFO curves show their settings", "[visuals]")
{
    Playing p;
    auto &data = *p.monique.get_synth_data();
    auto &env = *data.env_data;
    auto &lfo = *data.mfo_datas[0];
    const auto env_curve = [&] {
        juce::Array<float> curve;
        data.get_full_adstr(env, curve);
        return curve;
    };
    const auto lfo_curve = [&] {
        juce::Array<float> curve;
        data.get_full_mfo(lfo, curve, &data);
        return curve;
    };

    SECTION("without audio to smooth them")
    {
        env.sustain_time = 1.f;
        for (const float sustain : {0.3f, 0.7f})
        {
            env.sustain = sustain;
            const auto curve = env_curve();
            const auto held = std::count_if(curve.begin(), curve.end(), [&](float amp) {
                return std::abs(amp - sustain) < 1e-4f;
            });
            REQUIRE(held > sample_rate / 2);
        }

        env.shape = -1.f;
        const auto one_shape = env_curve();
        env.shape = 1.f;
        REQUIRE(env_curve() != one_shape);

        lfo.wave = 0.f;
        lfo.phase_shift = 0.f;
        const auto sine = lfo_curve();
        lfo.phase_shift = 0.5f;
        REQUIRE(lfo_curve() != sine);
        lfo.wave = 1.f;
        const auto square = lfo_curve();
        const auto at_an_end = [](float amp) { return amp < 0.05f || amp > 0.95f; };
        REQUIRE(std::count_if(square.begin(), square.end(), at_an_end) > square.size() * 0.95);
    }
    // the thread sanitizer is what catches a curve reading audio's buffers
    SECTION("while audio runs")
    {
        std::atomic<bool> stop{false};
        std::thread audio([&] {
            while (!stop)
            {
                p.render(1);
            }
        });
        for (int i = 0; i < 20; ++i)
        {
            env.sustain = float(i % 5) / 5.f;
            lfo.wave = float(i % 3) / 2.f;
            env_curve();
            lfo_curve();
        }
        stop = true;
        audio.join();
    }
}
