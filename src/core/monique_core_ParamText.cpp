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

#include "monique_core_ParamText.h"

#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>

#include <sst/basic-blocks/params/ParamMetadata.h>

#include "monique_core_Datastructures.h"
#include "monique_core_Parameters.h"

namespace monique_param_text
{
namespace
{
using pmd = sst::basic_blocks::params::ParamMetaData;
using Labels = std::unordered_map<int, std::string>;

pmd basic(const Parameter &param_)
{
    const auto &info = param_.get_info();
    return pmd()
        .withType(info.type == IS_FLOAT ? pmd::FLOAT : pmd::INT)
        .withRange(info.min_value, info.max_value)
        .withDefault(info.init_value)
        .withName(info.short_name.toStdString());
}

void set(Parameter &param_, const pmd &pmd_) { param_.pmd = std::make_unique<const pmd>(pmd_); }

void linear(Parameter &param_, const char *unit_, float scale_ = 1, float offset_ = 0,
            int decimals_ = 2)
{
    set(param_, basic(param_)
                    .withLinearScaleFormatting(unit_, scale_, offset_)
                    .withDecimalPlaces(decimals_));
}

void percent(Parameter &param_) { linear(param_, "%", 100); }

void pan(Parameter &param_)
{
    // a name replaces every value that would read the same
    constexpr float half_a_digit = 0.00005f / 2;
    set(param_, basic(param_)
                    .withLinearScaleFormatting("%", 100)
                    .withCustomValueDisplay("L", -1, half_a_digit)
                    .withCustomValueDisplay("C", 0, half_a_digit)
                    .withCustomValueDisplay("R", 1, half_a_digit));
}

template <typename Label> void labels(Parameter &param_, Label label_)
{
    Labels all;
    const auto &info = param_.get_info();
    for (int i = int(info.min_value); i <= int(info.max_value); ++i)
    {
        all[i] = juce::String(label_(i)).toStdString();
    }
    set(param_, basic(param_).withUnorderedMapFormatting(all));
}

// the same curve as get_env_ms and get_cutoff
pmd exponential(const Parameter &param_, float min_, float max_, const char *unit_)
{
    const float scale = max_ / 53.5982f;
    return basic(param_).withATwoToTheBPlusCPlusDFormatting(scale, 4 / std::log(2.0f), 0,
                                                            min_ - scale, unit_);
}

pmd milliseconds(const Parameter &param_)
{
    return exponential(param_, MIN_ENV_TIMES, MAX_ENV_TIMES, "ms");
}

void envelope(Parameter &attack_, Parameter &decay_, Parameter &sustain_, Parameter &sustain_time_,
              Parameter &release_, Parameter &shape_)
{
    set(attack_, milliseconds(attack_));
    set(decay_, milliseconds(decay_).withCustomMinDisplay("Off"));
    percent(sustain_);
    set(sustain_time_, milliseconds(sustain_time_).withCustomMaxDisplay("Off"));
    set(release_, milliseconds(release_));
    percent(shape_);
}

void envelope(ENVData &env_)
{
    envelope(env_.attack, env_.decay, env_.sustain, env_.sustain_time, env_.release, env_.shape);
    percent(env_.velosivity);
}

void lfo(Parameter &speed_, Parameter &wave_, Parameter &phase_)
{
    // only the values between steps need the tempo
    labels(speed_, [](int i) { return get_lfo_speed_multi_as_text(i, 0); });
    percent(wave_);
    percent(phase_);
}

juce::String delay_label(int i)
{
    // the sliders leave the 1 out to save room
    const juce::String text(delay_to_text(i, 0));
    return text.startsWith("/") ? "1" + text : text;
}

juce::String fine_offset_label(int i)
{
    static constexpr int steps[] = {0, 128, 96, 48, 32, 24};
    return i == 0 ? juce::String("Off") : (i < 0 ? "-1/" : "1/") + juce::String(steps[std::abs(i)]);
}

juce::String filter_label(int type_)
{
    switch (type_)
    {
    case LPF_2_PASS:
        return "Low Pass";
    case HPF:
        return "High Pass";
    case BPF:
        return "Band Pass";
    case HIGH_2_PASS:
        return "High Pass (old)";
    case PASS:
        return "Pass";
    case LPF:
        return "Low Pass (old)";
    default:
        return "Low Pass (older)";
    }
}

// both follow open_env_or_lfo_popup_by_midi
juce::String lfo_popup_label(int i)
{
    if (i >= 1 && i <= 4)
    {
        return "Morph " + juce::String(i);
    }
    return i >= 6 && i <= 8 ? "LFO " + juce::String(i - 5) : juce::String("Closed");
}
juce::String env_popup_label(int i)
{
    if (i >= 1 && i <= 9)
    {
        return "Filter " + juce::String((i - 1) / 3 + 1) + " Input " +
               juce::String((i - 1) % 3 + 1);
    }
    return i >= 11 && i <= 17 ? "EQ " + juce::String(i - 10) : juce::String("Closed");
}

juce::String shown(const pmd &pmd_, float value_)
{
    return juce::String(pmd_.valueToString(value_).value_or(""));
}

std::optional<float> read(const pmd &pmd_, const juce::String &text_)
{
    const auto text = text_.trim();
    // the library only reads its labels in the exact case
    for (const auto &label : pmd_.customValueLabelsWithAccuracy)
    {
        if (text.equalsIgnoreCase(juce::String(std::get<0>(label))))
        {
            return std::get<1>(label);
        }
    }
    if (pmd_.displayScale == pmd::UNORDERED_MAP)
    {
        // some names repeat, so take the first
        for (int i = int(pmd_.minVal); i <= int(pmd_.maxVal); ++i)
        {
            if (text.equalsIgnoreCase(shown(pmd_, i)))
            {
                return i;
            }
        }
        return {};
    }

    std::string error;
    const auto typed = text.toStdString();
    if (const auto value = pmd_.valueFromString(typed, error))
    {
        return *value;
    }

    // out of range, so ask again without one
    const auto number = sst::basic_blocks::mechanics::parseNumber(typed);
    if (!number)
    {
        return {};
    }
    const auto open = pmd(pmd_).withRange(-1e6f, 1e6f);
    const auto value = open.valueFromString(typed, error);
    if (!value || !std::isfinite(*value))
    {
        return *number < 0 ? pmd_.minVal : pmd_.maxVal;
    }
    return juce::jlimit(pmd_.minVal, pmd_.maxVal, *value);
}

const pmd &modulation_pmd()
{
    static const pmd amount = pmd().asPercentBipolar();
    return amount;
}
} // namespace

void describe_parameters(MoniqueSynthData &data_)
{
    // switches need nothing more than this
    for (auto *param : data_.get_atomateable_parameters())
    {
        const auto &info = param->get_info();
        if (info.type == IS_BOOL)
        {
            // hosts call these active, but they are saved as hold
            const bool inverted = info.is_inverted;
            labels(*param, [inverted](int i) { return bool(i) != inverted ? "On" : "Off"; });
        }
    }

    auto &fm = *data_.fm_osc_data;
    linear(fm.fm_freq, "x", 6, 2.01f);
    linear(fm.fm_swing, "Hz", 5);
    percent(fm.fm_shape);
    percent(fm.master_shift);

    for (auto *osc : data_.osc_datas)
    {
        constexpr float half_a_digit = 0.0005f / 3;
        set(osc->wave, basic(osc->wave)
                           .withLinearScaleFormatting("")
                           .withUnitSeparator("")
                           .withDecimalPlaces(3)
                           .withCustomValueDisplay("Sine", SINE, half_a_digit)
                           .withCustomValueDisplay("Saw", SAW, half_a_digit)
                           .withCustomValueDisplay("Square", SQUARE, half_a_digit)
                           .withCustomValueDisplay("Noise", NOICE, half_a_digit));
        percent(osc->fm_amount);
        linear(osc->tune, "semitones");
    }

    for (auto *filter : data_.filter_datas)
    {
        labels(filter->filter_type, filter_label);
        percent(filter->adsr_lfo_mix);
        percent(filter->distortion);
        set(filter->cutoff, exponential(filter->cutoff, MIN_CUTOFF, MAX_CUTOFF, "Hz"));
        percent(filter->resonance);
        percent(filter->output);
        pan(filter->pan);
        for (int i = 0; i != SUM_INPUTS_PER_FILTER; ++i)
        {
            percent(filter->input_sustains[i]);
            envelope(*filter->input_envs[i]);
        }
        envelope(*filter->env_data);
    }

    for (auto *lfo_data : data_.lfo_datas)
    {
        lfo(lfo_data->speed, lfo_data->wave, lfo_data->phase_shift);
    }
    for (auto *mfo_data : data_.mfo_datas)
    {
        lfo(mfo_data->speed, mfo_data->wave, mfo_data->phase_shift);
    }

    for (int i = 0; i != SUM_MORPHER_GROUPS; ++i)
    {
        percent(data_.morhp_states[i]);
        percent(data_.morhp_automation_power[i]);
        labels(data_.morhp_switch_states[i],
               [](int side) { return side == LEFT ? "Left" : "Right"; });
    }

    auto &arp = *data_.arp_sequencer_data;
    for (int i = 0; i != SUM_ENV_ARP_STEPS; ++i)
    {
        linear(arp.tune[i], "semitones");
        percent(arp.velocity[i]);
    }
    labels(arp.shuffle, [](int i) {
        return i ? juce::String(ArpSequencerData::shuffle_to_text(i)) : juce::String("Off");
    });
    labels(arp.speed_multi, [](int i) { return ArpSequencerData::speed_multi_to_text(i); });
    labels(arp.step_offset,
           [](int i) { return i ? juce::String(i) + "/16" : juce::String("Off"); });
    labels(arp.fine_offset, fine_offset_label);

    auto &eq = *data_.eq_data;
    for (int i = 0; i != SUM_EQ_BANDS; ++i)
    {
        percent(eq.velocity[i]);
        envelope(*eq.envs[i]);
    }
    percent(eq.bypass);

    percent(data_.reverb_data->room);
    percent(data_.reverb_data->width);
    percent(data_.reverb_data->dry_wet_mix);
    pan(data_.reverb_data->pan);
    percent(data_.chorus_data->modulation);
    pan(data_.chorus_data->pan);

    percent(data_.delay);
    pan(data_.delay_pan);
    labels(data_.delay_refexion, delay_label);
    labels(data_.delay_record_size, delay_label);
    percent(data_.delay_record_release);

    percent(data_.volume);
    percent(data_.effect_bypass);
    percent(data_.shape);
    percent(data_.distortion);
    envelope(*data_.env_data);

    linear(data_.speed, "BPM", 1, 0, 1);
    linear(data_.octave_offset, "octaves");
    linear(data_.note_offset, "semitones");
    linear(data_.glide, "ms", 500);
    linear(data_.velocity_glide_time, "ms");
    linear(data_.glide_motor_time, "ms");
    linear(data_.morph_motor_time, "ms");
    percent(data_.midi_pickup_offset);

    labels(data_.midi_lfo_popup, lfo_popup_label);
    lfo(data_.midi_lfo_speed, data_.midi_lfo_wave, data_.midi_lfo_offset);
    labels(data_.midi_env_popup, env_popup_label);
    envelope(data_.midi_env_attack, data_.midi_env_decay, data_.midi_env_sustain,
             data_.midi_env_sustain_time, data_.midi_env_release, data_.midi_env_shape);
}

juce::String to_text(const Parameter &param_, float value_)
{
    return param_.pmd ? shown(*param_.pmd, value_) : juce::String(value_);
}

std::optional<float> from_text(const Parameter &param_, const juce::String &text_)
{
    if (!param_.pmd)
    {
        return {};
    }
    if (const auto value = read(*param_.pmd, text_))
    {
        return value;
    }
    const auto &info = param_.get_info();
    if (info.type == IS_BOOL)
    {
        if (const auto number = sst::basic_blocks::mechanics::parseNumber(text_.toStdString()))
        {
            return (*number != 0) != info.is_inverted;
        }
    }
    return {};
}

juce::String modulation_to_text(float amount_) { return shown(modulation_pmd(), amount_); }

std::optional<float> modulation_from_text(const juce::String &text_)
{
    return read(modulation_pmd(), text_);
}
} // namespace monique_param_text
