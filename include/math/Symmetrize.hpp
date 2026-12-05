#pragma once

/**
 * @file Symmetrize.hpp
 * @brief The one owner of "make a covariance matrix symmetric against round-off" (processing.enable_exact_symmetrize).
 *
 * A covariance computed as a product (a Joseph update (I - K H) P (I - K H)' + K R K', a congruence T P T', a
 * conditional Q - Q_ak Q_kk^-1 Q_ka) is symmetric in exact arithmetic and only nearly symmetric in floating point.
 * The code base removes the round-off asymmetry by averaging the matrix with its transpose.
 *
 * The in-place spelling `M = 0.5 * (M + M.transpose());` does not do that.  It assigns to the matrix it reads
 * through a transpose with no temporary (Eigen's aliasing case: the assignment is evaluated in storage order, and a
 * Release build carries no aliasing assertion).  Entry (j, i) is written first as the average 0.5 (a + b) of the
 * pair a = M(i, j), b = M(j, i); its mirror (i, j) is then computed from the new value, 0.5 (a + 0.5 (a + b)) =
 * 0.75 a + 0.25 b.  The result keeps one quarter of the input's asymmetry, and its symmetric part is shifted by one
 * eighth of it, 0.375 a + 0.625 b in place of 0.5 a + 0.5 b.  Where the input's round-off asymmetry is small against the
 * matrix's smallest scaled eigenvalue this is harmless.  Where it is not (a user start on one code per band: position
 * sigma 45 to 73 m, gains of order 5e3 against ambiguity variances of 1e6 m^2, a Joseph round-off asymmetry of 6e-3),
 * the shifted symmetric part is indefinite: the covariance loses positive definiteness, variances reach zero and the
 * integer search reads NaN sigmas.  The asymmetry left behind feeds the next epoch's product, so it grows.
 *
 * symmetrize() is the repaired average, armed by processing.enable_exact_symmetrize.  It evaluates the right-hand
 * side into a temporary, (0.5 (M + M')).eval(), and then assigns it.  Floating-point addition is commutative, so both
 * mirrors receive the same value 0.5 (a + b) and the result is exactly symmetric; each entry is the plain average of
 * the pair, the same value the exact computation's symmetric part rounds to.  A triangle copied over the other would
 * also be exactly symmetric, but it keeps one of the two round-off values instead of their average and depends on
 * which triangle the producing product happened to round better; the average is the least-squares symmetric
 * neighbour of M and is the form two sites of the code base already used (filter/CovarianceReReference.cpp
 * enforcePsd, network/carry/CouplingExact.cpp).
 *
 * Off (the default) symmetrize() executes the earlier in-place spelling unchanged, so every output is byte-identical
 * to the code before the helper; the key exists so that the move of every output at round-off level is measured on
 * one build before the reference changes.
 *
 * The switch is process-wide (one std::atomic<bool>), because the sites include kernels and value types that hold no
 * configuration (filter/KalmanKernels, network/ar/ZStore).  GnssConfig sets it when it loads the processing section;
 * tests set it with setExactSymmetrize() and restore it.  The last configuration loaded in a process wins.  A
 * relaxed counter of the calls served on the exact branch (exactSymmetrizeCalls()) is written at the end of the run
 * when the key is on.
 */

#include <Eigen/Dense>

#include <atomic>
#include <cstdint>

namespace GnssProcessor {
namespace math {

namespace detail {
/// The process-wide switch behind exactSymmetrize(); written by setExactSymmetrize() only.
inline std::atomic<bool> g_exact_symmetrize{ false };
/// Calls served on the exact branch since the process started (the on-path's telemetry; nothing reads it in a solve).
inline std::atomic<std::uint64_t> g_exact_symmetrize_calls{ 0 };
}  // namespace detail

/**
 * @brief Arms or disarms the exact symmetrization for the whole process.
 *
 * Called by GnssConfig when it loads processing.enable_exact_symmetrize, and by tests.
 * @param on True: symmetrize() evaluates into a temporary (exactly symmetric result); false (default): the earlier
 *           in-place spelling, byte-identical to the code before the helper.
 */
inline void setExactSymmetrize(bool on) { detail::g_exact_symmetrize.store(on, std::memory_order_relaxed); }

/**
 * @brief The current state of the switch.
 * @return True when symmetrize() produces an exactly symmetric matrix.
 */
inline bool exactSymmetrize() { return detail::g_exact_symmetrize.load(std::memory_order_relaxed); }

/**
 * @brief Calls of symmetrize() served on the exact branch since the process started.
 *
 * The on-path's telemetry: Application::run writes it on one line at the end of every mode's run when the key is on,
 * so "on, 0 calls" (inert wiring) is readable from a run, including for the network sites that have no other witness.
 * @return The count (relaxed; exact once the run's threads have joined).
 */
inline std::uint64_t exactSymmetrizeCalls() {
    return detail::g_exact_symmetrize_calls.load(std::memory_order_relaxed);
}

/**
 * @brief Replaces @p M by the average of itself and its transpose (removes round-off asymmetry of a covariance).
 *
 * With processing.enable_exact_symmetrize on, M = (0.5 (M + M')).eval(): exactly symmetric, each entry the average of
 * the pair.  Off (default), the earlier in-place M = 0.5 (M + M'), which aliases and keeps one quarter of the
 * asymmetry (see the file description); kept only so that the output is byte-identical while the key is off.
 * @param M Square matrix, overwritten.
 */
inline void symmetrize(Eigen::MatrixXd& M) {
    if (exactSymmetrize()) {
        detail::g_exact_symmetrize_calls.fetch_add(1, std::memory_order_relaxed);
        M = (0.5 * (M + M.transpose())).eval();
        return;
    }
    M = 0.5 * (M + M.transpose());   // the earlier spelling: aliased, kept for byte identity while the key is off
}

}  // namespace math
}  // namespace GnssProcessor
