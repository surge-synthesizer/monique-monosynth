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

#ifndef MONIQUE_CORE_VISUALS_H_INCLUDED
#define MONIQUE_CORE_VISUALS_H_INCLUDED

#include <atomic>
#include <cmath>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

// audio raises it, the ui takes it
class PeakFeed
{
    std::atomic<float> peak{0.f};

    static_assert(std::atomic<float>::is_always_lock_free);

  public:
    void add(const float *samples_, int num_samples_) noexcept
    {
        float block_peak = 0;
        for (int sid = 0; sid != num_samples_; ++sid)
        {
            const float sample = std::fabs(samples_[sid]);
            if (sample > block_peak)
            {
                block_peak = sample;
            }
        }

        float current = peak.load(std::memory_order_relaxed);
        while (block_peak > current &&
               !peak.compare_exchange_weak(current, block_peak, std::memory_order_relaxed))
        {
        }
    }
    float take() noexcept { return peak.exchange(0.f, std::memory_order_relaxed); }
};

// one audio thread writes, one ui thread reads
class ScopeFeed
{
  public:
    enum Trace
    {
        OSC_1,
        OSC_2,
        OSC_3,
        OSC_1_CYCLE, // not drawn, non zero where osc 1 starts a cycle
        FILTER_1,
        FILTER_2,
        FILTER_3,
        FILTER_ENV_1,
        FILTER_ENV_2,
        FILTER_ENV_3,
        EQ,
        OUT,
        OUT_ENV,

        SUM_TRACES
    };

    // the ui drains every 50 ms, so this is room to spare even at 192k
    static constexpr int CAPACITY = 32768;

  private:
    // not a juce::AudioBuffer, both threads would touch its cleared flag
    std::vector<float> buffer;
    juce::AbstractFifo fifo{CAPACITY};
    std::atomic<bool> is_open_flag{false};
    std::atomic<bool> clear_flag{false};

    // audio thread only
    bool is_recording{false};
    int start_1{0}, size_1{0}, start_2{0}, size_2{0};

  public:
    // UI THREAD
    void open()
    {
        // kept once made, audio may still be finishing a block when the scope closes
        if (buffer.empty())
        {
            buffer.resize(SUM_TRACES * CAPACITY);
        }
        fifo.finishedRead(fifo.getNumReady());
        clear_flag.store(false, std::memory_order_relaxed);
        is_open_flag.store(true, std::memory_order_release);
    }
    void close() noexcept { is_open_flag.store(false, std::memory_order_release); }

    // calls consume_(start, size) for each new run of samples, get them with read()
    template <typename Consumer> void drain(Consumer &&consume_)
    {
        const auto scope = fifo.read(fifo.getNumReady());
        if (scope.blockSize1 > 0)
        {
            consume_(scope.startIndex1, scope.blockSize1);
        }
        if (scope.blockSize2 > 0)
        {
            consume_(scope.startIndex2, scope.blockSize2);
        }
    }
    const float *read(int trace_, int start_) const noexcept
    {
        return buffer.data() + trace_ * CAPACITY + start_;
    }
    bool take_clear() noexcept { return clear_flag.exchange(false, std::memory_order_relaxed); }

  public:
    // ANY THREAD
    bool is_open() const noexcept { return is_open_flag.load(std::memory_order_acquire); }

  public:
    // AUDIO THREAD
    void clear() noexcept { clear_flag.store(true, std::memory_order_relaxed); }

    bool begin_block(int num_samples_) noexcept
    {
        is_recording = is_open();
        if (is_recording)
        {
            // samples which don't fit are dropped
            fifo.prepareToWrite(num_samples_, start_1, size_1, start_2, size_2);
        }
        return is_recording;
    }
    void end_block() noexcept
    {
        if (is_recording)
        {
            fifo.finishedWrite(size_1 + size_2);
            is_recording = false;
        }
    }

    void add(int trace_, const float *samples_) noexcept
    {
        if (is_recording)
        {
            float *const target = buffer.data() + trace_ * CAPACITY;
            juce::FloatVectorOperations::copy(target + start_1, samples_, size_1);
            juce::FloatVectorOperations::copy(target + start_2, samples_ + size_1, size_2);
        }
    }
    void add(int trace_, const float *left_, const float *right_) noexcept
    {
        if (is_recording)
        {
            float *const target = buffer.data() + trace_ * CAPACITY;
            for (int sid = 0; sid != size_1; ++sid)
            {
                target[start_1 + sid] = mix(left_[sid], right_[sid]);
            }
            for (int sid = 0; sid != size_2; ++sid)
            {
                target[start_2 + sid] = mix(left_[size_1 + sid], right_[size_1 + sid]);
            }
        }
    }

  private:
    static float mix(float s1_, float s2_) noexcept
    {
        if (s1_ > 0 && s2_ > 0)
        {
            return s1_ + s2_ - (s1_ * s2_);
        }
        if (s1_ < 0 && s2_ < 0)
        {
            return s1_ + s2_ + (s1_ * s2_);
        }
        return s1_ + s2_;
    }
};

#endif // MONIQUE_CORE_VISUALS_H_INCLUDED
