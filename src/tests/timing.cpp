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
#include <cmath>
#include <functional>
#include <memory>
#include <numeric>
#include <utility>
#include <vector>

#include "core/monique_core_Datastructures.h"
#include "core/monique_core_Processor.h"
#include "core/monique_core_Synth.h"

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter();

namespace
{
constexpr double sample_rate = 48000;
// a 16th at 120
constexpr int step_length = 6000;

struct Host : juce::AudioPlayHead
{
    bool playing = true;
    double bpm = 120;
    double beat = 0;
    double beat_error = 0;
    std::int64_t sample = 0;
    bool looping = false;
    double loop_start = 0;
    double loop_end = 0;

    int block_size;
    std::unique_ptr<juce::AudioProcessor> plugin{createPluginFilter()};
    MoniqueAudioProcessor &monique = dynamic_cast<MoniqueAudioProcessor &>(*plugin);
    MoniqueSynthData &data = *monique.get_synth_data();
    ArpSequencerData &arp = *data.arp_sequencer_data;
    juce::MidiBuffer pending;
    int rendered = 0;
    std::vector<float> out;
    // the sequencer's step and the first morph lfo after each block
    struct Shown
    {
        int end;
        double last_beat;
        int step;
        float mfo;
    };
    std::vector<Shown> shown;

    explicit Host(int block_size_) : block_size(block_size_)
    {
        plugin->setPlayHead(this);
        plugin->setPlayConfigDetails(0, 2, sample_rate, block_size);
        plugin->prepareToPlay(sample_rate, block_size);
        plugin->setCurrentProgram(0);
        data.keep_arp_always_on = false;
        data.keep_arp_always_off = false;
        data.sync = true;
        arp.is_on = false;
        arp.connect = false;
        arp.shuffle = 0;
        arp.speed_multi = 0;
        arp.step_offset = 0;
        arp.fine_offset = 0;
        // the noise and the fm are random, two renders have to match
        for (auto *osc : data.osc_datas)
        {
            set(osc->fm_amount, 0);
            set(osc->wave, 0);
        }
    }
    ~Host() override { plugin->setPlayHead(nullptr); }

    // audio reads a morphed parameter from the two sides of its morph
    void set(Parameter &param, float value)
    {
        const auto change = [&](const Parameter *side) {
            auto *writable = const_cast<Parameter *>(side);
            writable->set_value(value);
            writable->set_modulation_amount(0);
        };
        change(&param);
        for (const MorphGroup *group : {data.morph_group_1.get(), data.morph_group_2.get(),
                                        data.morph_group_3.get(), data.morph_group_4.get()})
        {
            if (const int index = group->indexOf(&param); index != -1)
            {
                change(group->get_left_param(index));
                change(group->get_right_param(index));
            }
        }
    }

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm(bpm);
        info.setTimeSignature(TimeSignature{4, 4});
        info.setTimeInSamples(sample);
        info.setPpqPosition(beat + beat_error);
        info.setIsPlaying(playing);
        info.setIsLooping(looping);
        if (looping)
        {
            info.setLoopPoints(LoopPoints{loop_start, loop_end});
        }
        return info;
    }
    double beats_per_sample() const { return bpm / 60 / sample_rate; }

