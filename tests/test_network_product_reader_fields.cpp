/**
 * @file test_network_product_reader_fields.cpp
 * @brief The network product reader (NetworkProductReader::read, NetworkProductTail::poll) against the reader of
 *        commit 42e7742, kept here verbatim as the reference: every field of every record, the contract, the
 *        statuses and the ok flag, on real product files and on synthetic lines.
 *
 * The reader splits a line into a field vector it reuses from line to line and reads numeric fields with
 * std::from_chars, falling back to std::stod / std::stoi / std::stoul with the same argument (see splitCsv and
 * parseDoubleField in NetworkProductIO.cpp).
 *
 * Locked here:
 *  1. Real product files, read by the 2-, 3- and 4-argument read() and by a tail's poll(), give what the
 *     reference gives.  The files come from the environment variable GNSS_NETWORK_PRODUCT_FILES (paths separated
 *     by ';'); the case skips when it is unset.  The round's check ran it on a GPS field day, a GPS sim day, a
 *     GPS + Galileo sim hour and an Oregon network day (tags E, H, S, B, P, C, U, R), and on files holding I lines
 *     and the iode=, sigma=, isc=, gen=, gid=, stale= and pbhold= tokens.
 *  2. Synthetic lines for every tag (E, N, C, B, P, R, U, K, L, T, Y, G, I, H, S, an unknown tag, comments, empty
 *     and CRLF lines), every key=value token the reader knows, short lines of each tag, and malformed numbers
 *     (trailing text, a leading space or '+', hexadecimal, inf, nan, out of range, subnormal, negative zero,
 *     empty, a negative value through stoul): the same records, contract, statuses and ok flag.
 *  3. A long line followed by a shorter line of the same tag reads none of the long line's fields.
 *  4. The reserved record and satellite vectors (the record vector at the count of E lines of six fields or more,
 *     each epoch's satellites at the previous epoch's count) give the same records when satellite counts rise and
 *     fall, epochs close by H or E, and E lines start no record (too short, malformed, a longer tag).
 */
#include <gtest/gtest.h>

#include "products/NetworkProductIO.hpp"
#include "products/SignalDeclaration.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {
namespace c8_reference {

// ---- The reader of commit 42e7742, verbatim (src/core/products/NetworkProductIO.cpp lines 33 to 470) ----


/// Split @p line on ',' into raw fields (no trimming; RINEX obs codes and sat
/// IDs never contain commas, so this is lossless for this format).
std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (true) {
        const std::size_t comma = line.find(',', start);
        if (comma == std::string::npos) { out.push_back(line.substr(start)); break; }
        out.push_back(line.substr(start, comma - start));
        start = comma + 1;
    }
    return out;
}

/**
 * @brief Line-at-a-time epoch assembler shared by the batch reader and the tail.
 *
 * Holds the per-line parse state (current epoch under assembly, sat index, pending
 * S line, sticky ok flag) so that @c NetworkProductReader::read and the incremental
 * @c NetworkProductTail path (RTA-6) run one parser and cannot diverge.  An epoch is
 * completed (returned) when the next E line flushes it; @c finish() flushes the
 * trailing epoch at the end of a batch read.  A live tail never calls @c finish(),
 * because the trailing epoch may still be growing.
 */
struct LineAssembler {
    /// 3-arg read() semantics: a short/malformed S line flags @c ok only when the
    /// caller asked for the contract (the 2-arg overload treats it as a valid,
    /// ignored line).  The tail always tracks the contract.
    bool track_contract{false};
    /// Collect every H heartbeat in file order when the caller asks (4-arg read).
    /// A fully withheld epoch's H completes no product record, so the per-record
    /// @c epoch_status field alone would miss the states H is written for.  Off by
    /// default: the tail and the 2/3-arg reads carry no vector.  (H-rider,
    /// edge-queue §1.6 item 3b.)
    bool track_statuses{false};
    std::vector<NetworkProducerStatus> statuses;

    NetworkProductRecord               cur;
    std::map<std::string, std::size_t> sat_index;   ///< sat -> index into cur.epoch.sats
    bool                               have_cur{false};
    /// The most recent S line not yet attached to an epoch.  An S line (header or
    /// mid-file re-broadcast) applies to the epochs that follow it, so it is stamped
    /// into the next E line's record as contract_refresh (RTA-5).
    SbasisContract pending_s;
    bool           pending_s_valid{false};
    /// The most recent H heartbeat not yet attached to an epoch (RTA-10).  The
    /// producer writes an emitted epoch's H immediately before its E line, so a
    /// pending H attaches to the next E record only when their week/tow match
    /// exactly.  Both lines serialize the tow with the same shortest-round-trip
    /// formatting, so the parsed doubles compare equal.  The standalone H of a
    /// fully withheld epoch therefore never attaches to a later epoch.
    NetworkProducerStatus pending_h;
    bool                  pending_h_valid{false};
    /// The declared signal roster block under assembly (E2).
    /// A declaration replaces the previous one wholesale, so the producer writes
    /// every row together and the first @c N record after any non-@c N line
    /// starts a fresh block (@ref decl_block_open).  When the block closes, the
    /// declaration becomes the reader's current one and is stamped on the next E
    /// record (@ref decl_fresh), in the same way as the S line (RTA-5).
    NetworkSignalDeclaration decl_block;
    bool                     decl_block_open{false};
    NetworkSignalDeclaration declaration;     ///< reader-current declaration (present=false until one is seen).
    bool                     decl_fresh{false};///< a block closed and has not been stamped yet.

    /// Close an open @c N block: the accumulated rows become the current
    /// declaration.  Called at the top of every non-@c N tag.
    void closeDeclBlock() {
        if (!decl_block_open) return;
        decl_block_open = false;
        declaration     = decl_block;
        decl_fresh      = true;
    }
    /// Latest H heartbeat consumed, attached or standalone; returned by the tail's
    /// lastStatus() (RTA-10).
    std::optional<NetworkProducerStatus> latest_status;
    /// Reader-current contract state: the last S line consumed (present=false
    /// until one is).  The batch reader copies this into contract_out at EOF.
    SbasisContract contract;
    /// Sticky parse-status flag with read()'s *ok semantics: false after any
    /// malformed line or unknown tag; parsing continues past it.
    bool ok{true};

    /// Find-or-create the per-satellite solution within the current epoch.  The
    /// returned reference is used immediately by the caller before any further
    /// push_back, so reallocation cannot invalidate it across uses.
    NetworkSatSolution& satSolution(const std::string& sat) {
        const auto it = sat_index.find(sat);
        if (it != sat_index.end()) return cur.epoch.sats[it->second];
        sat_index[sat] = cur.epoch.sats.size();
        NetworkSatSolution s;
        s.sat = sat;
        cur.epoch.sats.push_back(std::move(s));
        return cur.epoch.sats.back();
    }

