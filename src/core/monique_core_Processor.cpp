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

#include "monique_core_Processor.h"

#include "monique_core_Datastructures.h"
#include "monique_core_HostParameters.h"
#include "monique_core_Synth.h"
#include "ui/monique_ui_AmpPainter.h"
#include "ui/monique_ui_LookAndFeel.h"
#include "ui/monique_ui_MainWindow.h"
#include "ui/monique_ui_Refresher.h"
#include "ui/monique_ui_SegmentedMeter.h"
#include <sst/plugininfra/version_information.h>

#include <memory>

//==============================================================================
//==============================================================================
//==============================================================================
COLD juce::AudioProcessorEditor *MoniqueAudioProcessor::createEditor()
{
    if (!ui_refresher)
    {
        ui_refresher = std::make_unique<Monique_Ui_Refresher>(
            this, ui_look_and_feel.get(), midi_control_handler.get(), synth_data, voice);
    }

    return new Monique_Ui_Mainwindow(ui_refresher.get());
}
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new MoniqueAudioProcessor(); }

//==============================================================================
//==============================================================================
//==============================================================================
#define CLOCKS_TO_SMOOTH (4) //(24 / 6)
class ClockSmoothBuffer : RuntimeListener
{
    int pos;
    float buffer[CLOCKS_TO_SMOOTH];
    float sum;

  public:
    //==========================================================================
    inline void add(float val_) noexcept
    {
        sum -= buffer[pos];
        buffer[pos] = val_;
        sum += val_;

        if (++pos == CLOCKS_TO_SMOOTH)
        {
            pos = 0;
        }
    }
    inline float add_and_get_average(float val_) noexcept
    {
        add(val_);
        return get_average();
    }
    inline float get_average() const noexcept { return sum * (1.0 / CLOCKS_TO_SMOOTH); }
    inline void reset(float value_) noexcept
    {
        sum = 0;
        for (int i = 0; i != CLOCKS_TO_SMOOTH; ++i)
        {
            buffer[i] = value_;
            sum += value_;
        }
    }

    void sample_rate_or_block_changed() noexcept override
    {
        // TODO
    }

  public:
    //==========================================================================
    COLD ClockSmoothBuffer(RuntimeNotifyer *const notifyer_)
        : RuntimeListener(notifyer_), pos(0), sum(0)
    {
        reset(0);
    }
    COLD ~ClockSmoothBuffer() {}

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ClockSmoothBuffer)
};

//==============================================================================
//==============================================================================
//==============================================================================
static inline void crash_handler(void *)
{
    /*
       A void() function type, used by setApplicationCrashHandler().
       typedef void (*CrashHandlerFunction)();
    */
    juce::File folder = GET_ROOT_FOLDER();
    folder = juce::File(folder.getFullPathName() + PROJECT_FOLDER);
    folder.createDirectory();
    juce::File report(folder.getFullPathName() + juce::String("/crash_log.txt"));
    report.appendText(juce::String("\n\n\n") + juce::String(juce::Time::getMillisecondCounter()));
    report.appendText(juce::SystemStats::getStackBacktrace());
}

struct MoniqueAudioProcessor::standalone_features : public juce::Timer
{
    juce::AudioProcessorPlayer player;
    bool audio_is_successful_initalized = false;

    std::unique_ptr<ClockSmoothBuffer> clock_smoother;
    std::int64_t last_clock_sample = 0;
    std::int64_t last_step_sample = 0;

    bool received_a_clock_in_time = false;
    int connection_missed_counter = 0;

    RuntimeInfo *runtime_info = nullptr;

    juce::CriticalSection block_lock;

    void set_audio_offline() noexcept { block_lock.enter(); }

    void set_audio_online() noexcept { block_lock.exit(); }

    void timerCallback()
    {
        jassert(runtime_info);

        if (runtime_info->standalone_features_pimpl->is_extern_synced)
        {
            if (!received_a_clock_in_time)
            {
                connection_missed_counter++;
                if (connection_missed_counter > 14)
                {
                    runtime_info->standalone_features_pimpl->is_extern_synced = false;
                }
            }
            else
            {
                connection_missed_counter = 0;
                received_a_clock_in_time = false;
            }
        }
        else
        {
            juce::Timer::stopTimer();
            return;
        }
    }
};

