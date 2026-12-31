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

#ifndef MONO_PARAMETER_H_INCLUDED
#define MONO_PARAMETER_H_INCLUDED

#include <cmath>
#include <memory>

#include "App.h"
#include "monique_core_SharedValue.h"

namespace sst::basic_blocks::params
{
struct ParamMetaData;
}

// ==============================================================================
// ==============================================================================
// ==============================================================================
enum
{
    HAS_NO_MODULATION = -9999
};

// ==============================================================================
enum TYPES_DEF
{
    IS_FLOAT = 0,
    IS_BOOL = 1,
    IS_INT = 2,
    UNKNOWN_TYPE = 3,
};

//==============================================================================
//==============================================================================
//==============================================================================
class Parameter;
class ParameterListener
{
    friend class Parameter;
    virtual void parameter_value_changed(Parameter *) noexcept {}
    virtual void parameter_value_changed_by_automation(Parameter *) noexcept {}
    virtual void parameter_value_changed_always_notification(Parameter *) noexcept {}
    virtual void parameter_value_on_load_changed(Parameter *) noexcept {}
    virtual void parameter_modulation_value_changed(Parameter *) noexcept {}

  protected:
    COLD ParameterListener() noexcept;
    COLD ~ParameterListener() noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParameterListener)
};

// ==============================================================================
// ==============================================================================
// ==============================================================================
class ChangeParamOverTime;
class SmoothedParameter;
struct ParameterInfo
{
    const TYPES_DEF type;

    const float min_value;
    const float max_value;
    const float init_value;

    float factory_default_value;
    float program_on_load_value;

    const float init_modulation_amount;
    float factory_default_modulation_amount;
    float program_on_load_modulation_amount;

    const int num_steps;

    const juce::String name;
    const juce::String short_name;

    // HACK
    bool is_inverted;

  private:
    // ==============================================================================
    friend class Parameter;
#define MIN_MAX(min_, max_) min_, max_ /* HELPER MACRO TO MAKE CTOR ARGUMENTS MORE READABLE */
    COLD ParameterInfo(const TYPES_DEF type_, const float min_value_, const float max_value_,
                       const float init_value_, const float init_modulation_amount_,
                       const int num_steps_, const juce::String &name_,
                       const juce::String &short_name_) noexcept;
    COLD ~ParameterInfo() noexcept;

  private:
    // ==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParameterInfo)
};

// ==============================================================================
// ==============================================================================
// ==============================================================================
#define HAS_NO_VALUE_STATE -9999
class ParameterRuntimeInfo
{
  public:
    SmoothedParameter *my_smoother;
    SharedValue<bool> smoothing_is_enabled;

    // ==============================================================================
    inline void set_last_modulation_amount(float current_modulation_amount_) noexcept
    {
        current_modulation_amount = current_modulation_amount_;
    }
    inline float get_last_modulation_amount() const noexcept { return current_modulation_amount; }
    inline void set_last_value_state(float current_value_state_) noexcept
    {
        current_value_state = current_value_state_;
    }
    inline float get_last_value_state() const noexcept { return current_value_state; }
    inline void set_last_modulation_state(float current_modulation_state_) noexcept
    {
        current_modulation_state = current_modulation_state_;
    }
    inline float get_last_modulation_state() const noexcept { return current_modulation_state; }

  private:
    // audio writes these, the sliders show them
    SharedValue<float> current_modulation_amount;
    SharedValue<float> current_value_state;
    SharedValue<float> current_modulation_state;

  private:
    // ==============================================================================
    friend class Parameter;
    COLD ParameterRuntimeInfo() noexcept;
    COLD ~ParameterRuntimeInfo() noexcept;

  private:
    // ==============================================================================
    friend class ChangeParamOverTime;
    ChangeParamOverTime *timeChanger;

  public:
    inline void stop_time_change() const noexcept; // see below ChangeParamOverTime

  private:
    // ==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParameterRuntimeInfo)
};

// ==============================================================================
// ==============================================================================
// ==============================================================================
#define SNAP_TO_ZERO_AMOUNT 0.00001f
static inline float snap_to_zero(float x_) noexcept
{
    if (x_ < SNAP_TO_ZERO_AMOUNT && x_ > -SNAP_TO_ZERO_AMOUNT)
    {
        x_ = 0;
    }

    return x_;
}
static inline float snap_to_max(float x_, float max_) noexcept
{
    if (x_ > max_ - SNAP_TO_ZERO_AMOUNT)
    {
        x_ = max_;
    }

    return x_;
}
static inline float snap_to_min(float x_, float min_) noexcept
{
    if (x_ < min_ + SNAP_TO_ZERO_AMOUNT)
    {
        x_ = min_;
    }

    return x_;
}

// ==============================================================================
// ==============================================================================
// ==============================================================================
// TODO is it more performant to have the listerner functions not inlined in the param class?
// -> e.g. move to info?
class MIDIControl;
static inline void write_parameter_to_file(juce::XmlElement &xml_,
                                           const Parameter *param_) noexcept;
static inline void read_parameter_from_file(const juce::XmlElement &xml_,
                                            Parameter *param_) noexcept;
class Parameter
{
  public:
    // ==============================================================================
    // GETTER
    inline operator float() const noexcept { return value; }
    inline float get_value() const noexcept { return value; }

  protected:
    // ASSUME THE MEMORY GOES LINEAR FORWARD AND THE GETTER IS THE MOST USED FUNCTION
    SharedValue<float> value;

  private:
    // IF YOU GET AN COMPILE ERROR YOU SHOULD TAKE A LOOK AT BoolParameter or IntParameter
    // inline operator bool() const noexcept = delete;
    // inline operator int() const noexcept = delete;

