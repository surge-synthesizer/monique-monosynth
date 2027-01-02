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