static void order_and_name_parameters(juce::Array<Parameter *> &params_)
{
    juce::Array<Parameter *> ordered;
    for (const auto &entry : host_parameter_entries)
    {
        for (Parameter *param : params_)
        {
            if (param->get_info().name == entry.name)
            {
                const_cast<juce::String &>(param->get_info().short_name) = entry.short_name;
                ordered.add(param);
                break;
            }
        }
    }
    params_.swapWith(ordered);
}

COLD MoniqueAudioProcessor::MoniqueAudioProcessor() noexcept
    : mono_AudioDeviceManager(new RuntimeNotifyer()), stored_note(-1), stored_velocity(0),
      peak_meter(nullptr), force_sample_rate_update(true), sampleReader(nullptr), samplePosition(0),
      lastBlockTime(0), restore_time(-1), amp_painter(nullptr),
      AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    juce::SystemStats::setApplicationCrashHandler(&crash_handler);

    scoped_shared_global_settings = get_shared_status();
    scoped_shared_ENV_clipboard = get_shared_ENV_clipboard();
    scoped_shared_LFO_clipboard = get_shared_LFO_clipboard();
    scoped_shared_ENV_clipboard_has_data = has_ENV_clipboard_data();
    scoped_shared_LFO_clipboard_has_data = has_LFO_clipboard_data();

    if (is_standalone())
    {
        standalone_features_pimpl = std::make_unique<MoniqueAudioProcessor::standalone_features>();
        standalone_features_pimpl->clock_smoother =
            std::make_unique<ClockSmoothBuffer>(runtime_notifyer);
    }

    DBG("MONIQUE: init core");
    DBG("MONIQUE: version - " << sst::plugininfra::VersionInformation::project_version_and_hash
                              << " built at " << sst::plugininfra::VersionInformation::build_date
                              << " " << sst::plugininfra::VersionInformation::build_time);

    {
        // const MessageManagerLock mmLock;

        ui_look_and_feel = std::make_unique<UiLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel(ui_look_and_feel.get());
        midi_control_handler = std::make_unique<MIDIControlHandler>(ui_look_and_feel.get(), this);
    }

    info = std::make_unique<RuntimeInfo>();
    if (is_standalone())
    {
        standalone_features_pimpl->runtime_info = info.get();
    }
    data_buffer = std::make_unique<DataBuffer>(1);
    synth_data = new MoniqueSynthData(MASTER, ui_look_and_feel.get(), this, runtime_notifyer,
                                      info.get(), data_buffer.get());
    ui_look_and_feel->set_synth_data(synth_data);
    voice = new MoniqueSynthesiserVoice(this, synth_data, runtime_notifyer, info.get(),
                                        data_buffer.get());
    synth_data->voice = voice;
    synth = new MoniqueSynthesizer(synth_data, voice, new MoniqueSynthesiserSound(),
                                   midi_control_handler.get());

    DBG("MONIQUE: init load last project and settings");

    if (is_standalone())
    {
        synth_data->load_default();
    }

    synth_data->load_settings();
    synth_data->read_midi();

    if (is_standalone())
    {
        synth_data->load(true);
    }
    else
    {
        synth_data->load_default();
    }

    order_and_name_parameters(synth_data->get_atomateable_parameters());

    if (is_plugin())
    {
        init_automatable_parameters();
    }

#ifdef JUCE_IOS
    /*
if( audio_is_successful_initalized = (initialiseWithDefaultDevices(0,2) == "" ? true : false) )
{
    AudioDeviceManager::AudioDeviceSetup setup;
    getAudioDeviceSetup(setup);
    //std::cout << setup.bufferSize << " " << setup.sampleRate << std::endl;
    setup.bufferSize = 1024;
    setup.sampleRate = 44100/2;
    setPlayConfigDetails ( 0,2, setup.sampleRate, setup.bufferSize );
    addAudioCallback (&player);
    player.setProcessor (this);

    prepareToPlay( setup.sampleRate, setup.bufferSize );
}
    */
