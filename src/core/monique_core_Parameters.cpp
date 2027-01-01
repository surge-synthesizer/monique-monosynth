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

#include "App.h"

#include <sst/basic-blocks/params/ParamMetadata.h>

#include "monique_core_Datastructures.h"
#include "monique_core_Processor.h"

//==============================================================================
//==============================================================================
//==============================================================================
//==============================================================================
//==============================================================================
//==============================================================================
//==============================================================================
//==============================================================================
//==============================================================================
//==============================================================================
COLD ParameterListener::ParameterListener() noexcept {}
COLD ParameterListener::~ParameterListener() noexcept {}

//==============================================================================
//==============================================================================
//==============================================================================
COLD ParameterInfo::ParameterInfo(TYPES_DEF type_,

                                  const float min_value_, const float max_value_,
                                  const float init_value_, const float init_modulation_amount_,
                                  const int num_steps_, const juce::String &name_,
                                  const juce::String &short_name_) noexcept
    : type(type_),

      min_value(min_value_), max_value(max_value_), init_value(init_value_),
      factory_default_value(0), program_on_load_value(0),

      init_modulation_amount(init_modulation_amount_), factory_default_modulation_amount(0),
      program_on_load_modulation_amount(0),

      num_steps(num_steps_),

      name(name_), short_name(short_name_), is_inverted(false)
{
}

COLD ParameterInfo::~ParameterInfo() noexcept {}

//==============================================================================
//==============================================================================
//==============================================================================
COLD ParameterRuntimeInfo::ParameterRuntimeInfo() noexcept
    : my_smoother(nullptr), smoothing_is_enabled(true), current_modulation_amount(0),
      current_value_state(HAS_NO_VALUE_STATE), current_modulation_state(HAS_NO_VALUE_STATE),
      timeChanger(nullptr)
{
}

COLD ParameterRuntimeInfo::~ParameterRuntimeInfo() noexcept
{
    if (timeChanger)
    {
        timeChanger->forceStopAndKill();
        timeChanger = nullptr;
    }
}

//==============================================================================
//==============================================================================
//==============================================================================
COLD Parameter::Parameter(const float min_value_, const float max_value_, const float init_value_,
                          const int num_steps_, const juce::String &name_,
                          const juce::String &short_name_, const float init_modulation_amount_,
                          TYPES_DEF type_) noexcept
    : value(init_value_), modulation_amount(init_modulation_amount_),
      info(new ParameterInfo(type_, min_value_, max_value_, init_value_, init_modulation_amount_,
                             num_steps_, name_, short_name_)),
      runtime_info(new ParameterRuntimeInfo()),

      ignore_listener(nullptr),

      midi_control(new MIDIControl(this))
{
    always_value_listeners.minimiseStorageOverheads();
    value_listeners.minimiseStorageOverheads();
}

COLD Parameter::~Parameter() noexcept
{
    delete midi_control;
    delete runtime_info;
    delete info;
}

//==============================================================================
//==============================================================================
//==============================================================================
COLD BoolParameter::BoolParameter(const bool init_value_, const juce::String &name_,
                                  const juce::String &short_name_) noexcept
    : Parameter(MIN_MAX(false, true), float(init_value_), 1, name_, short_name_,

                HAS_NO_MODULATION, IS_BOOL)
{
}

COLD BoolParameter::~BoolParameter() noexcept {}

//==============================================================================
//==============================================================================
//==============================================================================
COLD IntParameter::IntParameter(const int min_value_, const int max_value_, const int init_value_,
                                const juce::String &name_, const juce::String &short_name_) noexcept
    : Parameter(MIN_MAX(min_value_, max_value_), float(init_value_), max_value_ - min_value_, name_,
                short_name_,

                HAS_NO_MODULATION, IS_INT)
{
}
COLD IntParameter::~IntParameter() noexcept {}

//==============================================================================
//==============================================================================
//==============================================================================
COLD ModulatedParameter::ModulatedParameter(const float min_value_, const float max_value_,
                                            const float init_value_, const int num_steps_,
                                            const juce::String &name_,
                                            const juce::String &short_name_,
                                            const float init_modulation_amount_) noexcept
    : Parameter(min_value_, max_value_, init_value_, num_steps_, name_, short_name_,
                init_modulation_amount_, IS_FLOAT)
{
}

COLD ModulatedParameter::~ModulatedParameter() noexcept {}