  public:
    // ==============================================================================
    // HELPER
    inline bool operator==(float value_) const noexcept { return value == value_; }
    inline bool operator==(int value_) const noexcept { return value == float(value_); }
    inline const Parameter *ptr() const noexcept { return this; }
    inline Parameter *ptr() noexcept { return this; }

  public:
    // ==============================================================================
    // SETTER
    virtual inline void set_value(float value_) noexcept
    {
        value_ = snap_to_min(snap_to_max(snap_to_zero(value_), info->max_value), info->min_value);
        if (value != value_)
        {
            if (value_ > info->max_value)
            {
                value_ = info->max_value;
            }
            else if (value_ < info->min_value)
            {
                value_ = info->min_value;
            }
            value = value_;
            notify_value_listeners();
        }
    }
    inline float operator=(float value_) noexcept
    {
        set_value(value_);
        return value;
    }
    inline float operator=(const Parameter &other_) noexcept
    {
        if (this != &other_)
        {
            set_value(other_.value);
        }
        return value;
    }
    virtual inline void set_value_without_notification(float value_) noexcept
    {
        value_ = snap_to_zero(value_);
        if (value != value_)
        {
            if (value_ > info->max_value)
            {
                value_ = info->max_value;
            }
            else if (value_ < info->min_value)
            {
                value_ = info->min_value;
            }
            value = value_;
            notify_always_value_listeners();
        }
    }
    virtual inline void set_value_by_automation(float value_) noexcept
    {
        value_ = snap_to_zero(value_);
        if (value != value_)
        {
            if (value_ > info->max_value)
            {
                value_ = info->max_value;
            }
            else if (value_ < info->min_value)
            {
                value_ = info->min_value;
            }
            value = value_;
            notify_value_listeners_by_automation();
        }
    }
    virtual inline void set_value_on_load(float value_) noexcept
    {
        value_ = snap_to_zero(value_);
        // if( value != value_ )
        {
            if (value_ > info->max_value)
            {
                value_ = info->max_value;
            }
            else if (value_ < info->min_value)
            {
                value_ = info->min_value;
            }
            value = value_;
        }
    }

  public:
    // ==============================================================================
    // MODULATOR (OPTIONAL PARAMETER)
    inline float get_modulation_amount() const noexcept { return modulation_amount; }

  protected:
    // MODULATION AMOUNT GOES MIN AND MAX FROM -1 to 1
    SharedValue<float> modulation_amount;

  public:
    // ==============================================================================
    // MODULATOR (OPTIONAL PARAMETER)
    inline void set_modulation_amount(float modulation_amount_) noexcept
    {
        modulation_amount_ = snap_to_zero(modulation_amount_);
        if (modulation_amount != modulation_amount_)
        {
            if (modulation_amount_ > 1)
            {
                modulation_amount_ = 1;
            }
            else if (modulation_amount_ < -1)
            {
                modulation_amount_ = -1;
            }

            modulation_amount = modulation_amount_;
            notify_modulation_value_listeners();
        }
    }
    inline void set_modulation_amount_without_notification(float modulation_amount_) noexcept
    {
        modulation_amount_ = snap_to_zero(modulation_amount_);
        if (modulation_amount != modulation_amount_)
        {
            if (modulation_amount_ > 1)
            {
                modulation_amount_ = 1;
            }
            else if (modulation_amount_ < -1)
            {
                modulation_amount_ = -1;
            }

            modulation_amount = modulation_amount_;
        }
    }

  public:
    // ==============================================================================
    // INFO
    inline const ParameterInfo &get_info() const noexcept { return *info; }

  protected:
    const ParameterInfo *const info;

  public:
    // ==============================================================================
    // RUNTIME INFO
    inline const ParameterRuntimeInfo &get_runtime_info() const noexcept { return *runtime_info; }
    inline ParameterRuntimeInfo &get_runtime_info() noexcept { return *runtime_info; }

  protected:
    ParameterRuntimeInfo *const runtime_info;

  protected:
    // ==============================================================================
    // OBSERVABLE
    juce::Array<ParameterListener *> value_listeners;
    juce::Array<ParameterListener *> always_value_listeners;
    SharedValue<const ParameterListener *> ignore_listener;

  public:
    // REGISTRATIONS
    inline void register_listener(ParameterListener *listener_) noexcept;
    inline void register_always_listener(ParameterListener *listener_) noexcept;
    inline void remove_listener(const ParameterListener *listener_) noexcept;
    inline void add_ignore_feedback(const ParameterListener *listener_) noexcept
    {
        ignore_listener = listener_;
    }
    inline void remove_ignore_feedback(const ParameterListener *listener_) noexcept
    {
        ignore_listener = nullptr;
    };

  public:
    // NOT THREAD SAVE IF YOU ADD LISTENERS AT RUNTIME
    // NOTIFICATIONS
    inline void notify_value_listeners() noexcept;

  protected:
    inline void notify_value_listeners_by_automation() noexcept;
    inline void notify_always_value_listeners() noexcept;
    friend void read_parameter_from_file(const juce::XmlElement &, Parameter *) noexcept;
    inline void notify_on_load_value_listeners() noexcept;
    inline void notify_modulation_value_listeners() noexcept;

  public:
    // ==============================================================================
    // MIFI
    // TODO OWN THREAD NOTIFICATION HANDLER E.G. FOR MIDI
    MIDIControl *const midi_control;

    // how to show and read the value, see monique_param_text
    std::unique_ptr<const sst::basic_blocks::params::ParamMetaData> pmd;