#else
#if IS_STANDALONE_WITH_OWN_AUDIO_MANAGER_AND_MIDI_HANDLING
    if (audio_is_successful_initalized = (mono_AudioDeviceManager::read() == ""))
    {
        AudioDeviceManager::AudioDeviceSetup setup;
        getAudioDeviceSetup(setup);
        setPlayConfigDetails(0, 2, setup.sampleRate, setup.bufferSize);
        addAudioCallback(&player);
        player.setProcessor(this);

        prepareToPlay(setup.sampleRate, setup.bufferSize);
    }
#endif
#endif

    DBG("init done");
}

COLD MoniqueAudioProcessor::~MoniqueAudioProcessor() noexcept
{
    clear_feedback_and_shutdown();

    if (is_standalone())
    {
        standalone_features_pimpl->clock_smoother.reset();
        standalone_features_pimpl->runtime_info = nullptr;
    }
    else
    {
        for (Parameter *param : synth_data->get_atomateable_parameters())
        {
            param->remove_listener(this);
        }
    }

    synth_data->save_midi();
    synth_data->save_settings();

    ui_look_and_feel->clear_synth_data();
    synth->removeVoice(0);
    delete synth;
    delete synth_data;

    ui_refresher = nullptr;
    midi_control_handler = nullptr;
    ui_look_and_feel = nullptr;
    data_buffer = nullptr;
    info = nullptr;
}

//==============================================================================
//==============================================================================
//==============================================================================
void MoniqueAudioProcessor::set_peak_meter(Monique_Ui_SegmentedMeter *peak_meter_) noexcept
{
    juce::ScopedLock locked(peak_meter_lock);
    peak_meter = peak_meter_;
}
void MoniqueAudioProcessor::clear_peak_meter() noexcept
{
    juce::ScopedLock locked(peak_meter_lock);
    peak_meter = nullptr;
}