//==============================================================================
//==============================================================================
//==============================================================================
COLD ArrayOfParameters::ArrayOfParameters(const int num_parameters_,

                                          const float min_value_, const float max_value_,
                                          const float init_value_, const int num_steps_,

                                          const juce::String &owner_class_name_,
                                          const juce::String &short_owner_class_name_,
                                          const int owner_id_,

                                          const juce::String &param_name_,
                                          const juce::String &param_name_short_,

                                          bool create_human_id_) noexcept
    : size(num_parameters_)
{
    parameters = new Parameter *[size];
    for (int i = 0; i != size; ++i)
    {
        parameters[i] = new Parameter(
            MIN_MAX(min_value_, max_value_), init_value_, num_steps_,
            generate_param_name(owner_class_name_, owner_id_, param_name_, i),
            create_human_id_
                ? generate_short_human_name(short_owner_class_name_, owner_id_, param_name_short_,
                                            i)
                : generate_short_human_name(short_owner_class_name_, param_name_short_, i));
    }
}
COLD ArrayOfParameters::~ArrayOfParameters() noexcept
{
    for (int i = size - 1; i > -1; --i)
    {
        delete parameters[i];
    }
}
//==============================================================================
//==============================================================================
//==============================================================================
COLD ArrayOfBoolParameters::ArrayOfBoolParameters(const int num_parameters_,

                                                  const bool init_value_,

                                                  const juce::String &owner_class_name_,
                                                  const juce::String &short_owner_class_name_,
                                                  const int owner_id_,

                                                  const juce::String &param_name_,
                                                  const juce::String &param_name_short_,

                                                  bool create_human_id_) noexcept
    : size(num_parameters_)
{
    parameters = new BoolParameter *[size];
    for (int i = 0; i != size; ++i)
    {
        parameters[i] = new BoolParameter(
            init_value_, generate_param_name(owner_class_name_, owner_id_, param_name_, i),
            create_human_id_
                ? generate_short_human_name(short_owner_class_name_, owner_id_, param_name_short_,
                                            i)
                : generate_short_human_name(short_owner_class_name_, param_name_short_, i));
    }
}
COLD ArrayOfBoolParameters::~ArrayOfBoolParameters() noexcept
{
    for (int i = size - 1; i > -1; --i)
    {
        delete parameters[i];
    }
}
//==============================================================================
//==============================================================================
//==============================================================================
COLD ArrayOfIntParameters::ArrayOfIntParameters(const int num_parameters_,

                                                const int min_value_, const int max_value_,
                                                const int init_value_,

                                                const juce::String &owner_class_name_,
                                                const juce::String &short_owner_class_name_,
                                                const int owner_id_,

                                                const juce::String &param_name_,
                                                const juce::String &param_name_short_,

                                                bool create_human_id_) noexcept
    : size(num_parameters_)
{
    parameters = new IntParameter *[size];
    for (int i = 0; i != size; ++i)
    {
        parameters[i] = new IntParameter(
            MIN_MAX(min_value_, max_value_), init_value_,
            generate_param_name(owner_class_name_, owner_id_, param_name_, i),
            create_human_id_
                ? generate_short_human_name(short_owner_class_name_, owner_id_, param_name_short_,
                                            i)
                : generate_short_human_name(short_owner_class_name_, param_name_short_, i));
    }
}
COLD ArrayOfIntParameters::~ArrayOfIntParameters() noexcept
{
    for (int i = size - 1; i > -1; --i)
    {
        delete parameters[i];
    }
}

//==============================================================================
//==============================================================================
//==============================================================================
ChangeParamOverTime::ChangeParamOverTime(Parameter &param_, float target_value_,
                                         int time_in_ms_) noexcept
    : param(param_),

      sum_callbacks(time_in_ms_ / PARAM_CHANGE_INTERVAL_IN_MS),

      current_value(param_), target_value(target_value_),
      value_delta((target_value_ - current_value) / sum_callbacks),

      min(param_.get_info().min_value), max(param_.get_info().max_value)
{
    ChangeParamOverTime *current_time_changer = param_.get_runtime_info().timeChanger;
    if (current_time_changer != nullptr)
    {
        current_time_changer->forceStopAndKill();
    }
    param_.get_runtime_info().timeChanger = this;

    change();
    startTimer(PARAM_CHANGE_INTERVAL_IN_MS);
}
ChangeParamOverTime::~ChangeParamOverTime() noexcept {}