  public:
    // ==============================================================================
    // NOTE: the parameter is designed to live for a long time (app start to end and ctors may need
    // some more power as usual)
    COLD Parameter(const float min_value_, const float max_value_, const float init_value_,
                   const int num_steps_, const juce::String &name_, const juce::String &short_name_,
                   const float init_modulation_amount_ = HAS_NO_MODULATION,
                   TYPES_DEF = IS_FLOAT) noexcept;
    COLD ~Parameter() noexcept;

  private:
    // ==============================================================================
    MONO_NOT_CTOR_COPYABLE(Parameter)
    MONO_NOT_MOVE_COPY_OPERATOR(Parameter)
    JUCE_LEAK_DETECTOR(Parameter)
};

// ==============================================================================
inline void Parameter::register_listener(ParameterListener *listener_) noexcept
{
    if (!value_listeners.contains(listener_))
    {
        value_listeners.add(listener_);

        value_listeners.minimiseStorageOverheads();
    }
}
inline void Parameter::register_always_listener(ParameterListener *listener_) noexcept
{
    if (!always_value_listeners.contains(listener_))
    {
        always_value_listeners.add(listener_);
        value_listeners.add(listener_);

        always_value_listeners.minimiseStorageOverheads();
        value_listeners.minimiseStorageOverheads();
    }
}
inline void Parameter::remove_listener(const ParameterListener *listener_) noexcept
{
    always_value_listeners.removeFirstMatchingValue(const_cast<ParameterListener *>(listener_));
    value_listeners.removeFirstMatchingValue(const_cast<ParameterListener *>(listener_));

    always_value_listeners.minimiseStorageOverheads();
    value_listeners.minimiseStorageOverheads();
}

// ==============================================================================
inline void Parameter::notify_value_listeners() noexcept
{
    for (int i = 0; i != value_listeners.size(); ++i)
    {
        ParameterListener *listener = value_listeners.getUnchecked(i);
        if (listener != ignore_listener)
        {
            listener->parameter_value_changed(this);
        }
    }
}
inline void Parameter::notify_value_listeners_by_automation() noexcept
{
    for (int i = 0; i != value_listeners.size(); ++i)
    {
        ParameterListener *listener = value_listeners.getUnchecked(i);
        if (listener != ignore_listener)
        {
            listener->parameter_value_changed_by_automation(this);
        }
    }
}
inline void Parameter::notify_always_value_listeners() noexcept
{
    for (int i = 0; i != always_value_listeners.size(); ++i)
    {
        ParameterListener *listener = value_listeners.getUnchecked(i);
        if (listener != ignore_listener)
        {
            listener->parameter_value_changed_always_notification(this);
        }
    }
}
inline void Parameter::notify_on_load_value_listeners() noexcept
{
    for (int i = 0; i != value_listeners.size(); ++i)
    {
        ParameterListener *listener = value_listeners.getUnchecked(i);
        if (listener != ignore_listener)
        {
            listener->parameter_value_on_load_changed(this);
        }
    }
}
inline void Parameter::notify_modulation_value_listeners() noexcept
{
    for (int i = 0; i != value_listeners.size(); ++i)
    {
        ParameterListener *listener = value_listeners.getUnchecked(i);
        if (listener != ignore_listener)
        {
            listener->parameter_modulation_value_changed(this);
        }
    }
}

// ==============================================================================
// ==============================================================================
// ==============================================================================
class BoolParameter : public Parameter
{
  public:
    // ==============================================================================
    // GETTER
    inline bool operator^=(bool) noexcept
    {
        Parameter::set_value(!bool(value));
        return bool(value);
    }
    inline operator bool() const noexcept { return bool(value); }

  public:
    // ==============================================================================
    // HELPER
    inline bool operator==(bool value_) const noexcept { return bool(value) == value_; }
    inline const BoolParameter *bool_ptr() const noexcept { return this; }
    inline BoolParameter *bool_ptr() noexcept { return this; }

  public:
    // ==============================================================================
    // SETTER
    inline void set_value(float value_) noexcept override
    {
        value_ = bool(value_);
        if (value != value_)
        {
            value = value_;
            notify_value_listeners();
        }
    }
    inline void set_value_without_notification(float value_) noexcept override
    {
        value_ = bool(value_);
        if (value != value_)
        {
            value = value_;
            notify_always_value_listeners();
        }
    }
    inline void set_value_by_automation(float value_) noexcept override
    {
        value_ = bool(value_);
        if (value != value_)
        {
            value = value_;
            notify_value_listeners_by_automation();
        }
    }
    inline void set_value_on_load(float value_) noexcept override { value = int(value_); }

    inline bool operator=(const bool value_) noexcept
    {
        Parameter::set_value(value_);
        return bool(value);
    }
    inline bool operator=(const BoolParameter &other_) noexcept
    {
        return Parameter::operator=(other_.value);
    }

  private:
    // IF YOU GET AN COMPILE ERROR, YOU HAVE USED THE WRONG PARAM
    inline operator float() const noexcept = delete;
    inline operator int() const noexcept = delete;

    // ASSIGN FLOAT TO BOOL?
    inline bool operator=(const Parameter &other_) noexcept = delete;

  public:
    COLD BoolParameter(const bool init_value_, const juce::String &name_,
                       const juce::String &short_name_) noexcept;
    COLD ~BoolParameter() noexcept;

  private:
    // ==============================================================================
    MONO_NOT_CTOR_COPYABLE(BoolParameter)
    MONO_NOT_MOVE_COPY_OPERATOR(BoolParameter)
    JUCE_LEAK_DETECTOR(BoolParameter)
};
// ==============================================================================
// ==============================================================================
// ==============================================================================
// TODO notifications
class IntParameter : public Parameter
{
  public:
    // ==============================================================================
    // GETTER
    inline operator int() const noexcept { return int(value); }

