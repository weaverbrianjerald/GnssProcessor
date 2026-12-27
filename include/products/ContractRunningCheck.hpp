#pragma once
/**
 * @file ContractRunningCheck.hpp
 * @brief The running check of the product's S line (@c network.closed_loop.contract_check_running): every S line the
 *        user reads after the first is compared with the one it started on, token by token.
 *
 * ## What is compared
 *
 * The S line is cut at its commas.  Fields 1 to 10 are named by their place (the reference receiver to the a priori
 * product's id); every later token is named by its key (the text before '=').  A token is the contract unless a row
 * of @ref kContractTokenRules says otherwise, so a field a later producer adds (an orbit file's hash, say) is compared
 * with no change here, and a field that must not be compared costs one row.  Tokens of one key are compared as a
 * sorted list (cbpin= and gfpin= repeat once per constellation).
 *
 * ## What the user does
 *
 * | the S line against the one the user started on | event | response (app/ClosedLoopUser.cpp) |
 * |---|---|---|
 * | a contract token differs | @c Refused, then @c StillRefused | fixing barred, every hold released, the output marked |
 * | all contract tokens equal again, after a refusal | @c Restored | fixing resumes from the float |
 * | equal; the generation id differs from the line before | @c NewGeneration | counted (the engine's global reset of RTA-3) |
 * | equal; only the run differs from the line before | @c NewRun | counted, one information line |
 * | equal, nothing new | @c Same | nothing |
 *
 * The generation and the run are compared with the line read before, not with the first: each new run is counted
 * once, and the re-broadcasts of one run are @c Same.  Plain value types; no state outside @ref ContractRunningCheck.
 */

#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/// How the running check treats a token that is not the contract.
enum class ContractTokenRole {
    Generation,   ///< The datum lineage (gid=): a change is counted; the engine resets on the I record.
    Run,          ///< The producer run (run=, runt=): a change is counted.
    Info          ///< Not compared.
};

/// One token that is not the contract: its key (the text before '='; ":" stands for a key-less "<a>:<b>" token).
struct ContractTokenRule {
    const char*       key;    ///< The token's key.
    ContractTokenRole role;   ///< What a change of it means.
};

/// The S line's tokens that are not the contract; every other token is.  One row per exempt token.
inline constexpr ContractTokenRule kContractTokenRules[] = {
    { "gid",  ContractTokenRole::Generation },   // the datum lineage: a warm resume keeps it, a cold start mints one
    { "run",  ContractTokenRole::Run },          // the producer run within the generation (network.emit_generation_id)
    { "runt", ContractTokenRole::Run },          // the run's first emitted epoch, beside run=
    { "pdr",  ContractTokenRole::Info },         // diagnostic: the datum receiver at the writer's open
    { ":",    ContractTokenRole::Info },         // a realized clock pivot "<const>:<sat>": it moves within a run, and
                                                 // the discontinuity records declare each move
};

/// Two S lines compared (@ref contractLineDiff).
struct ContractLineDiff {
    std::vector<std::string> changed_keys;   ///< The contract tokens that differ, by name.
    std::vector<std::string> changed;        ///< One line per such token: "name 'before' -> 'after'".
    bool generation_changed{ false };        ///< The gid= token differs.
    bool run_changed{ false };               ///< A run token (run=, runt=) differs.
};

/**
 * @brief Compare two S lines token by token (see the file comment).
 * @param before The earlier line, without its line end.
 * @param after  The later line.
 * @return The contract tokens that differ, and whether the generation and the run do.
 */
ContractLineDiff contractLineDiff(const std::string& before, const std::string& after);

/// What one S line meant (@ref contractRunningObserve).
enum class ContractRunningEvent { First, Same, NewRun, NewGeneration, Refused, StillRefused, Restored };

/// The running check's state and counters, one per user.
struct ContractRunningCheck {
    std::string accepted;                  ///< The S line the user started on (the first one read).
    std::string last;                      ///< The S line read before.
    bool refused{ false };                 ///< A line that differs from @ref accepted is in force.
    double refused_since_s{ -1.0 };        ///< Data time of the refusal in force (continuous GPS seconds).
    double refused_total_s{ 0.0 };         ///< Data seconds under refusals that ended.
    long long n_checked{ 0 };              ///< Lines read after the first.
    long long n_same{ 0 };                 ///< Of them, equal to the accepted contract.
    long long n_different{ 0 };            ///< Of them, different from it.
    long long n_generation{ 0 };           ///< Generation changes from the line before.
    long long n_run{ 0 };                  ///< Run changes from the line before.
    long long n_restored{ 0 };             ///< Refusals that ended on a matching line.
    std::set<std::string> fields_changed;  ///< Every contract token that ever differed.
};

/// One observed S line: its event and its comparison with the accepted line (generation and run: with the line
/// before).
struct ContractRunningStep {
    ContractRunningEvent event{ ContractRunningEvent::Same };   ///< What the line meant.
    ContractLineDiff     diff;                                  ///< The comparison.
};

/**
 * @brief Observe one S line read at data time @p t_s (the epoch of the record it precedes).
 * @param check  The user's check (updated).
 * @param s_line The S line as read.
 * @param t_s    Its data time (continuous GPS seconds).
 * @return The event and the comparison.
 */
ContractRunningStep contractRunningObserve(ContractRunningCheck& check, const std::string& s_line, double t_s);

/**
 * @brief The run-end line of the check (without a prefix).
 * @param check  The user's check.
 * @param t_end_s The data time of the run's last record, which ends a refusal still in force.
 * @return The line.
 */
std::string contractRunningRunEndLine(const ContractRunningCheck& check, double t_end_s);

} // namespace GnssProcessor