void ChangeParamOverTime::timerCallback()
{
    sum_callbacks--;

    if (sum_callbacks > 0)
    {
        change();
    }
    else
    {
        param.set_value_by_automation(target_value);
        forceStopAndKill();
        return;
    }
}
inline void ChangeParamOverTime::change() noexcept
{
    current_value += value_delta;
    if (current_value > max)
    {
        current_value = max;
    }
    else if (current_value < min)
    {
        current_value = min;
    }

    param.set_value_by_automation(current_value);
}

//==============================================================================
//==============================================================================
//==============================================================================

//==============================================================================
//==============================================================================
//==============================================================================

//==============================================================================
//==============================================================================
//==============================================================================

//==============================================================================
//==============================================================================
//==============================================================================

//==============================================================================
//==============================================================================
//==============================================================================

// ==============================================================================
MIDIControl::MIDIControl(Parameter *const owner_) : mapping(Mapping{-1, -1}), owner(owner_) {}
MIDIControl::~MIDIControl() {}

Parameter *MIDIControl::get_is_ctrl_version_of() const noexcept
{
    const int index = Mapping(mapping).ctrl_version_of;
    MoniqueAudioProcessor *const processor = audio_processor;
    if (index == -1 || !processor)
    {
        return nullptr;
    }
    return processor->get_synth_data()->get_all_parameters().getUnchecked(index);
}

void MIDIControl::clear()
{
    send_clear_feedback_only();
    mapping = Mapping{-1, -1};
}

bool MIDIControl::read_from_if_you_listen(int controller_number_, int controller_value_,
                                          float pickup_offset_) noexcept
{
    bool success = false;
    const auto [midi_number, ctrl_version_of] = Mapping(mapping);
    const bool is_ctrl_version = ctrl_version_of != -1;
    {
        if (midi_number == controller_number_ && controller_number_ < 128)
        {
            float value;
            if (controller_number_ == PITCHWHEEL_CC) // PitchWheel
            {
                value = 1.0f / float(0x3fff) * controller_value_;
            }
            else
            {
                value = 1.0f / 127.0f * controller_value_;
            }

            if (controller_value_ == 63)
            {
                value = 0.5;
            }
            if (controller_value_ == 62)
            {
                value = 1.0f / 125.66f * controller_value_;
            }

            if (type_of(owner) == IS_BOOL)
            {
                if (value > 0.5)
                {
                    owner->set_value(true);
                }
                else
                {
                    owner->set_value(false);
                }

                success = true;
            }
            else
            {
                if (is_in_ctrl_mode)
                {
                    if (is_ctrl_version)
                    {
                        float current_value = get_percent_value(owner);
                        // PICKUP
                        if (current_value + pickup_offset_ >= value &&
                            current_value - pickup_offset_ <= value)
                        {
                            set_percent_value(owner, value);
                            success = true;
                        }
                    }
                    else if (has_modulation(owner))
                    {
                        float current_modulation = owner->get_modulation_amount();
                        float new_modulation = value * 2.0f - 1.0f;
                        // PICKUP
                        if (current_modulation + pickup_offset_ > new_modulation &&
                            current_modulation - pickup_offset_ < new_modulation)
                        {
                            owner->set_modulation_amount(new_modulation);
                            success = true;
                        }
                    }
                }
                else
                {
                    if (!is_ctrl_version)
                    {
                        float current_value = get_percent_value(owner);
                        // PICKUP
                        if (current_value + pickup_offset_ >= value &&
                            current_value - pickup_offset_ <= value)
                        {
                            set_percent_value(owner, value);
                            success = true;
                        }
                    }
                }
            }
        }
        else if (midi_number == controller_number_)
        {
            if (type_of(owner) == IS_BOOL)
            {
                owner->set_value(!owner->get_value());
                success = true;
            }
        }
    }

    if (success)
    {
        send_standard_feedback();
    }

    return success;
}
void MIDIControl::train(int controller_number_, Parameter *const is_ctrl_version_of_,
                        MoniqueAudioProcessor *audio_processor_) noexcept
{
    send_clear_feedback_only();
    audio_processor = audio_processor_;
    mapping = Mapping{
        controller_number_,
        is_ctrl_version_of_
            ? audio_processor_->get_synth_data()->get_all_parameters().indexOf(is_ctrl_version_of_)
            : -1};
    send_feedback_only();
}