    /// Consume one raw line (with or without a trailing '\r'; never a '\n').
    /// Returns the epoch that was under assembly when this line completes it (an
    /// E or H line flushes its predecessor); nullopt otherwise.
    std::optional<NetworkProductRecord> consume(const std::string& raw) {
        std::optional<NetworkProductRecord> completed;
        std::string line = raw;
        if (!line.empty() && line.back() == '\r') line.pop_back();  // tolerate CRLF
        if (line.empty() || line[0] == '#') return completed;

        const std::vector<std::string> f = splitCsv(line);
        if (f.empty() || f[0].empty()) return completed;
        const std::string& tag = f[0];

        // An N block is contiguous, so any other tag ends it.
        if (tag != "N") closeDeclBlock();

        try {
            if (tag == "E") {
                if (f.size() < 6) { ok = false; return completed; }
                if (have_cur) completed = std::move(cur);
                cur = NetworkProductRecord{};
                sat_index.clear();
                have_cur = false;
                cur.epoch.epoch_time.week = std::stoi(f[1]);
                cur.epoch.epoch_time.tow  = std::stod(f[2]);
                cur.epoch.iod_ssr         = std::stoi(f[3]);
                cur.epoch.provider_id     = std::stoi(f[4]);
                cur.epoch.solution_id     = std::stoi(f[5]);
                cur.datum_changed         = (f.size() > 6) && (std::stoi(f[6]) != 0);
                // Optional affected-constellation set, field 8 (A2).  A field holding '=' is a
                // key=value token, which the legend lets a reader ignore, never the set.
                if (f.size() > 7 && f[7].find('=') == std::string::npos)
                    for (char ch : f[7]) cur.datum_consts.insert(ch);
                if (pending_s_valid) {   // the S line preceding this epoch (RTA-5)
                    cur.contract_refresh = pending_s;
                    pending_s_valid      = false;
                }
                if (pending_h_valid) {   // the H heartbeat preceding this epoch (RTA-10)
                    // Attach only on an exact week/tow match, i.e. the emitted epoch's
                    // own heartbeat.  A withheld epoch's standalone H (different time)
                    // is dropped here; it already updated latest_status when consumed.
                    if (pending_h.time.week == cur.epoch.epoch_time.week &&
                        pending_h.time.tow == cur.epoch.epoch_time.tow)
                        cur.epoch_status = pending_h;
                    pending_h_valid = false;
                }
                // The declaration block that preceded this epoch.  It is stamped on
                // the record whose epoch it describes, as contract_refresh is, so a
                // consumer applies it at its position in the stream rather than at
                // end of file.
                if (decl_fresh) {
                    cur.declaration_refresh = declaration;
                    decl_fresh              = false;
                }
                have_cur = true;
            } else if (tag == "N") {   // declared signal roster
                if (!decl_block_open) {
                    decl_block      = NetworkSignalDeclaration{};
                    decl_block_open = true;
                }
                if (!signalDeclarationParseRecord(f, decl_block)) ok = false;
            } else if (tag == "C") {
                if (!have_cur || f.size() < 3) { ok = false; return completed; }
                NetworkSatSolution& s = satSolution(f[1]);
                s.has_clock  = true;
                s.clock_c0_m = std::stod(f[2]);
                // Optional positional fields: c1 (field 4, B3b), then the post-emit
                // clock disc counter (field 5, RTA-4).  Self-describing key=value
                // tokens (iode=, oiod=, oepoch=, ...) follow them (RTF-2).  A
                // field containing '=' is a key=value token, never a positional
                // number, so the positional parse stops at the first '=' field.  A
                // file without key=value tokens parses as c1 plus clock disc only.
                std::size_t k = 3;
                if (k < f.size() && f[k].find('=') == std::string::npos)
                    s.clock_c1_m_s = std::stod(f[k++]);                    // drift c1 (B3b)
                if (k < f.size() && f[k].find('=') == std::string::npos)   // clock disc (RTA-4)
                    cur.serialized_disc.clock[f[1]] = std::stoi(f[k++]);
                for (; k < f.size(); ++k) {   // brdc_rts anchor and orbit echo
                    if (f[k].rfind("iode=", 0) == 0) {
                        s.clock_iode = std::stoi(f[k].substr(5));
                    } else if (f[k].rfind("oiod=", 0) == 0) {
                        s.orbit_iod_ssr = std::stoi(f[k].substr(5));
                    } else if (f[k].rfind("oepoch=", 0) == 0) {
                        const std::string v = f[k].substr(7);
                        const auto colon = v.find(':');
                        if (colon != std::string::npos) {
                            s.orbit_epoch.week = std::stoi(v.substr(0, colon));
                            s.orbit_epoch.tow  = std::stod(v.substr(colon + 1));
                        }
                    } else if (f[k].rfind("sigcc=", 0) == 0) {   // combined code-correction σ (M4)
                        s.sigcc_m = std::stod(f[k].substr(6));
                    } else if (f[k].rfind("rho=", 0) == 0) {     // code/phase correction correlation (M4)
                        s.rho = std::stod(f[k].substr(4));
                    } else if (f[k].rfind("lvl=", 0) == 0) {     // declared level step
                        s.level_step_m = std::stod(f[k].substr(4));
                    }
                    // Unknown key=value tokens are ignored (forward-compatible).
                }
            } else if (tag == "B") {
                if (!have_cur || f.size() < 4) { ok = false; return completed; }
                satSolution(f[1]).code_bias_m[f[2]] = std::stod(f[3]);
                // Fields >= 5, in any order: the positional post-emit code disc counter
                // (RTA-4) and the `isc=` key=value token (RF-0f).  A field containing
                // '=' is never parsed as the counter, as with the C record's iode=/oiod=
                // tokens; otherwise `isc=obs` would reach std::stoi and throw on a file
                // whose producer did not serialize disc counters.
                for (std::size_t k = 4; k < f.size(); ++k) {
                    if (f[k].rfind("isc=", 0) == 0) {
                        // Only the value "obs" is recognized; any other value is ignored.
                        if (f[k].substr(4) == "obs")
                            satSolution(f[1]).isc_observed.insert(f[2]);
                    } else if (f[k].rfind("lvl=", 0) == 0) {   // R-A: declared follow step
                        satSolution(f[1]).cb_level_step_m[f[2]] = std::stod(f[k].substr(4));
                    } else if (f[k].find('=') == std::string::npos && !f[k].empty()) {
                        try {
                            cur.serialized_disc.code[f[1] + "|" + f[2]] = std::stoi(f[k]);
                        } catch (...) { /* malformed counter: ignored */ }
                    }
                }
            } else if (tag == "P") {
                if (!have_cur || f.size() < 6) { ok = false; return completed; }
                NetworkPhaseBias pb;
                pb.bias_m            = std::stod(f[3]);
                pb.signal_integer    = (std::stoi(f[4]) != 0);
                pb.wide_lane_integer = std::stoi(f[5]);
                // Fields >= 7, in any order: the positional post-emit phase disc counter
                // (a bare int, RTA-4) and key=value tokens such as the σ token
                // sigma=<val> (T3d), the hold generation gen=<n> and the chain component
                // cmp=<n>.  Each field is dispatched by its shape, as in the
                // S line, so the two forms coexist.
                for (std::size_t k = 6; k < f.size(); ++k) {
                    if (f[k].rfind("sigma=", 0) == 0)
                        pb.sigma_m = std::stod(f[k].substr(6));
                    else if (f[k].rfind("sigc=", 0) == 0)   // combined phase-correction σ (M4)
                        pb.sigc_m = std::stod(f[k].substr(5));
                    else if (f[k].rfind("gen=", 0) == 0)    // hold generation
                        pb.hold_generation =
                            static_cast<std::uint32_t>(std::stoul(f[k].substr(4)));
                    else if (f[k].rfind("cmp=", 0) == 0)    // chain component of the bias
                        pb.chain_component =
                            static_cast<std::uint32_t>(std::stoul(f[k].substr(4)));
                    else if (f[k].find('=') == std::string::npos)
                        cur.serialized_disc.phase[f[1] + "|" + f[2]] = std::stoi(f[k]);
                }
                satSolution(f[1]).phase_bias[f[2]] = pb;
            } else if (tag == "R") {   // retro-bump satellite set, per-sat disc (B1)
                if (!have_cur) { ok = false; return completed; }
                // A field holding '=' is a key=value token (ignorable by the legend), never a satellite.
                for (std::size_t k = 1; k < f.size(); ++k)
                    if (!f[k].empty() && f[k].find('=') == std::string::npos) cur.retro_sats.insert(f[k]);
            } else if (tag == "U") {   // per-sat URA quality channel (B1)
                if (!have_cur || f.size() < 3) { ok = false; return completed; }
                NetworkSatSolution& s = satSolution(f[1]);
                s.clock_ura_m = std::stod(f[2]);
                s.has_ura     = true;
            } else if (tag == "K") {   // a station of the link-ionosphere records (card NIW)
                if (!have_cur || f.size() < 5) { ok = false; return completed; }
                NetworkProductSite site;
                site.name = f[1];
                for (std::size_t a = 0; a < 3; ++a) site.ecef[a] = std::stod(f[2 + a]);
                cur.link_sites.push_back(std::move(site));
            } else if (tag == "L") {   // one link's slant ionosphere at this epoch (card NIW)
                if (!have_cur || f.size() < 6) { ok = false; return completed; }
                NetworkProductLinkIono link;
                link.station       = f[1];
                link.sat           = f[2];
                link.elevation_deg = std::stod(f[3]);
                link.iono_m        = std::stod(f[4]);
                link.integer       = f[5] == "1";
                cur.link_iono.push_back(std::move(link));
            } else if (tag == "T" || tag == "Y") {
                // Reserved for the producer's tile form of the ionosphere (card NIW, option B: a tile header and a
                // tile's per-satellite plane).  A reader of this build skips them without flagging the stream, so
                // that form can be added without a second change of the readers.
            } else if (tag == "G") {   // per-epoch wall-clock time of generation (RT0-4)
                if (!have_cur || f.size() < 3) { ok = false; return completed; }
                cur.epoch.generation_time.week = std::stoi(f[1]);
                cur.epoch.generation_time.tow  = std::stod(f[2]);
            } else if (tag == "I") {   // per-epoch solution-generation id (RTA-3)
                if (!have_cur || f.size() < 2) { ok = false; return completed; }
                cur.epoch.generation_id = static_cast<uint32_t>(std::stoul(f[1]));
            } else if (tag == "H") {   // epoch-status heartbeat, positional (RTA-10)
                if (f.size() < 7) { ok = false; return completed; }
                // An H line always begins a new epoch unit: the producer writes it
                // immediately before an emitted epoch's E line, or standalone for a
                // fully withheld epoch.  It therefore completes the epoch under
                // assembly as the next E line would.  This bounds a live tail's
                // latency across withheld stretches: the withheld epoch's H both
                // flushes the previous emitted epoch and surfaces the status.
                if (have_cur) {
                    completed = std::move(cur);
                    cur       = NetworkProductRecord{};
                    sat_index.clear();
                    have_cur = false;
                }
                NetworkProducerStatus st;
                st.time.week        = std::stoi(f[1]);
                st.time.tow         = std::stod(f[2]);
                st.state            = NetworkProducerStatus::parseState(f[3]);
                st.sigma0           = std::stod(f[4]);
                st.n_sats_published = std::stoi(f[5]);
                st.withheld         = f[6];
                latest_status   = st;
                pending_h       = st;
                pending_h_valid = true;
                if (track_statuses) statuses.push_back(st);
            } else if (tag == "S") {   // S-basis contract: v2 header (B6) or re-broadcast (RTA-5)
                if (f.size() >= 11) {
                    SbasisContract c;
                    c.present = true;
                    c.decl.reference_receiver_id = f[1];
                    c.decl.bias_sign             = std::stod(f[2]);
                    c.decl.windup_yaw_model_id   = f[3];
                    c.decl.amb_datum       = static_cast<SbasisDeclaration::AmbDatum>(std::stoi(f[4]));
                    c.decl.isb_datum       = static_cast<SbasisDeclaration::IsbDatum>(std::stoi(f[5]));
                    c.decl.emit_code_bias  = (std::stoi(f[6]) != 0);
                    c.decl.code_bias_datum = static_cast<SbasisDeclaration::CodeBiasDatum>(std::stoi(f[7]));
                    c.disc_threshold_m     = std::stod(f[8]);
                    c.emit_clock_disc      = (std::stoi(f[9]) != 0);
                    c.apriori_product_id   = f[10];
                    // Trailing fields 12+: '<const>:<pivot_sat>' realized-pivot
                    // entries, plus key=value extensions such as 'gid=' / 'stale='
                    // (RTA-3, RTA-11) and 'frame=' / 'cepoch=' / 'atx=' / 'oref='
                    // (RTA-12).  Unknown shapes are ignored (forward-compatible).
                    for (std::size_t k = 11; k < f.size(); ++k) {
                        if (f[k].rfind("gid=", 0) == 0) {
                            c.generation_id = static_cast<uint32_t>(std::stoul(f[k].substr(4)));
                        } else if (f[k].rfind("stale=", 0) == 0) {
                            c.staleness_horizon_s = std::stod(f[k].substr(6));
                        } else if (f[k].rfind("cbjump=", 0) == 0) {
                            c.code_bias_jump_test = (std::stoi(f[k].substr(7)) != 0);
                        } else if (f[k].rfind("clkset=", 0) == 0) {
                            c.clock_disc_on_set_change = (std::stoi(f[k].substr(7)) != 0);
                        } else if (f[k].rfind("frame=", 0) == 0) {
                            c.frame_id = f[k].substr(6);
                        } else if (f[k].rfind("cepoch=", 0) == 0) {
                            c.coord_epoch = f[k].substr(7);
                        } else if (f[k].rfind("atx=", 0) == 0) {
                            c.atx_id = f[k].substr(4);
                        } else if (f[k].rfind("oref=", 0) == 0) {
                            c.orbit_ref = f[k].substr(5);
                        } else if (f[k].rfind("pdr=", 0) == 0) {
                            c.decl.eq34_datum_receiver = f[k].substr(4);   // diagnostic
                        } else if (f[k].rfind("agek=", 0) == 0) {
                            c.age_scale_k = std::stod(f[k].substr(5));      // age-scaling coeff (M4)
                        } else if (f[k].rfind("discfrac=", 0) == 0) {
                            c.disc_threshold_frac_cycles = std::stod(f[k].substr(9));  // per-λ jump gate (H3)
                        } else if (f[k].rfind("discpv=", 0) == 0) {
                            c.disc_phase_visible_min_sats = std::stoi(f[k].substr(7));  // phase-visible step test
                        } else if (f[k].rfind("discscope=", 0) == 0) {
                            c.disc_mark_scope_channel = (f[k].substr(10) == "channel");  // disc mark scope
                        } else if (f[k].rfind("dmscope=", 0) == 0) {
                            c.datum_mark_clock_scope = (f[k].substr(8) == "clock");  // datum-change mark scope
                        } else if (f[k].rfind("cbsetskip=", 0) == 0) {
                            c.code_disc_skip_set_change = (f[k].substr(10) == "1");  // code set-change term dropped
                        } else if (f[k].rfind("liono=", 0) == 0) {
                            c.link_iono = (f[k].substr(6) == "1");  // the K and L records (card NIW)
                        } else if (f[k].rfind("wumode=", 0) == 0) {
                            // Wind-up mode the producer ran, stored verbatim so a mode a
                            // later build adds survives a round trip.  Dispatched here,
                            // ahead of the ':' pivot fallback, like the other
                            // key=value tokens.
                            c.windup_mode = f[k].substr(7);
                        } else if (f[k].rfind("pbhold=", 0) == 0) {
                            const int ph = std::stoi(f[k].substr(7));
                            c.emit_pb_hold = (ph != 0);               // phase-bias hold
                            c.emit_pb_hold_phase_clock = (ph == 2);   // phase-clock mode
                            // pbhold=4 (the removed block member) still reads as a
                            // smoothed hold, so an older product file keeps its meaning.
                            c.emit_pb_hold_smoothed    = (ph == 3 || ph == 4);   // smoothed mode
                        } else if (f[k].rfind("hsig=", 0) == 0) {
                            c.h_sigma0_source = f[k].substr(5);   // sigma0 statistic id (H-rider)
                        } else if (f[k].rfind("cbpin=", 0) == 0) {
                            // Code-bias IF pin pair, "<const>:<s1>-<s2>" (§1.5).  Dispatched
                            // before the ':' pivot fallback below, because the value
                            // itself contains a ':'.
                            const std::string v = f[k].substr(6);
                            const auto colon = v.find(':');
                            if (colon != std::string::npos)
                                c.cb_pin_pair[v.substr(0, colon)] = v.substr(colon + 1);
                        } else if (f[k].rfind("gfpin=", 0) == 0) {
                            // Geometry-free datum pair, "<const>:<s1>-<s2>" (or the
                            // '+'-joined per-family form).  Dispatched before the ':' pivot
                            // fallback for the same reason as cbpin=.  The value after the
                            // first ':' is stored verbatim, so a future multi-family value
                            // survives a round-trip through a reader that predates it
                            // (Odijk rd 3b).
                            const std::string v = f[k].substr(6);
                            const auto colon = v.find(':');
                            if (colon != std::string::npos)
                                c.gf_pin_pair[v.substr(0, colon)] = v.substr(colon + 1);
                        } else if (f[k].rfind("sat_gf_datum=", 0) == 0) {
                            // The value the geometry-free datum was pinned at ("zero" |
                            // "broadcast_tgd"), stored verbatim so an unknown future mode
                            // survives a round-trip through this reader rather than being
                            // normalized away (RF-0d).  Dispatched before the ':' pivot
                            // fallback, like the two tokens above: a future value that
                            // contains a ':' would otherwise be read as a pivot entry.
                            c.sat_gf_datum = f[k].substr(13);
                        } else {
                            const auto colon = f[k].find(':');
                            if (colon != std::string::npos)
                                c.decl.clock_pivot_sat[f[k].substr(0, colon)] = f[k].substr(colon + 1);
                        }
                    }
                    // Repeated S lines (RTA-5): each receipt updates the reader's
                    // current contract state (the batch contract_out ends as the last
                    // one) and is also stamped on the record of the epoch it precedes
                    // (contract_refresh), so a consumer can re-run checkContract on
                    // every receipt at its position in the stream.
                    contract        = c;
                    pending_s       = c;
                    pending_s_valid = true;
                } else if (track_contract) {
                    ok = false;   // short/malformed S line: flag it, keep parsing epochs
                }
                // A short 'S' line without contract tracking (2-arg read) stays a
                // valid, ignored line.
            } else {
                ok = false;   // unknown tag: flag it, keep parsing
            }
        } catch (const std::exception&) {
            ok = false;       // malformed numeric field: flag it, skip the rest of the line
        }
        return completed;
    }

