/**
 * @file test_saved_state_verdicts.cpp
 * @brief Every declared field of the network that lives across epochs and that no snapshot record holds has a verdict about the saved state.
 *
 * A network that is stopped, saved and started again must give what the network that never stopped gives.  A new field that begins anew at a
 * start breaks that without a sign: a pair of quiet runs is blind to what only an event fills.  So each declared field of the classes ColdStart,
 * Pending and Latch has a line in docs/status/saved_state_verdicts.tsv that says whether the state holds it, and if not, why that is right or what
 * it costs.  A failure here asks for that line, not for a change of this test.
 *
 * What the suite cannot see: a value that no table declares (a service counter that decides something, a member of the emitter), and a new member
 * of a record whose field has its line.  The known ones have lines too, under the owner "not declared".
 */

#include "network/state/Entities.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

using Key = std::pair<std::string, std::string>;   // owner, field

struct Verdict {
    std::string persist, verdict, acts_on, reason;
};

std::map<Key, Verdict> readTable() {
    std::map<Key, Verdict> out;
    std::ifstream in(std::filesystem::path(GNSS_PROJECT_ROOT) / "docs" / "status" / "saved_state_verdicts.tsv");
    std::string line;
    std::getline(in, line);   // the columns' names
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> f;
        std::istringstream       is(line);
        for (std::string x; std::getline(is, x, '\t');) f.push_back(x);
        f.resize(6);
        out[{f[0], f[1]}] = {f[2], f[3], f[4], f[5]};
    }
    return out;
}

/// The declared fields whose class alone does not say what a start does with them.  Counters too: one of them sets the epochs of the census.
std::map<Key, std::string> declared() {
    std::map<Key, std::string> out;
    const std::pair<const char*, const std::vector<net::FieldDecl>*> tables[] = {
        {"constellation", &net::kConstellationFields}, {"satellite", &net::kSatelliteFields}, {"satellite signal", &net::kSatSignalFields},
        {"station", &net::kStationFields}, {"line of sight", &net::kLosFields}, {"arc", &net::kArcFields}, {"run", &net::kRunFields}};
    for (const auto& [owner, fields] : tables)
        for (const net::FieldDecl& f : *fields) {
            const bool asks = f.persist == net::Persist::ColdStart || f.persist == net::Persist::Pending || f.persist == net::Persist::Latch;
            if (asks) out[{owner, f.name}] = net::persistName(f.persist);
        }
    return out;
}

}  // namespace

TEST(SavedStateVerdicts, EveryFieldThatLivesAcrossEpochsHasOne) {
    const std::map<Key, Verdict> table = readTable();
    ASSERT_FALSE(table.empty()) << "docs/status/saved_state_verdicts.tsv is not there";
    const std::set<std::string> known = {"held", "part", "anew", "report", "named", "HOLE", "off"};
    for (const auto& [key, persist] : declared()) {
        const auto it = table.find(key);
        if (it == table.end()) {
            ADD_FAILURE() << "the " << key.first << "'s field '" << key.second << "' (" << persist << ") has no line in docs/status/saved_state_verdicts.tsv.  Does a "
                          << "start from a saved state put it back?  If not, what does the run that did not stop do otherwise, in the case that fills it?";
            continue;
        }
        EXPECT_TRUE(known.count(it->second.verdict)) << key.first << " " << key.second << ": the verdict '" << it->second.verdict << "' is none of the seven";
        // What is not simply written anew, off or for a report says where it stands or what it costs.
        if (it->second.verdict != "anew" && it->second.verdict != "report")
            EXPECT_FALSE(it->second.reason.empty()) << key.first << " " << key.second << " (" << it->second.verdict << "): no reason";
    }
}

TEST(SavedStateVerdicts, NoLineOutlivesItsField) {
    const std::map<Key, std::string> fields = declared();
    for (const auto& [key, v] : readTable()) {
        if (key.first == "not declared") continue;
        EXPECT_TRUE(fields.count(key)) << "docs/status/saved_state_verdicts.tsv names the " << key.first << "'s field '" << key.second
                                       << "', which is not declared, is held by a record now, or lives for one epoch only";
    }
}