void MIDIControl::owner_value_changed() noexcept
{
    if (Parameter *const param = stands_in_for)
    {
        param->set_value(owner->get_value());
    }

    const bool is_ctrl_version = Mapping(mapping).ctrl_version_of != -1;
    if (is_ctrl_version == is_in_ctrl_mode)
    {
        send_standard_feedback();
    }
}
void MIDIControl::owner_modulation_changed() noexcept
{
    if (is_in_ctrl_mode)
    {
        send_modulation_feedback();
    }
}

void MIDIControl::send_feedback_only() const noexcept
{
    if (is_valid_trained())
    {
        const bool is_ctrl_version = Mapping(mapping).ctrl_version_of != -1;
        if (is_ctrl_version == is_in_ctrl_mode)
        {
            send_standard_feedback();
        }
        else if (is_in_ctrl_mode && has_modulation(owner))
        {
            send_modulation_feedback();
        }
    }
}
void MIDIControl::send_clear_feedback_only() const noexcept
{
    const int midi_number = get_midi_number();
    MoniqueAudioProcessor *const processor = audio_processor;
    if (midi_number != -1 && processor)
    {
        processor->clear_feedback_message(midi_number);
    }
}

void MIDIControl::set_ctrl_mode(bool mode_) noexcept
{
    is_in_ctrl_mode = mode_;

    send_feedback_only();
}

void MIDIControl::send_feedback(int value_) const noexcept
{
    const int midi_number = get_midi_number();
    MoniqueAudioProcessor *const processor = audio_processor;
    if (midi_number != -1 && processor)
    {
        processor->send_feedback_message(midi_number, value_);
    }
}
inline void MIDIControl::send_standard_feedback() const noexcept
{
    if (type_of(owner) != IS_BOOL)
    {
        send_feedback(std::floor(127.0f * get_percent_value(owner)));
    }
    else if (owner->get_info().is_inverted)
    {
        send_feedback(owner->get_value() ? 0 : 127);
    }
    else
    {
        send_feedback(owner->get_value() * 127);
    }
}
inline void MIDIControl::send_modulation_feedback() const noexcept
{
    send_feedback(std::floor(127.0f * (owner->get_modulation_amount() * 0.5f + 1.0f)));
}
// ==============================================================================
// ==============================================================================
// ==============================================================================
// ==============================================================================
COLD MIDIControlHandler::MIDIControlHandler(MoniqueAudioProcessor *const audio_processor_) noexcept
    : audio_processor(audio_processor_)
{
    clear();
}

COLD MIDIControlHandler::~MIDIControlHandler() noexcept {}

// ==============================================================================
void MIDIControlHandler::toggle_midi_learn() noexcept
{
    const bool was_on = learn_mode;
    clear();
    learn_mode = !was_on;
}

void MIDIControlHandler::set_learn_param(Parameter *param_, Parameter *ctrl_param_) noexcept
{
    const auto &params = audio_processor->get_synth_data()->get_all_parameters();
    learn_mode = true;
    candidate = Candidate{params.indexOf(param_), ctrl_param_ ? params.indexOf(ctrl_param_) : -1};
}
Parameter *MIDIControlHandler::is_learning() const noexcept
{
    const int index = candidate.load().param;
    return index == -1
               ? nullptr
               : audio_processor->get_synth_data()->get_all_parameters().getUnchecked(index);
}
bool MIDIControlHandler::learn_controller(int controller_number_) noexcept
{
    const auto [index, ctrl_index] = candidate.exchange(NO_CANDIDATE);
    if (index == -1)
    {
        return false;
    }

    const auto &params = audio_processor->get_synth_data()->get_all_parameters();
    Parameter *const learned = params.getUnchecked(index);

    // one controller moves one control
    for (Parameter *const param : params)
    {
        if (param != learned && param->midi_control->is_listen_to(controller_number_) &&
            MIDIControl::Mapping(param->midi_control->mapping).ctrl_version_of != index)
        {
            param->midi_control->clear();
        }
    }

    learned->midi_control->train(controller_number_, nullptr, audio_processor);
    if (ctrl_index != -1)
    {
        params.getUnchecked(ctrl_index)
            ->midi_control->train(controller_number_, learned, audio_processor);
    }
    return true;
}
void MIDIControlHandler::clear() noexcept
{
    learn_mode = false;
    candidate = NO_CANDIDATE;
}