    /// Flush the trailing epoch (batch read at EOF).  A live tail never calls
    /// this: its trailing epoch may still be growing on disk.
    std::optional<NetworkProductRecord> finish() {
        std::optional<NetworkProductRecord> completed;
        closeDeclBlock();   // a trailing N block still becomes the reader's current one
        if (have_cur) {
            completed = std::move(cur);
            cur = NetworkProductRecord{};
            sat_index.clear();
            have_cur = false;
        }
        return completed;
    }
};

// ---- The read() loop of commit 42e7742 around it ----

std::vector<NetworkProductRecord> read(const std::string& path, SbasisContract* contract_out, bool* ok,
                                       std::vector<NetworkProducerStatus>* statuses_out) {
    std::vector<NetworkProductRecord> out;
    if (contract_out) *contract_out = SbasisContract{};
    if (statuses_out) statuses_out->clear();
    std::ifstream in(path);
    if (!in) { if (ok) *ok = false; return out; }
    LineAssembler assembler;
    assembler.track_contract = (contract_out != nullptr);
    assembler.track_statuses = (statuses_out != nullptr);
    std::string line;
    while (std::getline(in, line))
        if (auto rec = assembler.consume(line)) out.push_back(std::move(*rec));
    if (auto rec = assembler.finish()) out.push_back(std::move(*rec));
    if (contract_out && assembler.contract.present) *contract_out = assembler.contract;
    if (ok) *ok = assembler.ok;
    if (statuses_out) *statuses_out = std::move(assembler.statuses);
    return out;
}