    void note_on(int at, int note = 48, float velocity = 0.8f)
    {
        pending.addEvent(juce::MidiMessage::noteOn(1, note, velocity), at);
    }
    void note_off(int at, int note = 48)
    {
        pending.addEvent(juce::MidiMessage::noteOff(1, note), at);
    }
    // lets the settings glide to their values, and ends on step one again
    void settle()
    {
        const bool was_playing = std::exchange(playing, false);
        render(step_length * SUM_ENV_ARP_STEPS);
        playing = was_playing;
        rendered = 0;
        out.clear();
        shown.clear();
    }
    void use_arp(bool as_sequencer)
    {
        arp.is_on = true;
        arp.is_sequencer = as_sequencer;
        for (int i = 0; i != SUM_ENV_ARP_STEPS; ++i)
        {
            arp.step[i] = true;
            arp.tune[i] = 0;
            set(arp.velocity[i], 1);
        }
    }
    int current_step() const
    {
        int step = 0;
        while (step != SUM_ENV_ARP_STEPS && !(monique.voice->get_arp_sequence_amp(step) > 0))
        {
            ++step;
        }
        return step;
    }
    // hosts end a block where the loop ends
    void render(int samples)
    {
        while (samples > 0)
        {
            int size = std::min(samples, block_size);
            if (playing && looping)
            {
                const int left = int(std::lround((loop_end - beat) / beats_per_sample()));
                size = std::min(size, left);
            }
            juce::MidiBuffer midi;
            midi.addEvents(pending, rendered, size, -rendered);
            juce::AudioBuffer<float> buffer(2, size);
            plugin->processBlock(buffer, midi);
            out.insert(out.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + size);
            rendered += size;
            shown.push_back({rendered, beat + (size - 1) * beats_per_sample(), current_step(),
                             monique.voice->get_mfo_amp(0)});
            samples -= size;
            if (playing)
            {
                sample += size;
                beat += size * beats_per_sample();
                if (looping && beat > loop_end - beats_per_sample() / 2)
                {
                    sample -= std::lround((loop_end - loop_start) / beats_per_sample());
                    beat = loop_start;
                }
            }
        }
    }
};

int first_sound(const std::vector<float> &out)
{
    return int(std::find_if(out.begin(), out.end(), [](float s) { return s != 0; }) - out.begin());
}
int first_difference(const std::vector<float> &a, const std::vector<float> &b)
{
    const auto same = [](float x, float y) { return std::abs(x - y) < 1e-3f; };
    return int(std::mismatch(a.begin(), a.end(), b.begin(), same).first - a.begin());
}
float peak(const std::vector<float> &out, int from, int to)
{
    float p = 0;
    for (int i = from; i < to; ++i)
    {
        p = std::max(p, std::abs(out[i]));
    }
    return p;
}
double energy(const std::vector<float> &out)
{
    return std::inner_product(out.begin(), out.end(), out.begin(), 0.0);
}

struct Started
{
    int step;
    int at;
};
std::vector<Started> started_steps(const Host &host)
{
    std::vector<Started> result;
    int last = -1;
    for (const auto &block : host.shown)
    {
        if (block.step != last)
        {
            last = block.step;
            result.push_back({last, block.end - host.block_size});
        }
    }
    return result;
}
void require_steps(const Host &host, const std::vector<Started> &expected)
{
    const auto steps = started_steps(host);
    REQUIRE(steps.size() == expected.size());
    for (size_t i = 0; i < steps.size(); ++i)
    {
        INFO("step " << i);
        REQUIRE(steps[i].step == expected[i].step);
        REQUIRE(std::abs(steps[i].at - expected[i].at) <= host.block_size);
    }
}
} // namespace

TEST_CASE("Notes start and end on their own sample", "[timing]")
{
    constexpr int at = 5000;
    constexpr int twenty_ms = 960;
    const auto play = [](int block_size) {
        Host host(block_size);
        host.note_on(at);
        host.note_off(at + twenty_ms);
        host.render(24000);
        return host.out;
    };
    const auto reference = play(64);
    REQUIRE(energy(reference) > 1);
    for (const int block_size : {64, 512, 2048})
    {
        INFO("block size " << block_size);
        const auto out = play(block_size);
        REQUIRE(first_sound(out) == at);
        REQUIRE(energy(out) == Approx(energy(reference)).epsilon(0.01));
    }
}