//==============================================================================
//==============================================================================
//==============================================================================
void MoniqueAudioProcessor::processBlock(juce::AudioSampleBuffer &buffer_,
                                         juce::MidiBuffer &midi_messages_)
{
    voice->bypass_smoother.set_value(true);
    process(buffer_, midi_messages_, false);
}
void MoniqueAudioProcessor::processBlockBypassed(juce::AudioSampleBuffer &buffer_,
                                                 juce::MidiBuffer &midi_messages_)
{
    voice->bypass_smoother.set_value(false);
    process(buffer_, midi_messages_, true);
}
void MoniqueAudioProcessor::reset_pending_notes() { synth->reset_note_down_store(); }
void MoniqueAudioProcessor::process(juce::AudioSampleBuffer &buffer_,
                                    juce::MidiBuffer &midi_messages_, bool bypassed_)
{
    if (is_standalone())
    {
        if (!standalone_features_pimpl->block_lock.tryEnter())
        {
            return;
        }
    }

    if (buffer_.getNumChannels() < 1)
    {
        return;
    }

    if (sample_rate != getSampleRate() || getBlockSize() != block_size)
    {
        prepareToPlay(getSampleRate(), getBlockSize());
    }

    if (synth_data->tuning)
    {
        synth_data->tuning->updateMTSESPStatus();
    }

    const int num_samples = buffer_.getNumSamples();
    buffer_.clear();

    const std::int64_t last_samples_since_start = current_pos_info.timeInSamples;
    const bool was_playing = current_pos_info.isPlaying;

    bool seems_to_record = false;

    if (is_standalone())
    {
        static auto did_render_once = false;
        if (!did_render_once)
        {
            current_pos_info.resetToDefault();
            did_render_once = true;
        }
        current_pos_info.timeSigNumerator = 4;
        current_pos_info.timeSigDenominator = 4;
        current_pos_info.isPlaying = true;
        current_pos_info.isRecording = false;
    }

    if (is_standalone() || getPlayHead())
    {
        if (is_standalone() || getPlayHead()->getCurrentPosition(current_pos_info))
        {
#ifdef JUCE_IOS
            bool iosViaMIDIClock = true;
            // FIX FOR STANDALONE AND PLUGIN TRANSPORT
            if (getPlayHead() != nullptr)
            {
                if (getPlayHead()->getCurrentPosition(current_pos_info))
                {
                    iosViaMIDIClock = false;
                }
            }
#endif

            if (current_pos_info.isLooping)
            {
                if (last_samples_since_start != 0) // DO NOT USE AT THE START
                {
                    current_pos_info.timeInSamples = last_samples_since_start;
                }
            }
        }
        // if( current_pos_info.timeInSamples + num_samples >= 0 ) //&&
        // current_pos_info.isPlaying )
        {
            if (is_standalone())
            {
                auto &info_standalone_features = *info->standalone_features_pimpl;

                // +++++ SYNC BLOCK EXTERN MIDI
                {
                    // CLEAN LAST BLOCK
                    // FOR SECURITy REMOVE INVALID OLD STEPS
                    juce::OwnedArray<Step> &steps_in_block(info_standalone_features.steps_in_block);
                    if (steps_in_block.size())
                    {
                        while (steps_in_block.getFirst()->at_absolute_sample <
                               current_pos_info.timeInSamples)
                        {
                            steps_in_block.remove(0, true);

                            if (!steps_in_block.size())
                            {
                                break;
                            }
                        }
                    }
                    info_standalone_features.clock_sync_information.clear();

                    // GET THE MESSAGES
                    juce::MidiBuffer sync_messages;
                    // get_sync_input_messages( sync_messages, num_samples );

                    // RUN THE LOOP AND PROCESS THE MESSAGES
                    const bool is_synced(synth_data->sync);
                    if (is_synced) // TODOO
                    {
                        juce::MidiBuffer::Iterator message_iter(sync_messages);
                        juce::MidiMessage input_midi_message;
                        int sample_position = 0;

                        const double speed_multiplyer = ArpSequencerData::speed_multi_to_value(
                            synth_data->arp_sequencer_data->speed_multi);
                        static constexpr int clocks_per_step = 6;
                        static constexpr int clocks_per_beat = 24;
                        static constexpr int clocks_per_bar = 96;

                        while (message_iter.getNextEvent(input_midi_message, sample_position))
                        {
                            const std::int64_t abs_event_time_in_samples =
                                current_pos_info.timeInSamples + sample_position;
#ifdef JUCE_IOS
                            if (iosViaMIDIClock)
#endif
                                // CLOCK
                                if (input_midi_message.isMidiClock())
                                {
                                    standalone_features_pimpl->stopTimer();
                                    standalone_features_pimpl->received_a_clock_in_time = true;
                                    info_standalone_features.is_extern_synced = true;
                                    info_standalone_features.clock_sync_information.add_clock(
                                        sample_position,
                                        abs_event_time_in_samples -
                                            standalone_features_pimpl->last_clock_sample);

                                    const int clock_in_bar =
                                        info_standalone_features.clock_counter.clock();
                                    const int clock_absolute =
                                        info_standalone_features.clock_counter.clock_absolut();
                                    const int is_step =
                                        info_standalone_features.clock_counter.is_step();

                                    if (is_step)
                                    {
                                        const std::int64_t current_samples_per_step =
                                            abs_event_time_in_samples -
                                            standalone_features_pimpl->last_step_sample;
                                        standalone_features_pimpl->last_step_sample =
                                            abs_event_time_in_samples;

                                        // UPDATE SPEED INFO (should be used for ui)
                                        {
                                            int samples_per_beat = current_samples_per_step * 4;
                                            double ms_per_beat =
                                                samplesToMs(samples_per_beat, sample_rate);
                                            if (ms_per_beat < 1)
                                            {
                                                ms_per_beat = 1;
                                            }
                                            current_pos_info.bpm =
                                                standalone_features_pimpl->clock_smoother
                                                    ->add_and_get_average((60.0f * 1000) /
                                                                          ms_per_beat);
                                        }
                                    }

                                    // X 1
                                    bool success = false;
                                    if (speed_multiplyer == 1)
                                    {
                                        if (clock_absolute > 0)
                                        {
                                            if (clock_absolute % clocks_per_step == 0)
                                            {
                                                info_standalone_features.steps_in_block.add(
                                                    new Step(clock_absolute / clocks_per_step,
                                                             abs_event_time_in_samples + 1,
                                                             abs_event_time_in_samples -
                                                                 standalone_features_pimpl
                                                                     ->last_clock_sample));
                                                success = true;
                                            }
                                        }
                                        else
                                        {
                                            info_standalone_features.steps_in_block.add(
                                                new Step(0, abs_event_time_in_samples + 1, 0));
                                            success = true;
                                        }
                                    }
                                    //  X > 1 // WIRD LANGSAMER
                                    else if (speed_multiplyer > 1)
                                    {
                                        int sum_generate_sub_clocks_per_clock = speed_multiplyer;
                                        const double current_samples_per_clock =
                                            double(abs_event_time_in_samples -
                                                   standalone_features_pimpl->last_clock_sample) /
                                            speed_multiplyer;
                                        int clock_id = clock_in_bar * speed_multiplyer;
                                        for (int i = 0; i != speed_multiplyer; ++i)
                                        {
                                            if (clock_id > 0)
                                            {
                                                int tmp_clock_id = ((clock_id + i) % 96);
                                                if (tmp_clock_id % clocks_per_step == 0)
                                                {
                                                    info_standalone_features.steps_in_block.add(
                                                        new Step(tmp_clock_id / clocks_per_step,
                                                                 abs_event_time_in_samples +
                                                                     current_samples_per_clock * i +
                                                                     1,
                                                                 current_samples_per_clock));

                                                    success = true;
                                                }
                                            }
                                            else
                                            {
                                                info_standalone_features.steps_in_block.add(
                                                    new Step(0, abs_event_time_in_samples + 1, 0));
                                                success = true;
                                            }
                                        }
                                    }
                                    // X < 1 // WIRD SCHNELLER
                                    else
                                    {
                                        if (clock_absolute > 0)
                                        {
                                            const double speed_multiplyer__ =
                                                1.0 / speed_multiplyer;

                                            const double factor =
                                                speed_multiplyer__ * clocks_per_step;
                                            const double faster_clocks_per_bar =
                                                speed_multiplyer__ * clocks_per_bar;
                                            const double faster_clocks_semi_absolut =
                                                fmod(clock_absolute, faster_clocks_per_bar);
                                            if (fmod(faster_clocks_semi_absolut, factor) == 0)
                                            {
                                                info_standalone_features.steps_in_block.add(
                                                    new Step(faster_clocks_semi_absolut / factor,
                                                             abs_event_time_in_samples + 1,
                                                             (abs_event_time_in_samples -
                                                              standalone_features_pimpl
                                                                  ->last_clock_sample) *
                                                                 speed_multiplyer__));

                                                success = true;
                                            }
                                        }
                                        else
                                        {
                                            info_standalone_features.steps_in_block.add(
                                                new Step(0, abs_event_time_in_samples + 1, 0));
                                        }
                                    }

                                    standalone_features_pimpl->last_clock_sample =
                                        abs_event_time_in_samples;

                                    info_standalone_features.clock_counter++;
                                    standalone_features_pimpl->startTimer(100);
                                }
                                // SYNC START
                                else if (input_midi_message.isMidiStart())
                                {
                                    info_standalone_features.clock_counter.reset();
                                    info_standalone_features.steps_in_block.clearQuick(true);
                                    info_standalone_features.is_running = true;
                                    info_standalone_features.is_extern_synced = true;

                                    standalone_features_pimpl->last_clock_sample =
                                        standalone_features_pimpl->last_clock_sample -
                                        abs_event_time_in_samples;
                                    standalone_features_pimpl->last_step_sample =
                                        standalone_features_pimpl->last_step_sample -
                                        abs_event_time_in_samples;
                                    current_pos_info.timeInSamples =
                                        standalone_features_pimpl->last_clock_sample;

                                    DBG("START");
                                }
                                // SYNC STOP
                                else if (input_midi_message.isMidiStop())
                                {
                                    juce::MidiMessage notes_off = juce::MidiMessage::allNotesOff(1);
                                    info_standalone_features.is_running = false;

                                    DBG("STOP");
                                }
                                // SYNC CONTINUE
                                else if (input_midi_message.isMidiContinue())
                                {
                                    info_standalone_features.is_running = true;
                                    info_standalone_features.is_extern_synced = true;

                                    DBG("START");
                                }
                        }
                    }
                }
                // +++++ SYNC BLOCK EXTERN MIDI
            }

            {
                // RENDER SYNTH

                if (is_standalone())
                {
                    // get_cc_input_messages( midi_messages_, num_samples );// TODOO
                    // get_note_input_messages( midi_messages_, num_samples );// TODOO
                    info->standalone_features_pimpl->clock_sync_information.create_a_working_copy();
                }

                juce::MidiKeyboardState::processNextMidiBuffer(midi_messages_, 0, num_samples,
                                                               true);

                const bool is_playing = current_pos_info.isPlaying;
                if (was_playing && !is_playing)
                {
                    if (Monique_Ui_AmpPainter *amp_painter =
                            synth_data->audio_processor->amp_painter)
                    {
                        amp_painter->clear_and_keep_minimum();
                    }
                }
                else if (!was_playing && is_playing)
                {
                    // voice->restart_arp(0);
                }

                // NOTE: CP get_working_buffer
                synth->render_next_block(buffer_, midi_messages_, 0, num_samples);

                midi_messages_.clear(); // WILL BE FILLED AT THE END
            }

            if (is_standalone())
            {
                {
                    static bool fix_oss_port_issue = false;
                    jassert(fix_oss_port_issue);
                    fix_oss_port_issue = true;
                }
                // FIXME - this is not the right api
                // send_feedback_messages(midi_messages_, num_samples);
                // send_thru_messages(num_samples);
            }
            else
            {
                send_feedback_messages(midi_messages_, num_samples);
            }
        }
    }

    if (is_standalone())
    {
        current_pos_info.timeInSamples += buffer_.getNumSamples();
        standalone_features_pimpl->block_lock.exit();
    }
    else
    {
        if (current_pos_info.isLooping)
        {
            if (current_pos_info.isPlaying)
            {
                current_pos_info.timeInSamples += buffer_.getNumSamples();
            }
            else
            {
                current_pos_info.timeInSamples = 0;
            }
        }
    }
}
//==============================================================================
//==============================================================================
//==============================================================================
COLD void MoniqueAudioProcessor::prepareToPlay(double sampleRate, int block_size_)
{
    current_pos_info.timeInSamples = 0;

    // TODO optimize functions without sample rate and block size
    // TODO replace audio sample buffer??
    if (sampleRate > 0)
    {
        voice->bypass_smoother.reset(sampleRate, 30);

        synth->setCurrentPlaybackSampleRate(sampleRate);
        runtime_notifyer->set_sample_rate(sampleRate);
    }
    if (block_size_ > 0)
    {
        runtime_notifyer->set_block_size(block_size_);
        data_buffer->resize_buffer_if_required(block_size_);
    }

    voice->reset_internal();
}
COLD void MoniqueAudioProcessor::sample_rate_or_block_changed() noexcept
{
    const bool sr_changed = runtime_notifyer->get_sample_rate() != getSampleRate();
    const bool block_changed = runtime_notifyer->get_block_size() != getBlockSize();
    if (sr_changed || block_changed || force_sample_rate_update)
    {
        force_sample_rate_update = false;
        prepareToPlay(runtime_notifyer->get_sample_rate(), runtime_notifyer->get_block_size());
    }
    mono_AudioDeviceManager::sample_rate_or_block_changed();
}
COLD void MoniqueAudioProcessor::releaseResources()
{
    current_pos_info.timeInSamples = 0;
    voice->bypass_smoother.set_value(false);

    voice->stop_internal();
}
COLD void MoniqueAudioProcessor::reset()
{
    current_pos_info.timeInSamples = 0;
    voice->bypass_smoother.set_value(false);
}