/// What a tail's single poll of a whole file returns: every completed epoch (no finish()).
std::vector<NetworkProductRecord> tailOnce(const std::string& path) {
    std::vector<NetworkProductRecord> out;
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    LineAssembler assembler;
    assembler.track_contract = true;
    std::size_t p = 0, nl;
    while ((nl = text.find('\n', p)) != std::string::npos) {
        if (auto rec = assembler.consume(text.substr(p, nl - p))) out.push_back(std::move(*rec));
        p = nl + 1;
    }
    return out;
}

}  // namespace c8_reference

// ---- Field-by-field comparison: the first difference, "" when equal; doubles bit for bit ----

bool sameBits(double a, double b) { return std::memcmp(&a, &b, sizeof(double)) == 0; }
bool sameTime(const GnssTime& a, const GnssTime& b) { return a.week == b.week && sameBits(a.tow, b.tow); }

template <class M, class Eq> bool sameMap(const M& a, const M& b, Eq eq) {
    if (a.size() != b.size()) return false;
    for (auto i = a.begin(), j = b.begin(); i != a.end(); ++i, ++j)
        if (i->first != j->first || !eq(i->second, j->second)) return false;
    return true;
}
bool sameDoubleMap(const std::map<std::string, double>& a, const std::map<std::string, double>& b) {
    return sameMap(a, b, [](double x, double y) { return sameBits(x, y); });
}