TEST_CASE("Steps start on their own sample", "[timing]")
{
    const bool as_sequencer = GENERATE(true, false);
    const bool playing = GENERATE(true, false);
    // the sequencer waits for its next step, the arp starts with the key
    const int key = 1000;
    const int first = as_sequencer ? 0 : key;
    // retuning one step changes the sound from where it starts
    const auto play = [&](int block_size, int retuned) {
        Host host(block_size);
        host.playing = playing;
        host.use_arp(as_sequencer);
        if (retuned != -1)
        {
            host.arp.tune[retuned] = 12;
        }
        host.settle();
        host.note_on(key);
        host.render(3 * step_length + 2 * key);
        return host.out;
    };
    for (const int block_size : {64, 2048})
    {
        const auto untouched = play(block_size, -1);
        for (const int step : {2, 3})
        {
            INFO("sequencer " << as_sequencer << " playing " << playing << " block size "
                              << block_size << " step " << step);
            const int late =
                first_difference(play(block_size, step), untouched) - (first + step * step_length);
            REQUIRE(late >= 0);
            REQUIRE(late < 60);
        }
    }
}

TEST_CASE("A note on a step's sample plays that step", "[timing]")
{
    Host host(512);
    host.use_arp(true);
    host.settle();
    host.note_on(step_length);
    host.render(2 * step_length);
    REQUIRE(first_sound(host.out) == step_length);
}

TEST_CASE("A new plugin plays the sequencer's first step", "[timing]")
{
    Host host(512);
    host.use_arp(true);
    host.note_on(0);
    host.render(step_length);
    REQUIRE(peak(host.out, 0, step_length - 1000) > 1e-2f);
}

TEST_CASE("Every arp step uses the played velocity", "[timing]")
{
    const bool as_sequencer = GENERATE(true, false);
    const auto play = [&](float velocity) {
        Host host(512);
        host.data.env_data->velosivity = 0.5f;
        host.use_arp(as_sequencer);
        host.settle();
        host.note_on(0, 48, velocity);
        host.render(8 * step_length);
        return host.out;
    };
    const auto soft = play(0.1f);
    const auto loud = play(1.f);
    for (int step = 0; step < 8; ++step)
    {
        INFO("sequencer " << as_sequencer << " step " << step);
        const int from = step * step_length + 2000;
        const int to = (step + 1) * step_length;
        // the output is a little saturated
        REQUIRE(peak(soft, from, to) / peak(loud, from, to) == Approx(0.55).margin(0.05));
    }
}

TEST_CASE("The first arp note uses the first step", "[timing]")
{
    constexpr int second_key = 4 * step_length;
    const auto play = [](const std::function<void(ArpSequencerData &)> &change) {
        Host host(512);
        host.use_arp(false);
        host.arp.step_offset = 5;
        change(host.arp);
        host.settle();
        host.note_on(0);
        host.note_off(2 * step_length + 1000);
        host.note_on(second_key);
        host.render(second_key + 4000);
        return host.out;
    };
    const auto untouched = play([](ArpSequencerData &) {});

    SECTION("for its tuning")
    {
        // only heard if the second key takes the tuning that was left over
        for (const int left_over : {8, 9})
        {
            const auto out = play([&](ArpSequencerData &arp) { arp.tune[left_over] = 12; });
            REQUIRE(first_difference(out, untouched) == (int)out.size());
        }
        const auto out = play([](ArpSequencerData &arp) { arp.tune[5] = 12; });
        REQUIRE(first_difference(out, untouched) < 200);
    }
    SECTION("for whether it is on")
    {
        const auto other = play([](ArpSequencerData &arp) { arp.step[0] = false; });
        REQUIRE(first_difference(other, untouched) == (int)other.size());
        const auto off = play([](ArpSequencerData &arp) { arp.step[5] = false; });
        REQUIRE(peak(off, 0, step_length - 100) == 0);
    }
}