//==============================================================================
//==============================================================================
//==============================================================================
// one host slot, either a parameter or its modulation amount
struct MoniqueHostParameter : juce::HostedAudioProcessorParameter
{
    Parameter *const param;
    ParameterListener *const owner;
    const bool is_modulation;

    // au hosts list parameters by version hint, so the position keeps them in order
    MoniqueHostParameter(Parameter *param_, ParameterListener *owner_, bool is_modulation_,
                         int position_)
        : juce::HostedAudioProcessorParameter(position_ + 1), param(param_), owner(owner_),
          is_modulation(is_modulation_)
    {
    }

    juce::String getParameterID() const override
    {
        const juce::String &name = param->get_info().name;
        return is_modulation ? name + "_mod" : name;
    }

    float getValue() const override
    {
        return is_modulation ? (1.0f + param->get_modulation_amount()) * 0.5f
                             : get_percent_value(param);
    }

    void setValue(float percent_) override
    {
        param->add_ignore_feedback(owner);
        if (is_modulation)
        {
            param->set_modulation_amount((percent_ * 2) - 1);
        }
        else
        {
            set_percent_value(param, percent_);
        }
        param->remove_ignore_feedback(owner);
    }

    float getDefaultValue() const override
    {
        return is_modulation ? (1.0f + get_percent_default_modulation_value(param)) * 0.5f
                             : get_percent_default_value(param);
    }