std::string diffPhaseBias(const NetworkPhaseBias& a, const NetworkPhaseBias& b) {
    if (!sameBits(a.bias_m, b.bias_m)) return "bias_m";
    if (a.signal_integer != b.signal_integer) return "signal_integer";
    if (a.wide_lane_integer != b.wide_lane_integer) return "wide_lane_integer";
    if (!sameBits(a.sigma_m, b.sigma_m)) return "sigma_m";
    if (!sameBits(a.sigc_m, b.sigc_m)) return "sigc_m";
    if (a.hold_generation != b.hold_generation) return "hold_generation";
    if (a.chain_component != b.chain_component) return "chain_component";
    return "";
}

std::string diffSat(const NetworkSatSolution& a, const NetworkSatSolution& b) {
    if (a.sat != b.sat) return "sat";
    if (a.has_clock != b.has_clock) return "has_clock";
    if (!sameBits(a.clock_c0_m, b.clock_c0_m)) return "clock_c0_m";
    if (!sameBits(a.clock_c1_m_s, b.clock_c1_m_s)) return "clock_c1_m_s";
    if (!sameBits(a.clock_ura_m, b.clock_ura_m)) return "clock_ura_m";
    if (a.has_ura != b.has_ura) return "has_ura";
    if (!sameBits(a.sigcc_m, b.sigcc_m)) return "sigcc_m";
    if (!sameBits(a.rho, b.rho)) return "rho";
    if (!sameBits(a.level_step_m, b.level_step_m)) return "level_step_m";
    if (!sameDoubleMap(a.cb_level_step_m, b.cb_level_step_m)) return "cb_level_step_m";
    if (a.clock_iode != b.clock_iode) return "clock_iode";
    if (a.orbit_iod_ssr != b.orbit_iod_ssr) return "orbit_iod_ssr";
    if (!sameTime(a.orbit_epoch, b.orbit_epoch)) return "orbit_epoch";
    if (!sameDoubleMap(a.code_bias_m, b.code_bias_m)) return "code_bias_m";
    if (a.isc_observed != b.isc_observed) return "isc_observed";
    if (!sameMap(a.phase_bias, b.phase_bias,
                 [](const NetworkPhaseBias& x, const NetworkPhaseBias& y) { return diffPhaseBias(x, y).empty(); }))
        return "phase_bias";
    return "";
}

