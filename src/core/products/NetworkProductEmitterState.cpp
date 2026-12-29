/**
 * @file NetworkProductEmitterState.cpp
 * @brief The network product emitter's stream state in a snapshot: its lines written and read back.
 */

#include "products/NetworkProductEmitter.hpp"
#include "products/StateText.hpp"

#include <fmt/format.h>

#include <array>
#include <cerrno>
#include <cstdlib>
#include <istream>
#include <ostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {
namespace {

/// Strict full-consumption int parse.
bool parseStateI(const std::string& s, int& v) {
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    const long r = std::strtol(s.c_str(), &end, 10);
    v = static_cast<int>(r);
    return end == s.c_str() + s.size() && errno != ERANGE;
}

} // namespace

void NetworkProductEmitter::serializeState(std::ostream& os) const {
    // The header carries the construction parameters, so a restore into a
    // differently configured emitter fails (a second check in addition to the
    // snapshot's config fingerprint).  fmt "{}" writes the shortest round-trip
    // double.  v1 (three parameters) is written when both optional discontinuity
    // channels are off and the fractional-cycle mode is not armed, so a
    // default-config snapshot is byte-identical to pre-channel builds and old
    // snapshots restore into emitters with the channels off; v2 appends the two
    // channel flags when either is armed.
    if (disc_pv_min_sats_ > 0) {
        // v4 = the v3 fields plus the phase-visible step test's minimum voter count.
        // Written only when the test is armed, so every other snapshot stays v1 to v3.
        os << "EMITTER,v4," << fmt::format("{}", disc_threshold_m_) << ','
           << (emit_clock_disc_ ? 1 : 0) << ','
           << fmt::format("{}", staleness_horizon_s_) << ','
           << (code_bias_jump_test_ ? 1 : 0) << ','
           << (clock_disc_on_set_change_ ? 1 : 0) << ','
           << fmt::format("{}", disc_threshold_frac_cycles_) << ','
           << disc_pv_min_sats_ << '\n';
    } else if (disc_threshold_frac_cycles_ > 0.0) {
        // v3 = the v2 fields plus the H3 per-λ fractional-cycle threshold.  Written
        // only when the fractional mode is armed, so a legacy (frac == 0) snapshot
        // stays v1 or v2 and is byte-identical to a pre-H3 build.
        os << "EMITTER,v3," << fmt::format("{}", disc_threshold_m_) << ','
           << (emit_clock_disc_ ? 1 : 0) << ','
           << fmt::format("{}", staleness_horizon_s_) << ','
           << (code_bias_jump_test_ ? 1 : 0) << ','
           << (clock_disc_on_set_change_ ? 1 : 0) << ','
           << fmt::format("{}", disc_threshold_frac_cycles_) << '\n';
    } else if (!code_bias_jump_test_ && !clock_disc_on_set_change_) {
        os << "EMITTER,v1," << fmt::format("{}", disc_threshold_m_) << ','
           << (emit_clock_disc_ ? 1 : 0) << ','
           << fmt::format("{}", staleness_horizon_s_) << '\n';
    } else {
        os << "EMITTER,v2," << fmt::format("{}", disc_threshold_m_) << ','
           << (emit_clock_disc_ ? 1 : 0) << ','
           << fmt::format("{}", staleness_horizon_s_) << ','
           << (code_bias_jump_test_ ? 1 : 0) << ','
           << (clock_disc_on_set_change_ ? 1 : 0) << '\n';
    }
    for (const auto& [k, v] : disc_counter_)       os << "ep," << k << ',' << v << '\n';
    for (const auto& [k, v] : last_phase_bias_)
        os << "epb," << k << ',' << fmt::format("{}", v) << '\n';
    for (const auto& [k, v] : clock_disc_counter_) os << "ecc," << k << ',' << v << '\n';
    for (const auto& s : seen_clock_sats_)         os << "ecs," << s << '\n';
    for (const auto& [k, v] : code_disc_counter_)  os << "ecd," << k << ',' << v << '\n';
    for (const auto& [k, v] : last_code_bias_)
        os << "ecb," << k << ',' << fmt::format("{}", v) << '\n';
    for (const auto& [chan, sats] : prev_code_satset_) {
        os << "ess," << chan << ',';
        bool first = true;
        for (const auto& s : sats) {
            if (!first) os << ';';
            os << s;
            first = false;
        }
        os << '\n';
    }
    for (const auto& [sat, bands] : prev_band_tuple_) {
        os << "ebt," << sat << ',';
        for (char b : bands) os << b;
        os << '\n';
    }
    // Clock set-change tracker (only populated when clock_disc_on_set_change_ is
    // armed, so a default-config section carries no eks lines).
    for (const auto& [cst, sats] : prev_clock_satset_) {
        os << "eks," << cst << ',';
        bool first = true;
        for (const auto& s : sats) {
            if (!first) os << ';';
            os << s;
            first = false;
        }
        os << '\n';
    }
    for (const auto& [k, v] : phase_last_seen_s_)
        os << "elp," << k << ',' << fmt::format("{}", v) << '\n';
    for (const auto& [k, v] : code_last_seen_s_)
        os << "elc," << k << ',' << fmt::format("{}", v) << '\n';
    for (const auto& [k, v] : clock_last_seen_s_)
        os << "elk," << k << ',' << fmt::format("{}", v) << '\n';
    // Pending forced-bump state (RT0-5, B1): the deferred datum bumps that still
    // have to land after a resume.  efa is always written, so an all-defaults
    // emitter still round-trips a non-empty section.
    os << "efa," << (force_all_bump_ ? 1 : 0) << '\n';
    if (!forced_bump_consts_.empty()) {
        os << "efc,";
        for (char c : forced_bump_consts_) os << c;
        os << '\n';
    }
    // Under the per-channel scope the mark's channel mask is part of the pending
    // state; without it a resume would land a mark on fewer channels as a mark on
    // all channels.  The third field is written only under that scope, so
    // a legacy (satellite-scope) snapshot is byte-identical to a pre-MS build and
    // restores into either scope.
    for (const auto& s : forced_bump_sats_) {
        os << "efs," << s;
        if (disc_mark_scope_channel_) {
            const auto it = forced_bump_chan_.find(s);
            os << ',' << (it == forced_bump_chan_.end()
                              ? static_cast<unsigned>(kDiscChanAll) : it->second);
        }
        os << '\n';
    }
    // The phase-visible test's baselines and its previous emission (v4 only; the
    // edge counters' previous voter and group sets are telemetry and restart empty).
    if (disc_pv_min_sats_ > 0) {
        for (const auto& [k, b] : last_pv_)
            os << "epv," << k << ',' << fmt::format("{}", b.cmp_m) << ','
               << fmt::format("{}", b.epoch_s) << '\n';
        os << "epe," << (have_prev_emit_ ? 1 : 0) << ',' << fmt::format("{}", prev_emit_epoch_s_)
           << '\n';
    }
    os << "EEND\n";
}