  public:
    // ==============================================================================
    // HELPER
    inline int operator==(int value_) const noexcept { return int(value) == value_; }
    inline const IntParameter *int_ptr() const noexcept { return this; }
    inline IntParameter *int_ptr() noexcept { return this; }

  public:
    // ==============================================================================
    // SETTER
    inline void set_value(float value_) noexcept override
    {
        value_ = int(value_);
        if (value != value_)
        {
            if (value_ > info->max_value)
            {
                value_ = info->max_value;
            }
            else if (value_ < info->min_value)
            {
                value_ = info->min_value;
            }
            value = value_;
            notify_value_listeners();
        }
    }
    inline void set_value_without_notification(float value_) noexcept override
    {
        value_ = int(value_);
        if (value != value_)
        {
            if (value_ > info->max_value)
            {
                value_ = info->max_value;
            }
            else if (value_ < info->min_value)
            {
                value_ = info->min_value;
            }
            value = value_;
            notify_always_value_listeners();
        }
    }
    inline void set_value_by_automation(float value_) noexcept override
    {
        value_ = int(value_);
        if (value != value_)
        {
            if (value_ > info->max_value)
            {
                value_ = info->max_value;
            }
            else if (value_ < info->min_value)
            {
                value_ = info->min_value;
            }
            value = value_;
            notify_value_listeners_by_automation();
        }
    }
    inline void set_value_on_load(float value_) noexcept override
    {
        value_ = int(value_);
        // if( value != value_ )
        {
            if (value_ > info->max_value)
            {
                value_ = info->max_value;
            }
            else if (value_ < info->min_value)
            {
                value_ = info->min_value;
            }
            value = value_;
        }
    }

    inline int operator=(int value_) noexcept
    {
        set_value(value_);
        return int(value);
    }
    inline int operator=(const IntParameter &other_) noexcept
    {
        set_value(other_.value);
        return int(value);
    }

  private:
    // IF YOU GET AN COMPILE ERROR, YOU HAVE USED THE WRONG PARAM
    inline operator float() const noexcept = delete;
    // inline operator bool() const noexcept = delete;

    // ASSIGN FLOAT TO INT?
    inline bool operator=(const Parameter &other_) noexcept = delete;

  public:
    COLD IntParameter(const int min_value_, const int max_value_, const int init_value_,
                      const juce::String &name_, const juce::String &short_name_) noexcept;
    COLD ~IntParameter() noexcept;

  private:
    // ==============================================================================
    MONO_NOT_CTOR_COPYABLE(IntParameter)
    MONO_NOT_MOVE_COPY_OPERATOR(IntParameter)
    JUCE_LEAK_DETECTOR(IntParameter)
};

// ==============================================================================
// ==============================================================================
// ==============================================================================
class ModulatedParameter : public Parameter
{
  public:
    COLD ModulatedParameter(const float min_value_, const float max_value_, const float init_value_,
                            const int num_steps_, const juce::String &name_,
                            const juce::String &short_name_,
                            const float init_modulation_amount_) noexcept;
    COLD ~ModulatedParameter() noexcept;

    JUCE_LEAK_DETECTOR(ModulatedParameter)
};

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
class ArrayOfParameters
{
    const int size;
    Parameter **parameters;

  public:
#if DEBUG
#define DEBUG_CHECK_ARRAY_RANGE(x)                                                                 \
    if (x >= size)                                                                                 \
    {                                                                                              \
        std::cout << "ERROR: ARRAY ACCESS OUT OF RANGE" << std::endl;                              \
    }
#else
#define DEBUG_CHECK_ARRAY_RANGE(x)
#endif
    inline Parameter &operator[](int index_) noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }
    inline Parameter &get(int index_) const noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }
    inline const Parameter &operator[](int index_) const noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }
    inline const Parameter &get(int index_) noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }

  public:
    COLD ArrayOfParameters(const int num_parameters_,

                           const float min_value_, const float max_value_, const float init_value_,
                           const int num_steps_,

                           const juce::String &owner_class_name_,
                           const juce::String &short_owner_class_name_, const int owner_id_,

                           const juce::String &param_name_, const juce::String &param_name_short_,
                           bool create_human_id_ = true) noexcept;
    COLD ~ArrayOfParameters() noexcept;

  private:
    // ==============================================================================
    MONO_NOT_CTOR_COPYABLE(ArrayOfParameters)
    MONO_NOT_MOVE_COPY_OPERATOR(ArrayOfParameters)
    JUCE_LEAK_DETECTOR(ArrayOfParameters)
};

//==============================================================================
//==============================================================================
//==============================================================================
class ArrayOfBoolParameters
{
    const int size;
    BoolParameter **parameters;

  public:
    inline BoolParameter &operator[](int index_) noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }
    inline BoolParameter &get(int index_) const noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }
    inline const BoolParameter &operator[](int index_) const noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }
    inline const BoolParameter &get(int index_) noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }

  public:
    COLD ArrayOfBoolParameters(const int num_parameters_,

                               const bool init_value_,

                               const juce::String &owner_class_name_,
                               const juce::String &short_owner_class_name_, const int owner_id_,

                               const juce::String &param_name_,
                               const juce::String &param_name_short_,
                               bool create_human_id_ = true) noexcept;
    COLD ~ArrayOfBoolParameters() noexcept;

  private:
    // ==============================================================================
    MONO_NOT_CTOR_COPYABLE(ArrayOfBoolParameters)
    MONO_NOT_MOVE_COPY_OPERATOR(ArrayOfBoolParameters)
    JUCE_LEAK_DETECTOR(ArrayOfBoolParameters)
};