std::string diffContract(const SbasisContract& a, const SbasisContract& b) {
    const SbasisDeclaration& x = a.decl;
    const SbasisDeclaration& y = b.decl;
    if (x.reference_receiver_id != y.reference_receiver_id) return "decl.reference_receiver_id";
    if (x.clock_pivot_sat != y.clock_pivot_sat) return "decl.clock_pivot_sat";
    if (x.amb_datum != y.amb_datum) return "decl.amb_datum";
    if (x.isb_datum != y.isb_datum) return "decl.isb_datum";
    if (!sameBits(x.broadcast_anchor_sigma_m, y.broadcast_anchor_sigma_m)) return "decl.broadcast_anchor_sigma_m";
    if (x.eq34_datum_receiver != y.eq34_datum_receiver) return "decl.eq34_datum_receiver";
    if (!sameBits(x.bias_sign, y.bias_sign)) return "decl.bias_sign";
    if (x.windup_yaw_model_id != y.windup_yaw_model_id) return "decl.windup_yaw_model_id";
    if (x.emit_code_bias != y.emit_code_bias) return "decl.emit_code_bias";
    if (x.code_bias_datum != y.code_bias_datum) return "decl.code_bias_datum";
    if (a.apriori_product_id != b.apriori_product_id) return "apriori_product_id";
    if (!sameBits(a.disc_threshold_m, b.disc_threshold_m)) return "disc_threshold_m";
    if (!sameBits(a.disc_threshold_frac_cycles, b.disc_threshold_frac_cycles)) return "disc_threshold_frac_cycles";
    if (a.disc_mark_scope_channel != b.disc_mark_scope_channel) return "disc_mark_scope_channel";
    if (a.datum_mark_clock_scope != b.datum_mark_clock_scope) return "datum_mark_clock_scope";
    if (a.code_disc_skip_set_change != b.code_disc_skip_set_change) return "code_disc_skip_set_change";
    if (a.disc_phase_visible_min_sats != b.disc_phase_visible_min_sats) return "disc_phase_visible_min_sats";
    if (a.emit_pb_hold != b.emit_pb_hold) return "emit_pb_hold";
    if (a.emit_pb_hold_phase_clock != b.emit_pb_hold_phase_clock) return "emit_pb_hold_phase_clock";
    if (a.emit_pb_hold_smoothed != b.emit_pb_hold_smoothed) return "emit_pb_hold_smoothed";
    if (a.emit_clock_disc != b.emit_clock_disc) return "emit_clock_disc";
    if (!sameBits(a.staleness_horizon_s, b.staleness_horizon_s)) return "staleness_horizon_s";
    if (!sameBits(a.age_scale_k, b.age_scale_k)) return "age_scale_k";
    if (a.code_bias_jump_test != b.code_bias_jump_test) return "code_bias_jump_test";
    if (a.clock_disc_on_set_change != b.clock_disc_on_set_change) return "clock_disc_on_set_change";
    if (a.h_sigma0_source != b.h_sigma0_source) return "h_sigma0_source";
    if (a.generation_id != b.generation_id) return "generation_id";
    if (a.frame_id != b.frame_id) return "frame_id";
    if (a.coord_epoch != b.coord_epoch) return "coord_epoch";
    if (a.atx_id != b.atx_id) return "atx_id";
    if (a.orbit_ref != b.orbit_ref) return "orbit_ref";
    if (a.cb_pin_pair != b.cb_pin_pair) return "cb_pin_pair";
    if (a.gf_pin_pair != b.gf_pin_pair) return "gf_pin_pair";
    if (a.sat_gf_datum != b.sat_gf_datum) return "sat_gf_datum";
    if (a.windup_mode != b.windup_mode) return "windup_mode";
    if (a.link_iono != b.link_iono) return "link_iono";
    if (a.present != b.present) return "present";
    return "";
}

std::string diffStatus(const NetworkProducerStatus& a, const NetworkProducerStatus& b) {
    if (!sameTime(a.time, b.time)) return "time";
    if (a.state != b.state) return "state";
    if (!sameBits(a.sigma0, b.sigma0)) return "sigma0";
    if (a.n_sats_published != b.n_sats_published) return "n_sats_published";
    if (a.withheld != b.withheld) return "withheld";
    return "";
}

std::string diffRecord(const NetworkProductRecord& a, const NetworkProductRecord& b) {
    const NetworkSolutionEpoch& x = a.epoch;
    const NetworkSolutionEpoch& y = b.epoch;
    if (!sameTime(x.epoch_time, y.epoch_time)) return "epoch.epoch_time";
    if (!sameTime(x.generation_time, y.generation_time)) return "epoch.generation_time";
    if (x.generation_id != y.generation_id) return "epoch.generation_id";
    if (x.iod_ssr != y.iod_ssr) return "epoch.iod_ssr";
    if (x.provider_id != y.provider_id) return "epoch.provider_id";
    if (x.solution_id != y.solution_id) return "epoch.solution_id";
    if (x.sats.size() != y.sats.size()) return "epoch.sats.size";
    for (std::size_t i = 0; i < x.sats.size(); ++i) {
        const std::string d = diffSat(x.sats[i], y.sats[i]);
        if (!d.empty()) return "epoch.sats[" + std::to_string(i) + "]." + d;
    }
    if (a.datum_changed != b.datum_changed) return "datum_changed";
    if (a.datum_consts != b.datum_consts) return "datum_consts";
    if (a.retro_sats != b.retro_sats) return "retro_sats";
    if (a.serialized_disc.clock != b.serialized_disc.clock) return "serialized_disc.clock";
    if (a.serialized_disc.code != b.serialized_disc.code) return "serialized_disc.code";
    if (a.serialized_disc.phase != b.serialized_disc.phase) return "serialized_disc.phase";
    if (const std::string d = diffContract(a.contract_refresh, b.contract_refresh); !d.empty())
        return "contract_refresh." + d;
    if (a.epoch_status.has_value() != b.epoch_status.has_value()) return "epoch_status.has_value";
    if (a.epoch_status)
        if (const std::string d = diffStatus(*a.epoch_status, *b.epoch_status); !d.empty()) return "epoch_status." + d;
    if (a.declaration_refresh.has_value() != b.declaration_refresh.has_value()) return "declaration_refresh.has_value";
    if (a.declaration_refresh && !(*a.declaration_refresh == *b.declaration_refresh)) return "declaration_refresh";
    if (a.link_sites.size() != b.link_sites.size()) return "link_sites.size";
    for (std::size_t i = 0; i < a.link_sites.size(); ++i) {
        const auto& s = a.link_sites[i];
        const auto& t = b.link_sites[i];
        if (s.name != t.name || !sameBits(s.ecef[0], t.ecef[0]) || !sameBits(s.ecef[1], t.ecef[1])
            || !sameBits(s.ecef[2], t.ecef[2]))
            return "link_sites[" + std::to_string(i) + "]";
    }
    if (a.link_iono.size() != b.link_iono.size()) return "link_iono.size";
    for (std::size_t i = 0; i < a.link_iono.size(); ++i) {
        const auto& s = a.link_iono[i];
        const auto& t = b.link_iono[i];
        if (s.station != t.station || s.sat != t.sat || !sameBits(s.elevation_deg, t.elevation_deg)
            || !sameBits(s.iono_m, t.iono_m) || s.integer != t.integer)
            return "link_iono[" + std::to_string(i) + "]";
    }
    return "";
}

/// Expect equal record lists; returns the number of records compared.
std::size_t expectSameRecords(const std::vector<NetworkProductRecord>& got,
                              const std::vector<NetworkProductRecord>& want, const std::string& tag) {
    EXPECT_EQ(got.size(), want.size()) << tag;
    const std::size_t n = std::min(got.size(), want.size());
    int reported = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const std::string d = diffRecord(got[i], want[i]);
        if (!d.empty() && reported++ < 5) ADD_FAILURE() << tag << ": record " << i << " differs in " << d;
    }
    return n;
}