    juce::String getName(int max_length_) const override
    {
        const juce::String &name = param->get_info().short_name;
        return (is_modulation ? name + "_MOD" : name).substring(0, max_length_);
    }

    juce::String getLabel() const override { return is_modulation ? "%" : ""; }

    int getNumSteps() const override { return is_modulation ? 1000 * 2 : get_num_steps(param); }

    bool isAutomatable() const override
    {
        const juce::String &name = param->get_info().short_name;
        return is_modulation || !(name.contains("CFG") || name.contains("RMT"));
    }

    bool isMetaParameter() const override
    {
        const juce::String &name = param->get_info().short_name;
        return name.endsWith("a") && name.contains("*meta");
    }

    juce::String getText(float percent_, int) const override
    {
        if (is_modulation)
        {
            return juce::String(round01((percent_ * 2 - 1) * 100));
        }
        const ParameterInfo &info = param->get_info();
        return juce::String(
            round001(info.min_value + (info.max_value - info.min_value) * percent_));
    }

    float getValueForText(const juce::String &text_) const override
    {
        const float value = text_.getFloatValue();
        if (is_modulation)
        {
            return juce::jlimit(0.0f, 1.0f, (value / 100 + 1) * 0.5f);
        }
        const ParameterInfo &info = param->get_info();
        return juce::jlimit(0.0f, 1.0f,
                            (value - info.min_value) / (info.max_value - info.min_value));
    }
};