//==============================================================================
//==============================================================================
//==============================================================================
class ArrayOfIntParameters
{
    const int size;
    IntParameter **parameters;

  public:
    inline IntParameter &operator[](int index_) noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }
    inline IntParameter &get(int index_) const noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }
    inline const IntParameter &operator[](int index_) const noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }
    inline const IntParameter &get(int index_) noexcept
    {
        DEBUG_CHECK_ARRAY_RANGE(index_);
        return *parameters[index_];
    }

  public:
    COLD ArrayOfIntParameters(const int num_parameters_,

                              const int min_value_, const int max_value_, const int init_value_,

                              const juce::String &owner_class_name_,
                              const juce::String &short_owner_class_name_, const int owner_id_,

                              const juce::String &param_name_,
                              const juce::String &param_name_short_,
                              bool create_human_id_ = true) noexcept;
    COLD ~ArrayOfIntParameters() noexcept;

  private:
    // ==============================================================================
    MONO_NOT_CTOR_COPYABLE(ArrayOfIntParameters)
    MONO_NOT_MOVE_COPY_OPERATOR(ArrayOfIntParameters)
    JUCE_LEAK_DETECTOR(ArrayOfIntParameters)
};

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
#define PARAM_CHANGE_INTERVAL_IN_MS 20
class ChangeParamOverTime
    : public juce::Timer // TODO TIME SLICED THREAD ( DONT START HUNDREDS OF TIMERS!)
{
    Parameter &param;

    int sum_callbacks;

    float current_value;
    const float target_value;
    const float value_delta;
    const float min;
    const float max;

    // ==============================================================================
    ChangeParamOverTime(Parameter &param_, float target_value_, int time_in_ms_) noexcept;
    ~ChangeParamOverTime() noexcept;

    // ==============================================================================
    void timerCallback() override;
    inline void change() noexcept;

    friend class ParameterRuntimeInfo;
    inline void forceStopAndKill() noexcept;

  public:
    // ==============================================================================
    static inline void execute(Parameter &param_, float target_value_, int time_in_ms_) noexcept
    {
        new ChangeParamOverTime(param_, target_value_, time_in_ms_);
    }

  private:
    // ==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChangeParamOverTime)
};

inline void ChangeParamOverTime::forceStopAndKill() noexcept
{
    stopTimer();
    if (param.get_runtime_info().timeChanger == this)
    {
        param.get_runtime_info().timeChanger = nullptr;
    }

    delete this;
    return;
}