/// Every read() form and a tail's poll of @p path against the reference.
void expectSameAsReference(const std::string& path, const std::string& tag) {
    {   // 4 arguments: the contract and the statuses
        SbasisContract c_new, c_ref;
        bool ok_new = true, ok_ref = true;
        std::vector<NetworkProducerStatus> s_new, s_ref;
        const auto r_new = NetworkProductReader::read(path, &c_new, &ok_new, &s_new);
        const auto r_ref = c8_reference::read(path, &c_ref, &ok_ref, &s_ref);
        expectSameRecords(r_new, r_ref, tag + " read/4");
        EXPECT_EQ(ok_new, ok_ref) << tag;
        EXPECT_EQ(diffContract(c_new, c_ref), "") << tag;
        ASSERT_EQ(s_new.size(), s_ref.size()) << tag;
        for (std::size_t i = 0; i < s_new.size(); ++i) EXPECT_EQ(diffStatus(s_new[i], s_ref[i]), "") << tag << i;
    }
    {   // 3 arguments: the contract, no statuses
        SbasisContract c_new, c_ref;
        bool ok_new = true, ok_ref = true;
        expectSameRecords(NetworkProductReader::read(path, &c_new, &ok_new),
                          c8_reference::read(path, &c_ref, &ok_ref, nullptr), tag + " read/3");
        EXPECT_EQ(ok_new, ok_ref) << tag;
        EXPECT_EQ(diffContract(c_new, c_ref), "") << tag;
    }
    {   // 2 arguments: no contract (a short S line is not flagged)
        bool ok_new = true, ok_ref = true;
        expectSameRecords(NetworkProductReader::read(path, &ok_new),
                          c8_reference::read(path, nullptr, &ok_ref, nullptr), tag + " read/2");
        EXPECT_EQ(ok_new, ok_ref) << tag;
    }
    {   // the live path: one poll of the whole file
        NetworkProductTail tail(path);
        expectSameRecords(tail.poll(), c8_reference::tailOnce(path), tag + " tail");
    }
}

std::string writeFile(const std::string& name, const std::string& text, bool crlf = false) {
    std::string bytes;
    for (char ch : text) {
        if (ch == '\n' && crlf) bytes += '\r';
        bytes += ch;
    }
    const auto p = gnss_test::tempDir() / name;
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << bytes;
    return p.string();
}

// One line per form; each malformed field sits on its own line inside a valid epoch.
const char* kSyntheticLines =
    "# gnss_network_product v2\n"
    "\n"
    "S,REF00XXX,-1,wu93,1,2,1,0,0.25,1,igs_final,G:G05,E:E11,gid=7,stale=30.5,cbjump=1,clkset=0,frame=IGS20,"
    "cepoch=2026.4,atx=igs20_2380,oref=COD,pdr=PDR00XXX,agek=0.002,discfrac=0.12,discpv=4,discscope=channel,"
    "dmscope=clock,cbsetskip=1,liono=1,wumode=accumulated,pbhold=2,hsig=sigma0_post,cbpin=G:C1C-C2W,"
    "gfpin=E:C1C-C5Q+L1C-L5Q,sat_gf_datum=broadcast_tgd,future=1\n"
    "N,G,1,ph=L1C,co=C1C+C1W,comp=C1X,dph=L1C,dco=C1C\n"
    "N,G,2,ph=L2W,co=C2W,unknown=1\n"
    "N,E,5\n"
    "H,2400,345600,ok,1.25,30,-\n"
    "E,2400,345600,12,1,2,1,GE\n"
    "C,G05,-0.4681528706065427,1.5e-9,3,iode=45,oiod=12,oepoch=2400:345570.5,sigcc=0.031,rho=0.25,lvl=0.002,zz=9\n"
    "C,G06,0.383617493582736\n"
    "C,G07,1e-5,=x\n"
    "B,G05,C1C,-3.210840064074627,4\n"
    "B,G05,C1W,-1.3735508689840665,isc=obs,lvl=0.01,x1\n"
    "B,G05,C2W,2.5,isc=nope\n"
    "P,G05,L1C,33.15067509345612,0,1,0,sigma=0.004,sigc=0.006,gen=3,cmp=2\n"
    "P,G05,L2W,56.0597213414529,1,-2,5\n"
    "U,G05,0.15\n"
    "R,G05,G06,key=1,,G07\n"
    "K,STA100XXX,-2148744.1,-3794589.7,4919861.0\n"
    "L,STA100XXX,G05,45.5,3.25,1\n"
    "L,STA100XXX,G06,10.0,-0.5,0\n"
    "T,whatever,1,2\n"
    "Y,whatever\n"
    "G,2400,345601.25\n"
    "I,42\n"
    "Q,unknown,tag\n"
    "E,2400,345630,12,1,2\n"
    "C,G05,1.5abc\n"
    "C,G06, 2.5\n"
    "C,G07,+3.5\n"
    "C,G08,0x1p3\n"
    "C,G09,inf\n"
    "C,G10,nan\n"
    "C,G11,1e999\n"
    "C,G12,1e-310\n"
    "C,G13,-0\n"
    "C,G14,\n"
    "C,G15,.5\n"
    "C,G16,5.\n"
    "C,G17,1,2,99999999999\n"
    "C,G18,1,2, 7\n"
    "C,G19,1,2,+7\n"
    "C,G20,1,2,7x\n"
    "P,G05,L1C,1.0,0,1,gen=-1\n"
    "P,G06,L1C,1.0,0,1,gen=99999999999\n"
    "P,G07,L1C,1.0,0x1,1\n"
    "P,G08,L1C,1.0,0,1,cmp=+4\n"
    "B,G09,C1C,1.0,99999999999\n"
    "E,2400,345660,12,1,2,0,iod=3\n"
    "E,2400,345690,x,1,2\n"
    "C,G05\n"
    "B,G05,C1C\n"
    "P,G05,L1C,1,0\n"
    "U,G05\n"
    "K,STA\n"
    "L,STA,G05\n"
    "G,2400\n"
    "I\n"
    "H,2400,345720,partial,0.5,10\n"
    "H,2400,345720,withheld_gate,2.5,0,G05+G06\n"
    "S,short\n"
    "E,2400,345750,12,1,2\n"
    "U,G05,0.25\n";

}  // namespace
}  // namespace GnssProcessor

using namespace GnssProcessor;

TEST(NetworkProductReaderFields, RealProductFilesAsTheReferenceReader) {
    const char* list = std::getenv("GNSS_NETWORK_PRODUCT_FILES");
    if (!list || !*list) GTEST_SKIP() << "GNSS_NETWORK_PRODUCT_FILES not set";
    std::stringstream ss(list);
    std::string path;
    int files = 0;
    while (std::getline(ss, path, ';')) {
        if (path.empty()) continue;
        ASSERT_TRUE(std::filesystem::exists(path)) << path;
        expectSameAsReference(path, path);
        ++files;
    }
    EXPECT_GT(files, 0);
}

