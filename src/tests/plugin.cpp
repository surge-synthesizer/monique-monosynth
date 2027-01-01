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

#include <cmath>
#include <iterator>
#include <memory>
#include <set>

#include <juce_audio_processors/juce_audio_processors.h>

#include "core/monique_core_Datastructures.h"
#include "core/monique_core_Processor.h"
#include "host_parameters_1_3.h"

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter();

namespace
{
constexpr double sample_rate = 48000;
constexpr int block_size = 512;

// monique stays silent as a plugin when the host has no playhead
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

std::unique_ptr<juce::AudioProcessor> make_plugin()
{
    static StoppedPlayHead play_head;
    std::unique_ptr<juce::AudioProcessor> plugin(createPluginFilter());
    plugin->setPlayHead(&play_head);
    plugin->setPlayConfigDetails(0, 2, sample_rate, block_size);
    plugin->prepareToPlay(sample_rate, block_size);
    return plugin;
}

float render(juce::AudioProcessor &plugin, int blocks, juce::MidiBuffer midi = {})
{
    juce::AudioBuffer<float> buffer(2, block_size);
    float peak = 0;
    for (int i = 0; i < blocks; ++i)
    {
        plugin.processBlock(buffer, midi);
        midi.clear();
        for (int channel = 0; channel < 2; ++channel)
        {
            for (int s = 0; s < block_size; ++s)
            {
                const float value = buffer.getSample(channel, s);
                if (!std::isfinite(value))
                {
                    return value;
                }
                peak = std::max(peak, std::abs(value));
            }
        }
    }
    return peak;
}

float render_note(juce::AudioProcessor &plugin, int blocks)
{
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.8f), 0);
    return render(plugin, blocks, midi);
}

void release_note(juce::AudioProcessor &plugin)
{
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
    render(plugin, 1, midi);
}
} // namespace

TEST_CASE("Host parameters keep their ids and order", "[parameters]")
{
    auto plugin = make_plugin();
    const auto &params = plugin->getParameters();
    REQUIRE(params.size() == (int)std::size(expected_host_parameters));

    int last_version_hint = 0;
    for (int i = 0; i < params.size(); ++i)
    {
        const auto &expected = expected_host_parameters[i];
        INFO("parameter " << i << " " << expected.id);
        auto *param = dynamic_cast<juce::HostedAudioProcessorParameter *>(params[i]);
        REQUIRE(param != nullptr);
        REQUIRE(param->getParameterID() == expected.id);
        REQUIRE(param->getName(1000) == expected.name);
        // logic lists parameters by hint
        REQUIRE(param->getVersionHint() > last_version_hint);
        last_version_hint = param->getVersionHint();
    }
}

TEST_CASE("Host parameter ids never clash", "[parameters]")
{
    auto plugin = make_plugin();
    std::set<juce::uint32> ids;
    for (auto *param : plugin->getParameters())
    {
        const auto id =
            dynamic_cast<juce::HostedAudioProcessorParameter *>(param)->getParameterID();
        const auto vst3_id = juce::VST3ClientExtensions::convertJuceParameterId(id);
        INFO(id << " is " << vst3_id);
        REQUIRE(ids.insert(vst3_id).second);
        // juce keeps this range for the vst3's midi controllers
        REQUIRE((vst3_id < 0x6d636d00 || vst3_id >= 0x6d640000));
    }
}

TEST_CASE("Host parameter text converts both ways", "[parameters]")
{
    auto plugin = make_plugin();
    for (auto *param : plugin->getParameters())
    {
        for (const float value : {0.f, 0.25f, 0.5f, 1.f})
        {
            const auto text = param->getText(value, 100);
            INFO(param->getName(1000) << " at " << value << " is " << text);
            REQUIRE(param->getText(param->getValueForText(text), 100) == text);
        }
    }
}

TEST_CASE("Factory programs make sound", "[engine]")
{
    auto plugin = make_plugin();
    REQUIRE(plugin->getNumPrograms() > 100);

    for (int program = 0; program < plugin->getNumPrograms(); program += 7)
    {
        plugin->setCurrentProgram(program);
        const float peak = render_note(*plugin, 40);
        INFO("program " << program << " " << plugin->getProgramName(program));
        REQUIRE(std::isfinite(peak));
        REQUIRE(peak > 1e-4f);
        REQUIRE(peak < 4.f);
    }
}