//==============================================================================
inline void ParameterRuntimeInfo::stop_time_change() const noexcept
{
    if (timeChanger)
    {
        timeChanger->forceStopAndKill();
    }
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
// PLUGIN PARAMETER SUPPORT
static inline float get_percent_value(const Parameter *param_) noexcept
{
    const ParameterInfo &info = param_->get_info();
    const float min = info.min_value;
    const float max = info.max_value;
    const float value = param_->get_value();

    return 1.0f / (max - min) * (value - min);
}

//==============================================================================
// the value the engine really uses at this position
static inline float value_at_percent(const Parameter *param_, float value_in_percent_) noexcept
{
    const ParameterInfo &info = param_->get_info();
    const float min = info.min_value;
    const float max = info.max_value;
    const float value = (max - min) * value_in_percent_ + min;

    if (info.type == IS_BOOL)
    {
        return bool(value);
    }
    if (info.type == IS_INT)
    {
        // a position is rarely exact, and just below a whole number is still that number
        const float nearest = std::round(value);
        return std::abs(value - nearest) < 0.01f ? nearest : std::trunc(value);
    }
    return snap_to_min(snap_to_max(snap_to_zero(value), max), min);
}
static inline void set_percent_value(Parameter *param_, float value_in_percent_) noexcept
{
    param_->set_value(value_at_percent(param_, value_in_percent_));
}
static inline void set_percent_value_without_notification(Parameter *param_,
                                                          float value_in_percent_) noexcept
{
    const ParameterInfo &info = param_->get_info();
    const float min = info.min_value;
    const float max = info.max_value;

    param_->set_value_without_notification((max - min) * value_in_percent_ + min);
}

//==============================================================================
static inline float get_percent_default_value(const Parameter *param_) noexcept
{
    const ParameterInfo &info = param_->get_info();
    return 1.0f / (info.max_value - info.min_value) * (info.init_value - info.min_value);
}

//==============================================================================
static inline int get_num_steps(const Parameter *param_) noexcept
{
    return param_->get_info().num_steps;
}

//==============================================================================
static inline bool has_modulation(const Parameter *param_) noexcept
{
    return param_->get_modulation_amount() != HAS_NO_MODULATION;
}

//==============================================================================
static inline float get_percent_default_modulation_value(const Parameter *param_) noexcept
{
    return param_->get_info().init_modulation_amount;
}

//==============================================================================
static inline float get_last_modulation_amount(const Parameter *param_) noexcept
{
    return param_->get_runtime_info().get_last_modulation_amount();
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
// operator*
static inline float operator*(const Parameter &param_, const int value_) noexcept
{
    return param_.get_value() * value_;
}
static inline float operator*(const Parameter &param_, const float value_) noexcept
{
    return param_.get_value() * value_;
}
static inline float operator*(const Parameter &param_, const double value_) noexcept
{
    return param_.get_value() * value_;
}
static inline float operator*(const int value_, const Parameter &param_) noexcept
{
    return param_.get_value() * value_;
}
static inline float operator*(const float value_, const Parameter &param_) noexcept
{
    return param_.get_value() * value_;
}
static inline float operator*(const double value_, const Parameter &param_) noexcept
{
    return param_.get_value() * value_;
}
static inline float operator*(const Parameter &param_lh_, const Parameter &param_rh_) noexcept
{
    return param_lh_.get_value() * param_rh_.get_value();
}

// operator+
static inline float operator+(const Parameter &param_, const int value_) noexcept
{
    return param_.get_value() + value_;
}
static inline float operator+(const Parameter &param_, const float value_) noexcept
{
    return param_.get_value() + value_;
}
static inline float operator+(const Parameter &param_, const double value_) noexcept
{
    return param_.get_value() + value_;
}
static inline float operator+(const int value_, const Parameter &param_) noexcept
{
    return param_.get_value() + value_;
}
static inline float operator+(const float value_, const Parameter &param_) noexcept
{
    return param_.get_value() + value_;
}
static inline float operator+(const double value_, const Parameter &param_) noexcept
{
    return param_.get_value() + value_;
}
static inline float operator+(const Parameter &param_lh_, const Parameter &param_rh_) noexcept
{
    return param_lh_.get_value() + param_rh_.get_value();
}

// operator!=
static inline bool operator!=(const bool value_, const BoolParameter &param_rh_) noexcept
{
    return value_ != bool(param_rh_.get_value());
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
// BUILD NAME HELPERS
COLD static inline juce::String generate_param_name(const juce::String &owner_class, int owner_id_,
                                                    const juce::String &param_name_,
                                                    int param_id_) noexcept
{
    return owner_class + juce::String("_") + juce::String(owner_id_) + juce::String("_") +
           param_name_ + juce::String("_") + juce::String(param_id_);
}
COLD static inline juce::String generate_param_name(const juce::String &owner_class, int owner_id_,
                                                    const juce::String &param_name_) noexcept
{
    return owner_class + juce::String("_") + juce::String(owner_id_) + juce::String("_") +
           param_name_;
}
COLD static inline juce::String generate_short_human_name(const juce::String &owner_class,
                                                          int owner_id_,
                                                          const juce::String &param_name_) noexcept
{
    return owner_class + juce::String("_") + juce::String(owner_id_ + 1) + juce::String("_") +
           param_name_;
}
COLD static inline juce::String generate_short_human_name(const juce::String &owner_class,
                                                          const juce::String &param_name_) noexcept
{
    return owner_class + juce::String("_") + juce::String("_") + param_name_;
}
COLD static inline juce::String generate_short_human_name(const juce::String &param_name_) noexcept
{
    return param_name_;
}
COLD static inline juce::String generate_short_human_name(const juce::String &owner_class,
                                                          const juce::String &param_name_,
                                                          int param_id_) noexcept
{
    return owner_class + juce::String("_") + param_name_ + juce::String("_") +
           juce::String(param_id_ + 1);
}
COLD static inline juce::String generate_short_human_name(const juce::String &owner_class,
                                                          int owner_id_,
                                                          const juce::String &param_name_,
                                                          int param_id_) noexcept
{
    return owner_class + juce::String("_") + juce::String(owner_id_ + 1) + juce::String("_") +
           param_name_ + juce::String("_") + juce::String(param_id_ + 1);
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
// FILE IO
static inline void write_parameter_to_file(juce::XmlElement &xml_, const Parameter *param_) noexcept
{
    const float value = param_->get_value();
    const ParameterInfo &info = param_->get_info();
    if (value != info.init_value)
    {
        xml_.setAttribute(info.name, value);
    }

    if (has_modulation(param_))
    {
        float modulation_amount = param_->get_modulation_amount();
        if (param_->get_modulation_amount() != info.init_modulation_amount)
        {
            xml_.setAttribute(info.name + juce::String("_mod"), modulation_amount);
        }
    }
}
static inline void read_parameter_from_file(const juce::XmlElement &xml_,
                                            Parameter *param_) noexcept
{
    bool success = false;
    const ParameterInfo &info = param_->get_info();
    {
        float new_value = xml_.getDoubleAttribute(info.name, info.init_value);
        {
            const float max_value = info.max_value;
            if (new_value > max_value)
            {
                new_value = max_value;
            }
            else if (new_value < info.min_value)
            {
                new_value = info.min_value;
            }

            param_->set_value_on_load(new_value);
            success = true;
        }
    }

    if (has_modulation(param_))
    {
        float new_modulation_amount =
            xml_.getDoubleAttribute(info.name + juce::String("_mod"), info.init_modulation_amount);
        param_->set_modulation_amount_without_notification(new_modulation_amount);
        success = true;
    }

    if (success)
    {
        param_->notify_on_load_value_listeners();
    }
}
static inline void read_parameter_factory_default_from_file(const juce::XmlElement &xml_,
                                                            Parameter *param_) noexcept
{
    const ParameterInfo &info = param_->get_info();
    {
        float new_value = xml_.getDoubleAttribute(info.name, info.init_value);
        {
            const float max_value = info.max_value;
            if (new_value > max_value)
            {
                new_value = max_value;
            }
            else if (new_value < info.min_value)
            {
                new_value = info.min_value;
            }
            const_cast<ParameterInfo &>(param_->get_info()).factory_default_value = new_value;
        }
    }

    if (has_modulation(param_))
    {
        float new_modulation_amount =
            xml_.getDoubleAttribute(info.name + juce::String("_mod"), info.init_modulation_amount);
        const_cast<ParameterInfo &>(param_->get_info()).factory_default_modulation_amount =
            new_modulation_amount;
    }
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
// TYPIFICATION
static inline TYPES_DEF type_of(const Parameter *param_) noexcept
{
    return param_->get_info().type;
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
// TOGGLE / SWITCH / INVERT
// IF YOU HAVE AN FLOT OR INT YOU WILL GET MAX OR MIN - DEPENDING ON THE CURRENT STATE
// IF YOU HAVE AN BOOL::FALSE YOO WILL GET BOOL::TRUE
static inline void toggle(Parameter *param_) noexcept
{
    if (type_of(param_) == TYPES_DEF::IS_BOOL)
        param_->set_value(!bool(param_->get_value()));
}
static inline void min_max_switch(Parameter *param_) noexcept
{
    const ParameterInfo &info = param_->get_info();
    const float min(info.min_value);
    param_->set_value(param_->get_value() != min ? min : info.max_value);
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
class MoniqueAudioProcessor;
class MIDIControl : ParameterListener
{
  public:
    // TODO use from mono_audiodevicemanager
    // TODO only register listener if is trained!
    enum TYPES
    {
        NOT_SET = -1,
        NOTE = 1,
        CC = 0
    };

  private:
    friend class MIDIControlHandler;
    friend class Parameter;
    int midi_number; // NOTES OR CC
    juce::String is_ctrl_version_of_name;
    bool is_in_ctrl_mode;
    Parameter *const owner;
    MoniqueAudioProcessor *audio_processor;

  public:
    int get_midi_number() const noexcept { return midi_number; }
    const juce::String &get_is_ctrl_version_of_name() const noexcept
    {
        return is_ctrl_version_of_name;
    }
    bool is_listen_to(int controller_number_) const noexcept
    {
        return controller_number_ == midi_number;
    }
    bool read_from_if_you_listen(int controller_number_, int controller_value_,
                                 float pickup_offset_) noexcept;
    bool train(int controller_number_, Parameter *const is_ctrl_version_of_,
               MoniqueAudioProcessor *audio_processor) noexcept;
    bool train(int controller_number_, juce::String is_ctrl_version_of_name_,
               MoniqueAudioProcessor *audio_processor) noexcept;
    bool is_valid_trained() const noexcept
    {
        return midi_number != -1 && audio_processor != nullptr;
    }
    void send_feedback_only() const noexcept;
    void send_clear_feedback_only() const noexcept;

    void set_ctrl_mode(bool mode_) noexcept;
    bool get_ctrl_mode() const noexcept { return is_in_ctrl_mode; }

  private:
    // FEEDBACK
    void start_listen_for_feedback() noexcept;
    void stop_listen_for_feedback() noexcept;
    void parameter_value_changed(Parameter *param_) noexcept override;
    void parameter_value_changed_by_automation(Parameter *param_) noexcept override;
    void parameter_value_on_load_changed(Parameter *param_) noexcept override;
    void parameter_modulation_value_changed(Parameter *param_) noexcept override;

    void send_standard_feedback() const noexcept;
    void send_modulation_feedback() const noexcept;

  public:
    COLD MIDIControl(Parameter *const owner_);
    COLD ~MIDIControl();

    void clear();

    JUCE_LEAK_DETECTOR(MIDIControl)
};

class UiLookAndFeel;
class MIDIControlHandler
{
    UiLookAndFeel *const ui_look_and_feel;
    MoniqueAudioProcessor *const audio_processor;

    bool is_activated_and_waiting_for_param;
    Parameter *learning_param;
    Parameter *learning_ctrl_param;

    juce::Array<juce::Component *> learning_comps;
    juce::Array<MIDIControl *> trained_midi_ctrls_;
    void add_trained(MIDIControl *midi_ctrl_) noexcept { trained_midi_ctrls_.add(midi_ctrl_); }
    void remove_trained(MIDIControl *midi_ctrl_) noexcept
    {
        trained_midi_ctrls_.removeFirstMatchingValue(midi_ctrl_);
    }
    friend class MIDIControl;
    MIDIControl *get_trained(juce::String &for_first_name_) noexcept
    {
        for (int i = 0; i != trained_midi_ctrls_.size(); ++i)
        {
            MIDIControl *midi_control = trained_midi_ctrls_.getUnchecked(i);
            if (midi_control->is_ctrl_version_of_name == for_first_name_)
            {
                return midi_control;
            }
        }

        return nullptr;
    }

  public:
    void toggle_midi_learn() noexcept;
    bool is_waiting_for_param() const noexcept;
    void set_learn_param(Parameter *param_) noexcept;
    void set_learn_width_ctrl_param(Parameter *param_, Parameter *ctrl_param_,
                                    juce::Component *comp_) noexcept;
    void set_learn_param(Parameter *param_, juce::Component *comp_) noexcept;
    void set_learn_param(Parameter *param_, juce::Array<juce::Component *> comps_) noexcept;
    Parameter *is_learning() const noexcept;

    bool handle_incoming_message(int controller_number_) noexcept;
    void clear() noexcept;

  private:
    friend class MoniqueAudioProcessor;
    friend struct juce::ContainerDeletePolicy<MIDIControlHandler>;

  public:
    COLD MIDIControlHandler(UiLookAndFeel *look_and_feel_,
                            MoniqueAudioProcessor *const audio_processor_) noexcept;
    COLD ~MIDIControlHandler() noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MIDIControlHandler)
};

inline bool MIDIControlHandler::is_waiting_for_param() const noexcept
{
    return is_activated_and_waiting_for_param;
}

#include "ui/monique_ui_LookAndFeel.h"
#define IS_MIDI_LEARN                                                                              \
    midi_control_handler->is_waiting_for_param() || midi_control_handler->is_learning()

#define IF_MIDI_LEARN__HANDLE(param)                                                               \
    if (IS_MIDI_LEARN)                                                                             \
    {                                                                                              \
        midi_control_handler->set_learn_param(param);                                              \
    }
#define IF_MIDI_LEARN__HANDLE__AND_UPDATE_COMPONENT(param, component_)                             \
    if (IS_MIDI_LEARN)                                                                             \
    {                                                                                              \
        midi_control_handler->set_learn_param(param, component_);                                  \
    }
#define IF_MIDI_LEARN__HANDLE_TWO_PARAMS__AND_UPDATE_COMPONENT(param, param_ctrl, component_)      \
    if (IS_MIDI_LEARN)                                                                             \
    {                                                                                              \
        midi_control_handler->set_learn_width_ctrl_param(param, param_ctrl, component_);           \
    }
#define SET_COMPONENT_TO_MIDI_LEARN(comp, ui_look_and_feel_)                                       \
    {                                                                                              \
        juce::MessageManagerLock mmLock;                                                           \
        ui_look_and_feel_->midi_learn_comp = comp;                                                 \
        comp->repaint();                                                                           \
    }
#define UNSET_COMPONENT_MIDI_LEARN(comp, ui_look_and_feel_)                                        \
    {                                                                                              \
        juce::MessageManagerLock mmLock;                                                           \
        ui_look_and_feel_->midi_learn_comp = nullptr;                                              \
        comp->repaint();                                                                           \
    }

//==============================================================================
//==============================================================================
//==============================================================================
// FILE IO (MIDI)
static inline void write_midi_to(juce::XmlElement &xml_, const Parameter *param_) noexcept
{
    const ParameterInfo &info = param_->get_info();
    if (param_->midi_control->get_midi_number() != -1)
    {
        xml_.setAttribute(info.name + "_MIDI_NR", param_->midi_control->get_midi_number());
    }
    if (param_->midi_control->get_is_ctrl_version_of_name() != "")
    {
        xml_.setAttribute(info.name + "_MIDI_CTRL",
                          param_->midi_control->get_is_ctrl_version_of_name());
    }
}
static inline void read_midi_from(const juce::XmlElement &xml_, Parameter *param_,
                                  MoniqueAudioProcessor *midi_device_manager_) noexcept
{
    const ParameterInfo &info = param_->get_info();
    const int number = xml_.getIntAttribute(info.name + "_MIDI_NR", -1);
    if (number != -1)
    {
        const juce::String ctrl = xml_.getStringAttribute(info.name + "_MIDI_CTRL", "");
        param_->midi_control->train(number, ctrl, midi_device_manager_);
    }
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
class LinearSmoother
{
  protected:
    float currentValue, target, step, lastValue;
    int countdown, stepsToTarget;
    bool option;

  public:
    //==========================================================================
    inline float tick() noexcept
    {
        if (countdown > 0)
        {
            if (--countdown < 1)
            {
                currentValue = target;
                lastValue = currentValue;
            }
            else
            {
                currentValue += step;
                lastValue = currentValue;
            }
        }

        return lastValue;
    }
    inline bool is_up_to_date() const noexcept { return countdown == 0; }
    //==========================================================================
    inline float get_last_value() const noexcept { return lastValue; }
    inline float get_target_value() const noexcept { return target; }
    //==========================================================================
    inline void set_value(float newValue) noexcept
    {
        if (target != newValue)
        {
            target = newValue;
            countdown = stepsToTarget;
            step = (target - currentValue) / countdown;
        }
    }

    //==============================================================================
    inline void reset(float sampleRate, float fade_in_ms_) noexcept
    {
        stepsToTarget = int(msToSamplesFast(fade_in_ms_, sampleRate));
        currentValue = target;
        countdown = 0;
    }
    inline void reset_coefficients(float sampleRate, float fade_in_ms_) noexcept
    {
        stepsToTarget = int(msToSamplesFast(fade_in_ms_, sampleRate));
    }

    //==============================================================================
    inline void set_info_flag(bool state_) noexcept { option = state_; }
    inline bool get_info_flag() const noexcept { return option; }

  public:
    //==============================================================================
    COLD LinearSmoother(float init_state_ = 0) noexcept
        : currentValue(init_state_), target(init_state_), step(0), lastValue(init_state_),
          countdown(-1), stepsToTarget(0), option(false)
    {
    }

    COLD ~LinearSmoother() noexcept {}

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LinearSmoother)
};
//==============================================================================
//==============================================================================
//==============================================================================
template <int min = 0, int max = 1> class LinearSmootherMinMax : public LinearSmoother
{
    int glide_countdown;

  public:
    //==============================================================================
    inline float tick() noexcept
    {
        if (countdown > 0)
        {
            if (--countdown < 1)
            {
                currentValue = target;
                lastValue = currentValue;
            }
            else
            {
                currentValue += step;
                lastValue = currentValue;
            }

            if (lastValue > max)
            {
                lastValue = max;
            }
            else if (lastValue < min)
            {
                lastValue = min;
            }
        }

        return lastValue;
    }

    inline float glide_tick(float to_value) noexcept
    {
        if (glide_countdown > 0)
        {
            if (stepsToTarget == glide_countdown)
            {
                countdown = glide_countdown;
            }

            if (target != to_value)
            {
                target = to_value;
                step = (target - currentValue) / countdown;
            }

            --glide_countdown;
            LinearSmootherMinMax::tick();
        }
        else
        {
            currentValue = to_value;
            lastValue = currentValue;
        }

        return lastValue;
    }

    inline void reset_glide_countdown() noexcept { glide_countdown = stepsToTarget; }

    //==============================================================================
    COLD LinearSmootherMinMax(float init_state_ = 0) noexcept
        : LinearSmoother(init_state_), glide_countdown(-1)
    {
    }
    COLD ~LinearSmootherMinMax() noexcept {}

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LinearSmootherMinMax)
};

#endif