TEST(NetworkProductReaderFields, SyntheticLinesAsTheReferenceReader) {
    expectSameAsReference(writeFile("synthetic_lf.txt", kSyntheticLines), "synthetic LF");
    expectSameAsReference(writeFile("synthetic_crlf.txt", kSyntheticLines, true), "synthetic CRLF");
    // Without a trailing newline, and an empty file.
    std::string cut = kSyntheticLines;
    cut.pop_back();
    expectSameAsReference(writeFile("synthetic_cut.txt", cut), "synthetic, no final newline");
    expectSameAsReference(writeFile("empty.txt", ""), "empty");

    // The records the synthetic file must give (so that the comparison is not of two empty lists).
    bool ok = true;
    SbasisContract contract;
    const auto recs = NetworkProductReader::read(writeFile("synthetic_check.txt", kSyntheticLines), &contract, &ok);
    EXPECT_FALSE(ok);   // the unknown tag and the malformed fields flag the stream
    ASSERT_GE(recs.size(), 4u);
    EXPECT_TRUE(contract.present);
    EXPECT_EQ(contract.generation_id, 7u);
    EXPECT_EQ(contract.cb_pin_pair.at("G"), "C1C-C2W");
    ASSERT_FALSE(recs[0].epoch.sats.empty());
    EXPECT_EQ(recs[0].epoch.sats[0].clock_iode, 45);
    EXPECT_EQ(recs[0].link_iono.size(), 2u);
    EXPECT_EQ(recs[0].epoch.generation_id, 42u);
}

TEST(NetworkProductReaderFields, AShortLineReadsNoFieldOfALongerLineBefore) {
    const std::string text =
        "E,2400,345600,12,1,2,1,GE\n"
        "P,G05,L1C,1.5,1,3,sigma=0.25,sigc=0.5,gen=3,cmp=2,7\n"
        "P,G06,L2W,2.5,0,4\n"
        "C,G05,1.0,2.0,3,iode=5,oiod=6,sigcc=0.1\n"
        "C,G06,4.0\n"
        "B,G05,C1C,1.0,isc=obs,lvl=0.5,9\n"
        "B,G06,C2W,2.0\n"
        "N,G,1,ph=L1C,co=C1C\n"
        "N,G,2\n"
        "E,2400,345630,12,1,2\n";
    const std::string path = writeFile("long_short.txt", text);
    expectSameAsReference(path, "long then short");

    const auto recs = NetworkProductReader::read(path);
    ASSERT_EQ(recs.size(), 2u);
    const auto& sats = recs[0].epoch.sats;
    ASSERT_EQ(sats.size(), 2u);
    const NetworkSatSolution& g06 = sats[1];
    ASSERT_EQ(g06.sat, "G06");
    const NetworkPhaseBias& pb = g06.phase_bias.at("L2W");
    EXPECT_EQ(pb.bias_m, 2.5);
    EXPECT_EQ(pb.sigma_m, 0.0);
    EXPECT_EQ(pb.sigc_m, 0.0);
    EXPECT_EQ(pb.hold_generation, 0u);
    EXPECT_EQ(pb.chain_component, 0u);
    EXPECT_EQ(recs[0].serialized_disc.phase.count("G06|L2W"), 0u);
    EXPECT_EQ(g06.clock_c0_m, 4.0);
    EXPECT_EQ(g06.clock_c1_m_s, 0.0);
    EXPECT_EQ(g06.clock_iode, -1);
    EXPECT_EQ(recs[0].serialized_disc.clock.count("G06"), 0u);
    EXPECT_EQ(g06.isc_observed.count("C2W"), 0u);
    EXPECT_EQ(g06.cb_level_step_m.count("C2W"), 0u);
    EXPECT_EQ(recs[0].serialized_disc.code.count("G06|C2W"), 0u);
    ASSERT_TRUE(recs[1].declaration_refresh.has_value());
    EXPECT_TRUE(recs[1].declaration_refresh->bands.at("G").at('2').phase.empty());
}

TEST(NetworkProductReaderFields, ReservedVectorsGiveTheSameRecords) {
    // The reader reserves its record vector at the count of E lines of six fields or more and each epoch's
    // satellite vector at the previous epoch's count.  Epochs here rise and fall in satellite count (so a reserve
    // is exceeded and over-provisioned), close by H or E, and are mixed with E lines that start no record: too
    // short, a malformed number, and a tag that only starts with 'E'.
    std::string text = "S,REF00XXX,-1,wu93,1,2,1,0,0.25,1,igs_final\n";
    const int counts[] = { 3, 7, 1, 0, 12, 12, 2, 40, 5, 33 };
    int tow = 345600;
    std::size_t expected_records = 0;
    for (int e = 0; e < 10; ++e, tow += 30) {
        if (e % 3 == 1) text += "H,2400," + std::to_string(tow) + ",ok,1.0,30,-\n";
        text += "E,2400," + std::to_string(tow) + ",12,1,2\n";
        ++expected_records;
        for (int s = counts[e]; s > 0; --s) {   // satellites in descending order, so the sat index is exercised
            const std::string sat = (s < 10 ? "G0" : "G") + std::to_string(s);
            text += "C," + sat + ",0." + std::to_string(s) + ",0," + std::to_string(e) + "\n";
            text += "B," + sat + ",C1C,1.25," + std::to_string(s) + "\n";
            text += "P," + sat + ",L1C,2.5,0,1," + std::to_string(e) + "\n";
        }
        if (e == 4) text += "E,2400,1,2\n";              // too short: no record
        if (e == 6) text += "E,2400,x,12,1,2\n";         // a malformed number: the epoch closes, no record starts
        if (e == 7) text += "EX,2400,1,2,3,4,5\n";       // an unknown tag
    }
    const std::string path = writeFile("reserved_vectors.txt", text);
    expectSameAsReference(path, "reserved vectors");

    bool ok = true;
    const auto recs = NetworkProductReader::read(path, &ok);
    EXPECT_FALSE(ok);
    ASSERT_EQ(recs.size(), expected_records);
    for (std::size_t e = 0; e < recs.size(); ++e) {
        // The malformed E line completes epoch 6 and starts no record, so the next E line completes nothing and
        // every record keeps its own satellites.
        EXPECT_EQ(recs[e].epoch.sats.size(), static_cast<std::size_t>(counts[e])) << e;
        for (const auto& s : recs[e].epoch.sats) {
            EXPECT_EQ(s.code_bias_m.size(), 1u);
            EXPECT_EQ(s.phase_bias.size(), 1u);
        }
    }
}