void MoniqueAudioProcessor::init_automatable_parameters() noexcept
{
    const auto add = [this](Parameter *param_, bool is_modulation_) {
        auto *host_param =
            new MoniqueHostParameter(param_, this, is_modulation_, getParameters().size());
        addParameter(host_param);
        return host_param;
    };

    for (Parameter *param : synth_data->get_atomateable_parameters())
    {
        host_parameters[param] = {add(param, false),
                                  has_modulation(param) ? add(param, true) : nullptr};
        param->register_always_listener(this);
    }
}

juce::AudioProcessorParameter *
MoniqueAudioProcessor::get_host_parameter(const Parameter *param_, bool modulation_) const noexcept
{
    // the standalone registers no host parameters
    const auto found = host_parameters.find(param_);
    if (found == host_parameters.end())
    {
        return nullptr;
    }
    return modulation_ ? found->second.modulation : found->second.value;
}

void MoniqueAudioProcessor::begin_host_gesture(const Parameter *param_, bool modulation_) noexcept
{
    if (auto *host_param = get_host_parameter(param_, modulation_))
    {
        host_param->beginChangeGesture();
    }
}

void MoniqueAudioProcessor::end_host_gesture(const Parameter *param_, bool modulation_) noexcept
{
    if (auto *host_param = get_host_parameter(param_, modulation_))
    {
        host_param->endChangeGesture();
    }
}

//==============================================================================
void MoniqueAudioProcessor::parameter_value_changed(Parameter *param_) noexcept
{
    if (auto *host_param = get_host_parameter(param_, false))
    {
        host_param->sendValueChangedMessageToListeners(host_param->getValue());
    }
}

void MoniqueAudioProcessor::parameter_value_changed_always_notification(Parameter *param_) noexcept
{
    parameter_value_changed(param_);
}

void MoniqueAudioProcessor::parameter_value_on_load_changed(Parameter *param_) noexcept
{
    parameter_value_changed(param_);
    if (has_modulation(param_))
    {
        parameter_modulation_value_changed(param_);
    }
}

