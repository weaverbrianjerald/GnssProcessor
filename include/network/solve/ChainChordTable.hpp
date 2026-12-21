#pragma once
/**
 * @file ChainChordTable.hpp
 * @brief The chord table's quantities of the eq34 chain: a station's ambiguity columns, the pair
 *        families of its signals, a chord's two-band float with its conditional covariance, and
 *        the integer the producer's lattice implies for a chord.
 *
 * One owner for what the frame observatory (network/solve/ChainFrame.hpp, the chord table of
 * network_chain_frame.csv) and the ring fix (network/ar/RingFix.hpp) both read: the observatory
 * traces them, the ring fix decides on them.  Pure reads of the solved epoch.
 */

#include "network/solve/ChainFrame.hpp"   // ChainChordRow, ChainChordCycle
#include "network/solve/Estimator.hpp"    // NetworkEstimator (Datum), NetworkNormalEquations

#include <tuple>

#include <Eigen/Dense>

#include <cstddef>
#include <exception>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct StationAssembly;   // network/driver/RunTypes.hpp
struct NetStation;        // network/driver/RunTypes.hpp

/// A station's ambiguity columns this epoch: (satellite, signal) -> (A_r column, linearization point).
using ChainAmbColumns = std::map<std::pair<std::string, std::string>, std::pair<Eigen::Index, double>>;

/**
 * @brief A station's ambiguity columns: its post-solve ambiguity pool (@c pl_amb, else @c qc_amb).
 * @param R The station's assembled block.
 * @return (satellite, signal) -> (A_r column, linearization point).
 */
ChainAmbColumns chainAmbColumns(const StationAssembly& R);

/**
 * @brief The carrier wavelength of a phase signal of a satellite's constellation.
 * @param sat    Satellite ("G05").
 * @param signal Phase signal ("L1C").
 * @return The nominal wavelength (m); 0 when the satellite or signal does not parse or has none.
 */
double chainWavelengthM(const std::string& sat, const std::string& signal);

/**
 * @brief The band-1 and band-2 signals of a pair family for one arc: every band-1 (digit '1')
 *        signal pairs with the arc's lowest-digit signal of another band.
 * @param sigs The arc's phase signals.
 * @return (band-1 signal, band-2 signal) pairs; empty when no other band is present.
 */
std::vector<std::pair<std::string, std::string>> chainPairFamilies(const std::set<std::string>& sigs);

/// Configured pair families by constellation letter ('G' -> {("L1C", "L5Q")}), for @ref chainArcFamilies.
using ChainConfiguredPairs = std::map<char, std::vector<std::pair<std::string, std::string>>>;

/**
 * @brief The pair families of one arc: @ref chainPairFamilies, and with @p extra every configured family of the
 *        satellite's constellation whose two signals the arc tracks and that rule does not form.
 * @param sat   The arc's satellite (its letter selects the configured families).
 * @param sigs  The arc's phase signals.
 * @param extra The configured families (network.ring_fix.form_configured_pairs); null: the rule alone.
 * @return (band-1 signal, band-2 signal) pairs, the rule's first.
 */
std::vector<std::pair<std::string, std::string>> chainArcFamilies(const std::string& sat,
                                                                  const std::set<std::string>& sigs,
                                                                  const ChainConfiguredPairs* extra);

/**
 * @brief One station's chords of the chord table: every arc of a pair family whose two bands are
 *        chain groups and neither of which is a tree edge.
 *
 * Ionosphere-free labels (a signal with '_') are not phase signals of a band and are skipped.
 *
 * @param station       The station (roster index).
 * @param station_name  Its name.
 * @param cols          Its ambiguity columns (@ref chainAmbColumns).
 * @param tree_arcs     This epoch's tree edges, (station, satellite, signal).
 * @param chain_signals This epoch's chain groups, "<constellation key>|<signal>".
 * @param extra         The configured families (network.ring_fix.form_configured_pairs); null: the rule of
 *                      @ref chainPairFamilies alone.
 * @return The rows with family, sig1, sig2, station, station_name and sat set, in satellite order.
 */
std::vector<ChainChordRow> chainStationChordRows(
    int station, const std::string& station_name, const ChainAmbColumns& cols,
    const std::set<std::tuple<int, std::string, std::string>>& tree_arcs,
    const std::set<std::string>& chain_signals, const ChainConfiguredPairs* extra = nullptr);

/**
 * @brief The integer the producer's lattice of fixed cycles implies for a chord (cycles).
 * @param lattice The lattice.
 * @param c       The chord's fundamental cycle in this epoch's tree.
 * @param[out] out The chord's integer, written only on success.
 * @return True when every target on the path is an integer, the lattice is not empty and it
 *         determines the cycle.
 */
bool chainLatticeChordInteger(const arcgraph::CycleLattice& lattice, const ChainChordCycle& c,
                              long long& out);

/**
 * @brief The two-band floats and 2x2 conditional covariances of one station's chords.
 *
 * The station is reconstructed once (@c reconstructStation) and the covariances of all rows are
 * taken in one call (@c blockConditionalCovariances, one 2x2 block per row, band 1 then band 2).
 * A row is filled when both wavelengths are known, both columns lie inside the reconstruction
 * and its block is 2x2: float_cyc_j = (x_lin_j + x_r(col_j)) / lambda_j and the covariance in
 * cycles squared, unscaled.
 *
 * @param est          The solved estimator.
 * @param est_idx      The station's index in the estimator.
 * @param x_s          The shared solution.
 * @param shared_datum The epoch's shared datum pins.
 * @param cols         The station's ambiguity columns; every row's (sat, sig1) and (sat, sig2) must be in it.
 * @param rows         [in/out] Rows with sat, sig1 and sig2 set; the floats and covariances are written.
 * @param[out] ok      One flag per row: the row was filled.
 * @param[out] xr_out  Optional: the station's reconstruction.
 * @return False when the reconstruction or the covariances threw or returned a block count
 *         different from the rows (nothing filled); true otherwise.
 */