TEST_CASE("Saved state restores every parameter", "[state]")
{
    auto source = make_plugin();
    source->setCurrentProgram(20);
    render_note(*source, 4);

    juce::MemoryBlock state;
    source->getStateInformation(state);

    auto restored = make_plugin();
    restored->setStateInformation(state.getData(), (int)state.getSize());

    for (int i = 0; i < source->getParameters().size(); ++i)
    {
        INFO(expected_host_parameters[i].name);
        REQUIRE(restored->getParameters()[i]->getValue() ==
                Approx(source->getParameters()[i]->getValue()).margin(1e-4));
    }
}

// address sanitizer is what catches an effect outside its buffer
TEST_CASE("Sample rate can drop with the effects on", "[engine]")
{
    auto plugin = make_plugin();
    std::set<juce::String> effects{"CHR_2_modulation", "SD_2_delay", "SD_2_delay_reflexion",
                                   "VERB_2_dry-wet", "SD_2_effect_bypass"};
    for (auto *param : plugin->getParameters())
    {
        const auto id =
            dynamic_cast<juce::HostedAudioProcessorParameter *>(param)->getParameterID();
        if (effects.erase(id))
        {
            param->setValue(0.8f);
        }
    }
    REQUIRE(effects.empty());

    for (const double rate : {192000.0, 22050.0, 96000.0, 44100.0})
    {
        INFO("sample rate " << rate);
        plugin->setPlayConfigDetails(0, 2, rate, block_size);
        plugin->prepareToPlay(rate, block_size);
        const float peak = render_note(*plugin, 40);
        REQUIRE(std::isfinite(peak));
        REQUIRE(peak > 1e-4f);
        REQUIRE(peak < 4.f);
    }
}

TEST_CASE("Turning the sequencer off ends its note", "[engine]")
{
    auto plugin = make_plugin();
    auto &data = *dynamic_cast<MoniqueAudioProcessor &>(*plugin).get_synth_data();
    // holds its level for as long as the key is down
    plugin->setCurrentProgram(0);
    auto &arp = *data.arp_sequencer_data;
    arp.is_on = true;
    arp.is_sequencer = true;
    arp.connect = GENERATE(false, true);
    data.keep_arp_always_on = false;
    data.keep_arp_always_off = false;
    for (int i = 0; i != SUM_ENV_ARP_STEPS; ++i)
    {
        arp.step[i] = true;
    }
    INFO("steps bound " << bool(arp.connect));
    render_note(*plugin, 40);

    SECTION("after the key is up, with the arp button")
    {
        release_note(*plugin);
        REQUIRE(render(*plugin, 40) > 1e-2f);
        arp.is_on = false;
    }
    SECTION("after the key is up, with always off")
    {
        release_note(*plugin);
        REQUIRE(render(*plugin, 40) > 1e-2f);
        data.keep_arp_always_off = true;
    }
    SECTION("but not while the key is still down")
    {
        arp.is_on = false;
        render(*plugin, 400);
        REQUIRE(render(*plugin, 40) > 1e-2f);
        release_note(*plugin);
    }
    render(*plugin, 400);
    REQUIRE(render(*plugin, 40) < 1e-4f);
}

TEST_CASE("Changing the glide time during a glide keeps values finite", "[engine]")
{
    LinearSmootherMinMax<0, 1> smoother;
    smoother.reset(48000, 10);
    smoother.reset_glide_countdown();
    // the time changes before the first tick
    smoother.reset_coefficients(48000, 20);

    bool good = true;
    for (float target : {1.f, 1.f, 0.25f})
    {
        for (int i = 0; i < 100; ++i)
        {
            const float value = smoother.glide_tick(target);
            good = good && value >= 0 && value <= 1;
        }
        smoother.reset_glide_countdown();
    }
    REQUIRE(good);
    for (int i = 0; i < 2000; ++i)
    {
        smoother.glide_tick(0.25f);
    }
    REQUIRE(smoother.get_last_value() == 0.25f);
}