bool NetworkProductEmitter::restoreState(std::istream& is) {
    std::string line;
    if (!std::getline(is, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    {
        const std::vector<std::string> h = state_text::splitCsv(line);
        // v1 = the three legacy parameters (both optional channels implicitly off);
        // v2 appends the code-bias jump-test and clock set-change flags; v3 appends
        // the fractional-cycle threshold to v2.
        const bool v1 = (h.size() == 5 && h[0] == "EMITTER" && h[1] == "v1");
        const bool v2 = (h.size() == 7 && h[0] == "EMITTER" && h[1] == "v2");
        const bool v3 = (h.size() == 8 && h[0] == "EMITTER" && h[1] == "v3");
        const bool v4 = (h.size() == 9 && h[0] == "EMITTER" && h[1] == "v4");
        if (!v1 && !v2 && !v3 && !v4) return false;
        double thr = 0.0, stale = 0.0, frac = 0.0;
        int clk = 0, cbj = 0, cks = 0, pvmin = 0;
        if (!state_text::parseD(h[2], thr) || !parseStateI(h[3], clk) || !state_text::parseD(h[4], stale))
            return false;
        if ((v2 || v3 || v4) && (!parseStateI(h[5], cbj) || !parseStateI(h[6], cks)))
            return false;
        if ((v3 || v4) && !state_text::parseD(h[7], frac))
            return false;
        if (v4 && !parseStateI(h[8], pvmin))
            return false;
        // A parameter mismatch means the snapshotting producer ran a different
        // emitter config, and the stream state would be interpreted under the wrong
        // rules (jump threshold, clock channel, staleness horizon, optional
        // discontinuity channels, per-λ fractional-cycle threshold).  The restore
        // fails and the emitter starts cold.
        if (thr != disc_threshold_m_ || (clk != 0) != emit_clock_disc_
            || stale != staleness_horizon_s_
            || (cbj != 0) != code_bias_jump_test_
            || (cks != 0) != clock_disc_on_set_change_
            || frac != disc_threshold_frac_cycles_
            || pvmin != disc_pv_min_sats_)
            return false;
    }

    // Stage everything; commit only on a complete, well-formed section.
    std::map<std::string, int>    st_disc, st_clock_disc, st_code_disc;
    std::map<std::string, double> st_last_pb, st_last_cb;
    std::set<std::string>         st_seen_clock, st_forced_sats;
    std::map<std::string, unsigned> st_forced_chan;   // mark -> channel mask
    std::map<std::string, std::set<std::string>> st_satset;
    std::map<std::string, std::vector<char>>     st_band;
    std::map<char, std::set<std::string>>        st_clock_satset;
    std::map<std::string, double> st_seen_p, st_seen_c, st_seen_k;
    bool           st_force_all = false;
    std::set<char> st_forced_consts;
    std::map<std::string, PvBaseline> st_pv;   // phase-visible baselines (v4)
    bool   st_have_prev = false;
    double st_prev_epoch = 0.0;
    bool saw_end = false, saw_efa = false;

    while (std::getline(is, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "EEND") { saw_end = true; break; }
        const std::vector<std::string> f = state_text::splitCsv(line);
        if (f.empty()) return false;
        const std::string& tag = f[0];
        int    iv = 0;
        double dv = 0.0;
        if (tag == "ep" || tag == "ecc" || tag == "ecd") {
            if (f.size() != 3 || !parseStateI(f[2], iv)) return false;
            (tag == "ep" ? st_disc : tag == "ecc" ? st_clock_disc : st_code_disc)[f[1]] = iv;
        } else if (tag == "epb" || tag == "ecb") {
            if (f.size() != 3 || !state_text::parseD(f[2], dv)) return false;
            (tag == "epb" ? st_last_pb : st_last_cb)[f[1]] = dv;
        } else if (tag == "ecs") {
            if (f.size() != 2) return false;
            st_seen_clock.insert(f[1]);
        } else if (tag == "ess") {
            if (f.size() != 3) return false;
            std::set<std::string>& sats = st_satset[f[1]];
            std::size_t start = 0;
            const std::string& v = f[2];
            while (start <= v.size()) {
                const std::size_t pos = v.find(';', start);
                const std::string one =
                    v.substr(start, pos == std::string::npos ? std::string::npos : pos - start);
                if (!one.empty()) sats.insert(one);
                if (pos == std::string::npos) break;
                start = pos + 1;
            }
            if (sats.empty()) return false;   // an ess line always carries ≥1 sat
        } else if (tag == "ebt") {
            if (f.size() != 3 || f[2].empty()) return false;
            st_band[f[1]] = std::vector<char>(f[2].begin(), f[2].end());
        } else if (tag == "eks") {
            if (f.size() != 3 || f[1].size() != 1) return false;
            std::set<std::string>& sats = st_clock_satset[f[1][0]];
            std::size_t start = 0;
            const std::string& v = f[2];
            while (start <= v.size()) {
                const std::size_t pos = v.find(';', start);
                const std::string one =
                    v.substr(start, pos == std::string::npos ? std::string::npos : pos - start);
                if (!one.empty()) sats.insert(one);
                if (pos == std::string::npos) break;
                start = pos + 1;
            }
            if (sats.empty()) return false;   // an eks line always carries ≥1 sat
        } else if (tag == "elp" || tag == "elc" || tag == "elk") {
            if (f.size() != 3 || !state_text::parseD(f[2], dv)) return false;
            (tag == "elp" ? st_seen_p : tag == "elc" ? st_seen_c : st_seen_k)[f[1]] = dv;
        } else if (tag == "efa") {
            if (f.size() != 2 || !parseStateI(f[1], iv) || (iv != 0 && iv != 1)) return false;
            st_force_all = (iv == 1);
            saw_efa = true;
        } else if (tag == "efc") {
            if (f.size() != 2 || f[1].empty()) return false;
            for (char c : f[1]) st_forced_consts.insert(c);
        } else if (tag == "efs") {
            // 2 fields = a legacy (satellite-scope) mark; 3 = the mark plus its
            // channel mask.  Both are accepted, so a snapshot restores
            // under either knob setting.
            if ((f.size() != 2 && f.size() != 3) || f[1].empty()) return false;
            st_forced_sats.insert(f[1]);
            if (f.size() == 3) {
                if (!parseStateI(f[2], iv) || iv <= 0
                    || iv > static_cast<int>(kDiscChanAll))
                    return false;
                st_forced_chan[f[1]] = static_cast<unsigned>(iv);
            }
        } else if (tag == "epv") {
            double ep = 0.0;
            if (f.size() != 4 || !state_text::parseD(f[2], dv) || !state_text::parseD(f[3], ep)) return false;
            st_pv[f[1]] = PvBaseline{ dv, ep };
        } else if (tag == "epe") {
            if (f.size() != 3 || !parseStateI(f[1], iv) || (iv != 0 && iv != 1)
                || !state_text::parseD(f[2], dv))
                return false;
            st_have_prev  = (iv == 1);
            st_prev_epoch = dv;
        } else {
            return false;   // unknown tag: fail loudly, never guess
        }
    }
    if (!saw_end || !saw_efa) return false;   // truncated / incomplete section

    disc_counter_       = std::move(st_disc);
    last_phase_bias_    = std::move(st_last_pb);
    clock_disc_counter_ = std::move(st_clock_disc);
    seen_clock_sats_    = std::move(st_seen_clock);
    code_disc_counter_  = std::move(st_code_disc);
    last_code_bias_     = std::move(st_last_cb);
    prev_code_satset_   = std::move(st_satset);
    prev_band_tuple_    = std::move(st_band);
    prev_clock_satset_  = std::move(st_clock_satset);
    phase_last_seen_s_  = std::move(st_seen_p);
    code_last_seen_s_   = std::move(st_seen_c);
    clock_last_seen_s_  = std::move(st_seen_k);
    force_all_bump_     = st_force_all;
    forced_bump_consts_ = std::move(st_forced_consts);
    forced_bump_sats_   = std::move(st_forced_sats);
    forced_bump_chan_   = std::move(st_forced_chan);   // empty on a legacy snapshot
    last_pv_            = std::move(st_pv);            // empty unless the test is armed (v4)
    have_prev_emit_     = st_have_prev;
    prev_emit_epoch_s_  = st_prev_epoch;
    pv_prev_voters_.clear();
    pv_prev_below_min_.clear();
    return true;
}

void NetworkProductEmitter::writeHeldValueState(std::ostream& os) const {
    os << fmt::format("ESP,{},{}\n", sc_have_prev_ ? 1 : 0, sc_prev_epoch_s_);
    for (const auto& [key, b] : last_sc_) os << fmt::format("ESC,{},{},{},{}\n", key, b.e1, b.e2, b.epoch_s);
    for (const std::string& key : sc_release_pending_) os << fmt::format("ESR,{}\n", key);
    for (const auto& [key, both] : us_prev_both_) os << fmt::format("EUB,{},{}\n", key, both ? 1 : 0);
    for (const auto& [key, e] : cg_prev_e_) os << fmt::format("ECE,{},{},{}\n", key, e.first, e.second);
    for (const auto& [fam, d] : cg_datum_) os << fmt::format("ECD,{},{},{}\n", fam, d.first, d.second);
    for (const auto& [key, r] : cg_run_) os << fmt::format("ECR,{},{},{}\n", key, r.ref, r.n);
    for (const auto& [key, left] : cg_hold_left_) os << fmt::format("ECH,{},{}\n", key, left);
    if (datum_mark_clock_scope_)
        for (const auto& [sat, h] : dms_clock_hist_)
            os << fmt::format("EDH,{},{},{},{},{},{}\n", sat, dms_clock_hist_n_.at(sat), h[0].first, h[0].second, h[1].first, h[1].second);
}

bool NetworkProductEmitter::readHeldValueStateLine(const std::vector<std::string>& f) {
    if (f.empty()) return false;
    const std::string& tag = f[0];
    try {
        if (tag == "ESP" && f.size() == 3) {
            sc_have_prev_ = f[1] == "1";
            sc_prev_epoch_s_ = std::stod(f[2]);
            return true;
        }
        if (tag == "ESC" && f.size() == 5) {
            last_sc_[f[1]] = StepClassBaseline{std::stod(f[2]), std::stod(f[3]), std::stod(f[4])};
            return true;
        }
        if (tag == "ESR" && f.size() == 2) { sc_release_pending_.insert(f[1]); return true; }
        if (tag == "EUB" && f.size() == 3) { us_prev_both_[f[1]] = f[2] == "1"; return true; }
        if (tag == "ECE" && f.size() == 4) { cg_prev_e_[f[1]] = {std::stod(f[2]), std::stod(f[3])}; return true; }
        if (tag == "ECD" && f.size() == 4) { cg_datum_[f[1]] = {std::stod(f[2]), std::stod(f[3])}; return true; }
        if (tag == "ECR" && f.size() == 4) { cg_run_[f[1]] = GuardRun{std::stod(f[2]), std::stoi(f[3])}; return true; }
        if (tag == "ECH" && f.size() == 3) { cg_hold_left_[f[1]] = std::stoi(f[2]); return true; }
        if (tag == "EDH" && f.size() == 7) {
            const int n = std::stoi(f[2]);
            const std::array<std::pair<double, double>, 2> h{ { { std::stod(f[3]), std::stod(f[4]) }, { std::stod(f[5]), std::stod(f[6]) } } };
            dms_clock_hist_[f[1]]   = h;
            dms_clock_hist_n_[f[1]] = n;
            return true;
        }
    } catch (const std::exception&) {
        return false;
    }
    return false;
}

} // namespace GnssProcessor