bool chainChordFloats(const NetworkEstimator& est, std::size_t est_idx, const Eigen::VectorXd& x_s,
                      const NetworkEstimator::Datum& shared_datum, const ChainAmbColumns& cols,
                      std::vector<ChainChordRow>& rows, std::vector<char>& ok,
                      Eigen::VectorXd* xr_out = nullptr);

/**
 * @brief @ref chainChordFloats on the solved kernel and a datum frame built once, for threads that read the
 *        kernel side by side.
 *
 * The same arithmetic as @ref chainChordFloats, bit for bit: the estimator's two calls are the kernel's
 * @c reconstructStation and its @c blockConditionalCovariances on the frame the estimator would build
 * (@c NetworkEstimator::datumFrameShared of the same datum).  The difference is the estimator's covariance
 * timer, which is not thread-safe: this call reads no clock and reports instead how many kernel calls it made,
 * for the caller to count in its own thread.
 *
 * @param kernel       The solved kernel (@c NetworkEstimator::normals).
 * @param frame        The datum-as-known frame of the shared covariance (@c NetworkEstimator::datumFrameShared).
 * @param est_idx      The station's index in the kernel.
 * @param x_s          The shared solution.
 * @param cols         The station's ambiguity columns; every row's (sat, sig1) and (sat, sig2) must be in it.
 * @param rows         [in/out] Rows with sat, sig1 and sig2 set; the floats and covariances are written.
 * @param[out] ok      One flag per row: the row was filled.
 * @param[out] xr_out  Optional: the station's reconstruction.
 * @param[out] kernel_calls Optional: the kernel calls made (0 to 2; the covariance consumers @ref chainChordFloats
 *                     counts through the estimator's timer).
 * @return As @ref chainChordFloats.
 */
bool chainChordFloatsOnFrame(const NetworkNormalEquations& kernel, const Eigen::MatrixXd& frame, std::size_t est_idx,
                             const Eigen::VectorXd& x_s, const ChainAmbColumns& cols,
                             std::vector<ChainChordRow>& rows, std::vector<char>& ok,
                             Eigen::VectorXd* xr_out = nullptr, int* kernel_calls = nullptr);

/// One station's chord readings computed ahead of a serial reader: what the ring fix's readings loop computes
/// for the station before it records and decides (@ref chainChordStationsAhead).
struct ChainChordStationAhead {
    ChainAmbColumns            cols;             ///< @ref chainAmbColumns of the station's block.
    std::vector<ChainChordRow> rows;             ///< @ref chainStationChordRows, floats written where filled.
    std::vector<char>          filled;           ///< The per-row fill flags (empty when @c rows is empty).
    Eigen::VectorXd            xr;               ///< The station's reconstruction (empty when not computed).
    bool                       ok{false};        ///< The chord floats' return value (false when @c rows is empty).
    int                        kernel_calls{0};  ///< Kernel calls made: the covariance consumers to count.
    std::exception_ptr         error;            ///< An exception the computation threw, for the reader to rethrow.
};

/// What every station's chord readings read: the solved kernel and its datum frame, the epoch's stations and
/// blocks, and the chain's tree, signals and configured pairs.  Every member is read only.
struct ChainChordAheadInputs {
    const NetworkNormalEquations&                              kernel;         ///< The solved kernel.
    const Eigen::MatrixXd&                                     frame;          ///< Its datum-as-known frame.
    const Eigen::VectorXd&                                     x_s;            ///< The shared solution.
    const std::vector<NetStation>&                             stations;       ///< The roster (names).
    const std::vector<StationAssembly>&                        asm_res;        ///< The stations' blocks.
    const std::vector<int>&                                    est_index_of;   ///< Kernel index by station; -1 out.
    const std::set<std::tuple<int, std::string, std::string>>& tree_arcs;      ///< The chain's tree arcs.
    const std::set<std::string>&                               chain_signals;  ///< The chain's signals.
    const ChainConfiguredPairs*                                extra;          ///< Configured pairs, or null.
};

/**
 * @brief Every station's chord readings, each into its own slot, over @p n_threads threads.
 *
 * For each station i below the shortest of the roster, the blocks and the kernel indices, with a kernel index:
 * its ambiguity columns, its chord rows, and (rows not empty) @ref chainChordFloatsOnFrame with its
 * reconstruction; a station without a kernel index keeps an empty slot.  Each iteration writes only its own
 * slot, so the slots are the same at any thread count and equal what the serial loop computes for the station;
 * an exception is kept in the slot's @c error.  Eigen is expected pinned to one thread (the caller's arming
 * condition).
 *
 * @param in        The inputs.
 * @param n_threads Threads for the station loop (1: in the calling thread).
 * @param[out] slots One slot per station (resized).
 */
void chainChordStationsAhead(const ChainChordAheadInputs& in, int n_threads,
                             std::vector<ChainChordStationAhead>& slots);

} // namespace GnssProcessor