TEST_CASE("Steps follow a tempo change", "[timing]")
{
    const bool playing = GENERATE(true, false);
    Host host(16);
    host.playing = playing;
    SECTION("in the sequencer")
    {
        host.use_arp(true);
        host.note_on(0);
        host.render(24000);
        host.bpm = 90;
        host.render(20000);
        require_steps(
            host, {{0, 0}, {1, 6000}, {2, 12000}, {3, 18000}, {4, 24000}, {5, 32000}, {6, 40000}});
    }
    SECTION("in the arp, counted from the key")
    {
        host.use_arp(false);
        host.note_on(1600);
        host.render(24000);
        host.bpm = 90;
        host.render(12000);
        // a 15th of a beat of the next step is left at the change
        require_steps(host, {{0, 0}, {1, 7600}, {2, 13600}, {3, 19600}, {4, 26133}, {5, 34133}});
    }
}

TEST_CASE("Steps follow a loop that doesn't fit the pattern", "[timing]")
{
    Host host(16);
    host.looping = true;
    host.loop_end = 1.125;
    SECTION("the sequencer starts over")
    {
        host.use_arp(true);
        host.note_on(0);
        host.render(36000);
        require_steps(
            host, {{0, 0}, {1, 6000}, {2, 12000}, {3, 18000}, {4, 24000}, {0, 27000}, {1, 33000}});
    }
    SECTION("the arp carries on, on the loop's beat")
    {
        host.use_arp(false);
        host.note_on(0);
        host.render(36000);
        require_steps(
            host, {{0, 0}, {1, 6000}, {2, 12000}, {3, 18000}, {4, 24000}, {5, 27000}, {6, 33000}});
    }
}

TEST_CASE("A small error in the host's beat doesn't repeat a step", "[timing]")
{
    Host host(10);
    host.use_arp(true);
    host.note_on(0);
    for (int i = 0; i < 2500; ++i)
    {
        // 24 samples
        host.beat_error = i % 2 ? 1e-3 : 0;
        host.render(10);
    }
    const auto steps = started_steps(host);
    REQUIRE(steps.size() == 5);
    for (int i = 0; i < 5; ++i)
    {
        REQUIRE(steps[i].step == i);
    }
}

TEST_CASE("The free running clock ignores how blocks are split", "[timing]")
{
    Host host(512);
    host.playing = false;
    host.use_arp(true);
    for (int at = 0; at < 30000; at += 100)
    {
        host.pending.addEvent(juce::MidiMessage::controllerEvent(1, 1, at / 100 % 128), at);
    }
    host.render(30000);
    require_steps(host, {{0, 0}, {1, 6000}, {2, 12000}, {3, 18000}, {4, 24000}});
}

TEST_CASE("LFOs follow the host's beat", "[timing]")
{
    Host host(480);
    auto &lfo = *host.data.mfo_datas[0];
    // one cycle a bar
    lfo.speed = 6;
    lfo.wave = 0;
    lfo.phase_shift = 0;
    host.settle();
    host.note_on(0);
    SECTION("through a tempo change")
    {
        host.render(96000);
        host.bpm = 90;
        host.render(96000);
    }
    SECTION("through a loop")
    {
        host.looping = true;
        host.loop_end = 2.5;
        host.render(192000);
    }
    SECTION("hours into the song")
    {
        host.beat = 20000;
        host.sample = std::llround(host.beat / host.beats_per_sample());
        host.render(96000);
    }
    for (const auto &block : host.shown)
    {
        INFO("beat " << block.last_beat);
        const double expected =
            0.5 + 0.5 * std::sin(block.last_beat / 4 * juce::MathConstants<double>::twoPi);
        REQUIRE(block.mfo == Approx(expected).margin(2e-3));
    }
}

TEST_CASE("LFOs keep running while the host is stopped", "[timing]")
{
    Host host(480);
    host.playing = false;
    auto &lfo = *host.data.mfo_datas[0];
    lfo.speed = 6;
    lfo.wave = 0;
    lfo.phase_shift = 0;
    host.settle();
    host.note_on(100);
    host.note_off(300);
    host.render(72000);
    host.bpm = 60;
    host.render(96000);
    float last = 0.5f;
    for (const auto &block : host.shown)
    {
        // a cycle a bar moves at most this far in a block
        REQUIRE(std::abs(block.mfo - last) < 0.02f);
        last = block.mfo;
    }
}