void MoniqueAudioProcessor::parameter_modulation_value_changed(Parameter *param_) noexcept
{
    if (auto *host_param = get_host_parameter(param_, true))
    {
        host_param->sendValueChangedMessageToListeners(host_param->getValue());
    }
}

//==============================================================================
//==============================================================================
//==============================================================================
bool MoniqueAudioProcessor::hasEditor() const { return true; }

const juce::String MoniqueAudioProcessor::getName() const { return JucePlugin_Name; }

//==============================================================================
//==============================================================================
//==============================================================================
bool MoniqueAudioProcessor::isInputChannelStereoPair(int) const { return false; }

bool MoniqueAudioProcessor::isOutputChannelStereoPair(int id_) const { return true; }

//==============================================================================
//==============================================================================
//==============================================================================
bool MoniqueAudioProcessor::acceptsMidi() const { return true; }

bool MoniqueAudioProcessor::producesMidi() const { return true; }

//==============================================================================
//==============================================================================
//==============================================================================

bool MoniqueAudioProcessor::isBusesLayoutSupported(
    const juce::AudioProcessor::BusesLayout &layouts) const
{
    {
        if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono() &&
            layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
            return false;

        if (!JucePlugin_IsSynth)
            if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
                return false;
    }
    return true;
}
//==============================================================================
//==============================================================================
//==============================================================================
bool MoniqueAudioProcessor::silenceInProducesSilenceOut() const { return false; }

double MoniqueAudioProcessor::getTailLengthSeconds() const { return 0.0; }

//==============================================================================
//==============================================================================
//==============================================================================
void MoniqueAudioProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    // xml.getIntAttribute( "BANK", synth_data->current_bank );
    // xml.getIntAttribute( "PROG", synth_data->current_program );
    juce::XmlElement xml("PROJECT-1.0");
    juce::String modded_name = synth_data->alternative_program_name;
    {
        juce::String name = modded_name.fromFirstOccurrenceOf("0RIGINAL WAS: ", false, false);
        xml.setAttribute("MODDED_PROGRAM", name == "" ? modded_name : name);
        synth_data->save_to(&xml);
        copyXmlToBinary(xml, destData);
    }
}

void MoniqueAudioProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml)
    {
        if (xml->hasTagName("PROJECT-1.0") || xml->hasTagName("MONOLisa"))
        {
            synth_data->read_from(xml.get());
            juce::String modded_name = synth_data->alternative_program_name;
            juce::String old_name =
                xml->getStringAttribute("MODDED_PROGRAM", "1234567899876543212433442424678");
            if (old_name != "1234567899876543212433442424678")
            {
                synth_data->alternative_program_name = juce::String("0RIGINAL WAS: ") + old_name;
                // synth_data->current_bank = xml->getIntAttribute( "BANK", 0 );
                // synth_data->current_program = xml->getIntAttribute( "PROG", -1 );
            }
        }
    }
    else
    {
        synth_data->alternative_program_name = "ERROR: Could not load patch!";
    }

    restore_time = juce::Time::getMillisecondCounter();
}

//==============================================================================
//==============================================================================
//==============================================================================
int MoniqueAudioProcessor::getNumPrograms()
{
    int size = 0;
    for (int bank_id = 0; bank_id != 26; ++bank_id)
    {
        size += synth_data->get_programms(bank_id).size();
    }

    return size;
}

int MoniqueAudioProcessor::getCurrentProgram() { return synth_data->get_current_programm_id_abs(); }

void MoniqueAudioProcessor::setCurrentProgram(int id_)
{
    if (is_plugin())
    {
        if ((juce::Time::getMillisecondCounter() - restore_time) <
            synth_data->program_restore_block_time)
        {
            return;
        }
    }

    synth_data->set_current_program_abs(id_);
    synth_data->load(true, true);
}

const juce::String MoniqueAudioProcessor::getProgramName(int id_)
{
    return synth_data->get_program_name_abs(id_);
}

void MoniqueAudioProcessor::changeProgramName(int id_, const juce::String &name_)
{
    synth_data->set_current_program_abs(id_);
    synth_data->rename(name_);
    if (get_editor())
    {
        get_editor()->triggerAsyncUpdate();
    }
}