#pragma once
/**
 * @file SameDraws.hpp
 * @brief Random draws that are the same numbers on every platform for one seed.
 *
 * The C++ standard fixes the numbers of a generator (std::mt19937) but not how a distribution or
 * std::shuffle uses them.  GCC's library returns the second value of each normal pair first, where
 * MSVC's returns the first, so a test that compares a drawn sample with a fixed bound reads another
 * sample on Linux.  Eight cases did (2026-12-27); with these draws they read the sample their bounds
 * were set on.
 *
 * On Windows the names are the standard library's own.  Elsewhere they follow the algorithms of
 * MSVC 14.51's <random> and <algorithm> for a generator with 32-bit values.
 */
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <type_traits>
#include <utility>

namespace gnss_test {

#ifdef _WIN32

using std::normal_distribution;
using std::shuffle;
using std::uniform_real_distribution;

#else

/// A double in [0, 1) from two 32-bit values: 53 bits, the low ones from the first value.
template <class Gen>
double canonicalDraw(Gen& gen) {
    static_assert(Gen::min() == 0u && Gen::max() == 0xffffffffu, "a generator with 32-bit values");
    std::uint64_t bits = static_cast<std::uint64_t>(gen()) >> 11;
    bits += static_cast<std::uint64_t>(gen()) << 21;
    return static_cast<double>(bits) * 0x1p-53;
}

/// std::uniform_real_distribution on [a, b).
template <class T = double>
class uniform_real_distribution {
public:
    using result_type = T;
    explicit uniform_real_distribution(T a = T(0), T b = T(1)) : a_(a), b_(b) {}
    template <class Gen>
    T operator()(Gen& gen) {
        return static_cast<T>(canonicalDraw(gen)) * (b_ - a_) + a_;
    }

private:
    T a_, b_;
};

/// std::normal_distribution: the polar method, the first value of a pair returned first.
template <class T = double>
class normal_distribution {
public:
    using result_type = T;
    explicit normal_distribution(T mean = T(0), T sigma = T(1)) : mean_(mean), sigma_(sigma) {}
    void reset() { has_second_ = false; }
    template <class Gen>
    T operator()(Gen& gen) {
        if (has_second_) {
            has_second_ = false;
            return second_ * sigma_ + mean_;
        }
        T a, b, s;
        do {
            a = T(2) * static_cast<T>(canonicalDraw(gen)) - T(1);
            b = T(2) * static_cast<T>(canonicalDraw(gen)) - T(1);
            s = a * a + b * b;
        } while (!(s < T(1) && a != T(0) && b != T(0)));
        T log_s;
        if (s > T(1e-4)) {
            log_s = std::log(s);
        } else {   // a very small s is scaled before its logarithm is divided by it
            const int e = std::ilogb(std::max(std::abs(a), std::abs(b)));
            a = std::scalbn(a, -e);
            b = std::scalbn(b, -e);
            s = a * a + b * b;
            log_s = std::log(s) + static_cast<T>(e) * (T(0.69314718055994530941723212145818) * T(2));
        }
        const T f = std::sqrt(T(-2) * log_s / s);
        second_ = f * b;
        has_second_ = true;
        return f * a * sigma_ + mean_;
    }

private:
    T mean_, sigma_, second_{};
    bool has_second_{false};
};

/// std::shuffle: element n moves to a place drawn from [0, n], by Lemire's multiplication.
template <class It, class Gen>
void shuffle(It first, It last, Gen&& gen) {
    using G = std::decay_t<Gen>;
    static_assert(G::min() == 0u && G::max() == 0xffffffffu, "a generator with 32-bit values");
    if (first == last) return;
    std::uint64_t n = 1;
    for (It target = first; ++target != last; ++n) {
        const std::uint64_t size = n + 1;
        std::uint64_t product = static_cast<std::uint64_t>(gen()) * size;
        std::uint64_t low = product & 0xffffffffu;
        if (low < size) {
            const std::uint64_t threshold = (0xffffffffull - size + 1) % size;
            while (low < threshold) {
                product = static_cast<std::uint64_t>(gen()) * size;
                low = product & 0xffffffffu;
            }
        }
        const std::uint64_t place = product >> 32;
        if (place != n) {
            using std::swap;
            swap(*target, *(first + static_cast<std::ptrdiff_t>(place)));
        }
    }
}

#endif

}  // namespace gnss_test
