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

#ifndef MONIQUE_CORE_SHAREDVALUE_H_INCLUDED
#define MONIQUE_CORE_SHAREDVALUE_H_INCLUDED

#include <atomic>

// one value for any thread, relaxed, so it says nothing about any other value
template <typename T> class SharedValue
{
    std::atomic<T> value;

    static_assert(std::atomic<T>::is_always_lock_free);

  public:
    explicit SharedValue(T value_ = {}) noexcept : value(value_) {}

    operator T() const noexcept { return value.load(std::memory_order_relaxed); }
    T operator=(T value_) noexcept
    {
        value.store(value_, std::memory_order_relaxed);
        return value_;
    }

    SharedValue(const SharedValue &) = delete;
    SharedValue &operator=(const SharedValue &) = delete;
};

#endif // MONIQUE_CORE_SHAREDVALUE_H_INCLUDED
