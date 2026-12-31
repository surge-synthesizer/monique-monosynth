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
#include <thread>
#include <vector>

#include "core/monique_core_Datastructures.h"
#include "core/monique_core_Processor.h"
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
