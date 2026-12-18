#include "rinex/RinexParser.hpp"
#include "config/BandIdentityConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "products/ProductParser.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <set>
#include <string_view>
#include "logging/SafeLogger.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"   // rinexLetter (the system in the intake's log line)
#include "common/PppTypes.hpp"

namespace GnssProcessor {

    namespace {
        /**
         * @brief Translate a RINEX 2.x 2-character observation code to RINEX 3.x 3-character form.
         *
         * RINEX 2.x uses two-character observation codes (e.g., "C1", "L1", "P2"), where the
         * tracking attribute (C/A vs P(Y) vs L2C, etc.) is implicit and depends on the
         * receiver and constellation. RINEX 3.x makes the attribute explicit as the third
         * character (e.g., "C1C", "C1W", "C2L"). This function applies the most common
         * mapping for each (system, frequency-band) pair, matching what mainstream
         * geodetic receivers (e.g., Trimble NETR9, Septentrio PolaRx) emit. Pseudoranges
         * recorded as P-codes ("P1", "P2") map to the encrypted/precise attributes
         * ("C1W"/"C2W" for GPS, "C1P"/"C2P" for GLONASS).
         *
         * Where the v2 code is already 3 characters (i.e., already v3), it is returned
         * unchanged. Where the v2 code length is not 2, it is also returned unchanged.
         *
         * @param v2_code Two-character RINEX 2.x observation code (e.g., "C1", "L2", "P1").
         * @param system  GNSS system the observation belongs to.
         * @return Three-character RINEX 3.x observation code, or the input if it could not be translated.
         */
        std::string translateV2ObsCodeToV3(const std::string& v2_code, System system) {
            if (v2_code.size() != 2) return v2_code;
            const char obs_type = v2_code[0];
            const char freq     = v2_code[1];

            // Validate first char is one of the legal RINEX measurement types.
            if (obs_type != 'C' && obs_type != 'L' && obs_type != 'D' &&
                obs_type != 'S' && obs_type != 'P') {
                return v2_code;
            }

            // RINEX 2.x P-code: encrypted P(Y) on GPS, P-code on GLONASS.
            if (obs_type == 'P') {
                char buf[4] = { 'C', freq, '\0', '\0' };
                if (system == System::GLONASS) buf[2] = 'P';
                else                            buf[2] = 'W'; // GPS or unknown -> Z-tracking
                return std::string(buf);
            }

            // Determine the attribute character per (system, obs-type, frequency band).
            //
            // Note on the GPS L2 disambiguation: a RINEX 2.x mixed file can list both "C2"
            // (L2 civilian, typically L2C-L on modern survey receivers) and "P2" (L2 P(Y)
            // tracked via Z-tracking) in the same epoch. Both are L2 codes but on
            // different signals, so they map to different v3 codes:
            // P2 -> C2W (canonical Z-tracking attribute) and C2 -> C2L (L2C-L attribute);
            // the carrier phase / Doppler / SNR observables on L2 stay paired with the
            // P-code track (L2W/D2W/S2W), which matches what NETR9-class receivers report.
            char attr = 'C';
            switch (system) {
            case System::GPS:
                if (obs_type == 'C') {
                    // L2 C-code is the L2C-L civilian channel; everything else is C/A or L5-Q.
                    if      (freq == '1') attr = 'C';
                    else if (freq == '2') attr = 'L';
                    else if (freq == '5') attr = 'Q';
                    else                  attr = 'C';
                } else {
                    // L/D/S codes track the carrier paired with the (Z-tracked) P-code on L2.
                    if      (freq == '1') attr = 'C';
                    else if (freq == '2') attr = 'W';
                    else if (freq == '5') attr = 'Q';
                    else                  attr = 'C';
                }
                break;
            case System::GLONASS:
                // G1/G2 C/A -> C, G3 (CDMA L3OC) -> I.
                if (freq == '3') attr = 'I';
                else             attr = 'C';
                break;
            case System::Galileo:
                // E1/E5a/E5b/E6/E5(a+b) all default to combined I+Q (X) tracking.
                attr = 'X';
                break;
            case System::BeiDou:
                // B1I (RINEX2 freq 2), B2I (freq 7), B3I (freq 6) all use I attribute.
                attr = 'I';
                break;
            case System::QZSS:
                // L1 C/A -> C, L2C/L5/L6 -> X (combined).
                attr = (freq == '1') ? 'C' : 'X';
                break;
            case System::SBAS:
                // L1 C/A -> C, L5 I-channel -> I.
                attr = (freq == '5') ? 'I' : 'C';
                break;
            default:
                attr = 'C';
                break;
            }

            char buf[4] = { obs_type, freq, attr, '\0' };
            return std::string(buf);
        }

        /**
         * @brief Strip leading and trailing ASCII whitespace (incl. CR) in place.
         */
        void trimInPlace(std::string& s) {
            const auto first = s.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) { s.clear(); return; }
            const auto last = s.find_last_not_of(" \t\r\n");
            s = s.substr(first, last - first + 1);
        }

        /**
         * @brief Convert an observation field (already trimmed) to a double: the value std::stod gives.
         *
         * The fields of an observation record are F14.3: a sign only when negative (Doppler, some phases), digits
         * and one decimal point, blank when the observation is missing (the callers skip blanks before this). No
         * exponent is written in an observation record (the D exponent of the navigation records is parsed by
         * ProductParser, not here). A field made only of the characters "-0123456789." that std::from_chars reads
         * to its end is converted by std::from_chars: both it and std::stod (strtod) round a decimal string
         * correctly, so the double is the same. Anything else (a '+', an exponent, inner blanks, "nan", a hex
         * form, trailing characters, an out-of-range value) goes through std::stod exactly as before, with its
         * exceptions.
         * @param s The trimmed field.
         * @return The value.
         * @throws std::invalid_argument, std::out_of_range As std::stod.
         */
        double obsFieldToDouble(std::string_view s) {
            const bool plain = !s.empty() && s.find_first_not_of("-0123456789.") == std::string_view::npos;
            if (plain) {
                double v = 0.0;
                const char* const end = s.data() + s.size();
                const auto r = std::from_chars(s.data(), end, v);
                if (r.ec == std::errc() && r.ptr == end) return v;
            }
            return std::stod(std::string(s));
        }

        /**
         * @brief The field with leading and trailing characters of @p ws removed (empty when the field is all
         *        @p ws): the same characters trimInPlace and the v3 erase pair removed.
         */
        std::string_view trimmedView(std::string_view s, const char* ws) {
            const auto first = s.find_first_not_of(ws);
            if (first == std::string_view::npos) return {};
            const auto last = s.find_last_not_of(ws);
            return s.substr(first, last - first + 1);
        }

        /**
         * @brief Parse an integer from a fixed-width substring; returns false on blank/invalid.
         */
        bool parseFixedInt(const std::string& line, size_t off, size_t len, int& out) {
            if (off >= line.size()) return false;
            std::string s = line.substr(off, std::min(len, line.size() - off));
            trimInPlace(s);
            if (s.empty()) return false;
            try { out = std::stoi(s); return true; }
            catch (...) { return false; }
        }

        /**
         * @brief Parse a double from a fixed-width substring; returns false on blank/invalid.
         */
        bool parseFixedDouble(const std::string& line, size_t off, size_t len, double& out) {
            if (off >= line.size()) return false;
            std::string s = line.substr(off, std::min(len, line.size() - off));
            trimInPlace(s);
            if (s.empty()) return false;
            try { out = std::stod(s); return true; }
            catch (...) { return false; }
        }

        /**
         * @brief Map first-character system identifier to System enum.
         */
        System systemFromSatPrefix(char c) {
            switch (c) {
            case 'G': return System::GPS;
            case 'R': return System::GLONASS;
            case 'E': return System::Galileo;
            case 'C': return System::BeiDou;
            case 'J': return System::QZSS;
            case 'S': return System::SBAS;
            default:  return System::Unknown;
            }
        }

        /**
         * @brief Whether a record holds Doppler alone.
         *
         * The band identity check has the parser keep the Doppler.  A satellite with no code and no phase was dropped
         * before, and is dropped still, so that the check changes nothing in the epoch's satellites.
         *
         * @param obs The record.
         * @return True when every observation of it is a Doppler.
         */
        bool dopplerOnly(const RinexObservation& obs) {
            for (const auto& kv : obs.measurements)
                if (kv.first.empty() || kv.first[0] != 'D') return false;
            return true;
        }
    } // anonymous namespace


    /**
     * @brief Construct a RinexParser.
     *
     *
     * @details
     * - Initializes the header and state members to defaults (version 0.0, time
     *   system "GPS", no interval, zero position and antenna offsets).
     * - Emits an initialization log entry including the selected processing mode.
     *
     * The constructor does not parse any file. Call `parse()` to read the
     * configured RINEX observation file.
     */
    RinexParser::RinexParser(const GnssConfig& config, LogManager& log_manager, ProductParser& product_parser)
        : config_(config), log_manager_(log_manager), product_parser_(product_parser),
        header_(), observations_(), receiver_serial_no_(), time_of_first_obs_(), glonass_freq_slots_() {
        header_.version = 0.0;
        header_.time_system = "GPS";
        header_.interval = std::nullopt;
        header_.approx_position = { 0.0, 0.0, 0.0 };
        header_.antenna_delta_hen = { 0.0, 0.0, 0.0 };
        header_.has_antenna_delta_hen = false;
        header_.antenna_azimuth_deg = 0.0;
        header_.antenna_elevation_deg = 0.0;
        log_manager_.getLogger("rinex_parser")->info("RinexParser initialized for mode: {}",
            config_.getProcessingMode() == ProcessingMode::PPP ? "PPP" : "PPP-RTK");
    }

    /**
     * @brief Parse the configured RINEX file (observation or navigation).
     *
     * This routine reads the file at `config_.getObservationPath()` and:
     * - Validates the file path; logs an error and returns false if it is empty or
     *   does not exist.
     * - Detects navigation RINEX files (filename contains "BRDC" or "_MN.rnx")
     *   and delegates parsing to `product_parser_.parseKlobuchar(...)`. Returns
     *   true on successful delegation.
     * - Parses the RINEX header and observation epochs for both RINEX 3.x (">" epoch
     *   lines) and RINEX 2.x formats:
     *     - Populates `header_` fields (version, time system, obs types per system,
     *       approximate ECEF position, antenna offsets/azimuth/elevation, interval,
     *       marker/receiver/antenna metadata, SYS / PHASE SHIFT records).
     *     - Fills `glonass_freq_slots_` from "GLONASS SLOT / FRQ #" header lines.
     *     - Builds the `observations_` vector of `RinexObservation` and sets
     *       `time_of_first_obs_`; stops early at the parse window set by
     *       `setMaxObservationSpanSeconds()`.
     *     - In RINEX 3 and 4, skips each event record (epoch flag 2 to 6) by its own
     *       count of lines.  A record without a time (flag in column 32, count in
     *       columns 33 to 35) is recognized by its blank time and skipped by the
     *       count read from those columns.
     *     - Stores GLONASS measurements as recorded: the call to
     *       `rescaleGlonassMeasurement(...)` is commented out.
     *     - Assigns measurement variances from `config_.getDefaultMeasurementNoise()`
     *       (1.0 for signal strength) and stores LLI flags.
     * - Logs progress, warnings and errors via `log_manager_`.
     * - Catches and logs exceptions; closes the file and returns false on failure.
     *
     * @return true if parsing succeeded (observations were parsed or nav delegation succeeded),
     *         false on any error or when no observations were produced.
     */
    bool RinexParser::parse() {
        const bool drop_doppler_only = bandIdentityConfig(config_.getNetworkConfig().band_identity).readsDoppler();
        std::filesystem::path rinex_path = config_.getObservationPath();
        if (rinex_path.empty() || !std::filesystem::exists(rinex_path)) {
            log_manager_.getLogger("rinex_parser")->error("Observation RINEX file path invalid or does not exist: {}", rinex_path.string());
            return false;
        }

        // Check if the file is a navigation file (e.g., BRDC)
        std::string filename = rinex_path.filename().string();
        if (filename.find("BRDC") != std::string::npos || filename.find("_MN.rnx") != std::string::npos) {
            log_manager_.getLogger("rinex_parser")->debug("Detected navigation RINEX file: {}, delegating to ProductParser", rinex_path.string());
            std::vector<double> klobuchar_coeffs;
            bool success = product_parser_.parseKlobuchar(rinex_path, klobuchar_coeffs);
            if (!success) {
                log_manager_.getLogger("rinex_parser")->error("Failed to parse navigation RINEX file: {}", rinex_path.string());
                return false;
            }
            log_manager_.getLogger("rinex_parser")->info("Parsed navigation RINEX file: {}, Klobuchar coeffs: {}",
                rinex_path.string(), klobuchar_coeffs.size());
            return true;
        }

        std::ifstream file(rinex_path);
        if (!file.is_open()) {
            log_manager_.getLogger("rinex_parser")->error("Failed to open observation RINEX file: {}", rinex_path.string());
            return false;
        }

        try {
            observations_.clear();
            obs_layouts_.clear();   // rebuilt per-system from this file's header
            zero_sentinels_skipped_ = 0;
            header_ = RinexHeader(); // Reset header
            applied_obs_code_renames_.clear();
            v2_engine_codes_.clear();
            time_of_first_obs_ = GnssTime{ 0, 0.0 };
            glonass_freq_slots_.clear();
            bool is_rinex_3x = false;
            System current_system = System::Unknown;
            std::vector<std::string> current_obs_types;

            std::string line;
            std::string obs_buf;   // RINEX 2: one satellite's observation block (reused)
            std::string oline;     // RINEX 2: one line of that block (reused)
            bool in_header = true;
            bool first_epoch = true;

            while (std::getline(file, line)) {
                // Trim trailing whitespace
                line.erase(line.find_last_not_of(" \t") + 1);

                if (in_header) {
                    // Parse header
                    if (line.find("END OF HEADER") != std::string::npos) {
                        in_header = false;
                        is_rinex_3x = header_.version >= 3.0;
                        continue;
                    }

                    std::string label = line.size() >= 60 ? line.substr(60) : "";
                    if (label.find("RINEX VERSION / TYPE") != std::string::npos) {
                        header_.version = std::stod(line.substr(0, 9));
                    }
                    else if (label.find("MARKER NAME") != std::string::npos) {
                        header_.marker_name = line.substr(0, line.size() < 60 ? line.size() : 60);
                    }
                    else if (label.find("MARKER NUMBER") != std::string::npos) {
                        header_.marker_number = line.substr(0, 20);
                    }
                    else if (label.find("REC # / TYPE / VERS") != std::string::npos) {
                        header_.receiver_type = line.substr(20, 20);
                        header_.receiver_version = line.substr(40, 20);
                        receiver_serial_no_ = line.substr(0, 20);
                        header_.receiver_type.erase(header_.receiver_type.find_last_not_of(" \t") + 1);
                        header_.receiver_version.erase(header_.receiver_version.find_last_not_of(" \t") + 1);
                        receiver_serial_no_.erase(receiver_serial_no_.find_last_not_of(" \t") + 1);
                    }
                    else if (label.find("ANT # / TYPE") != std::string::npos) {
                        header_.antenna_type = line.substr(20, 20);
                        header_.antenna_type.erase(header_.antenna_type.find_last_not_of(" \t") + 1);
                        log_manager_.getLogger("rinex_parser")->info("Receiver antenna type: {}", header_.antenna_type);
                    }
                    else if (label.find("APPROX POSITION XYZ") != std::string::npos) {
                        double x = std::stod(line.substr(0, 14));
                        double y = std::stod(line.substr(14, 14));
                        double z = std::stod(line.substr(28, 14));
                        header_.approx_position = { x, y, z };
                    }
                    else if (label.find("ANTENNA: DELTA H/E/N") != std::string::npos) {
                        double h = std::stod(line.substr(0, 14));
                        double e = std::stod(line.substr(14, 14));
                        double n = std::stod(line.substr(28, 14));
                        header_.antenna_delta_hen = { h, e, n };
                        header_.has_antenna_delta_hen = true;
                    }
                    else if (label.find("ANTENNA: AZIMUTH") != std::string::npos) {
                        header_.antenna_azimuth_deg = std::stod(line.substr(0, 14));
                    }
                    else if (label.find("ANTENNA: ELEVATION") != std::string::npos) {
                        header_.antenna_elevation_deg = std::stod(line.substr(0, 14));
                    }
                    else if (label.find("SYS / # / OBS TYPES") != std::string::npos) {
                        std::string sys = line.substr(0, 1);
                        current_system = sys == "G" ? System::GPS :
                            sys == "E" ? System::Galileo :
                            sys == "R" ? System::GLONASS :
                            sys == "C" ? System::BeiDou :
                            sys == "J" ? System::QZSS :
                            sys == "S" ? System::SBAS : System::Unknown;
                        if (current_system == System::Unknown) {
                            log_manager_.getLogger("rinex_parser")->warn("Unknown system identifier '{}'", sys);
                            continue;
                        }
                        int num_types = 0;
                        try {
                            num_types = std::stoi(line.substr(3, 3));
                        }
                        catch (const std::exception& e) {
                            log_manager_.getLogger("rinex_parser")->warn("Invalid number of observation types: {}", e.what());
                            continue;
                        }
                        current_obs_types.clear();
                        std::istringstream iss(line.substr(6, 54)); // Read up to column 60
                        std::string type;
                        while (iss >> type) {
                            if (type.find_first_of(" \t\n") != std::string::npos) continue; // Skip whitespace
                            if (auto valid_type = validateObsCode(type, current_system)) {
                                current_obs_types.push_back(*valid_type);
                            }
                            else {
                                log_manager_.getLogger("rinex_parser")->warn("Including invalid observation code '{}' for system {}", type, sys);
                                current_obs_types.push_back(type);
                            }
                        }
                        // Handle multi-line observation types
                        while (current_obs_types.size() < static_cast<size_t>(num_types) && std::getline(file, line)) {
                            line.erase(line.find_last_not_of(" \t") + 1);
                            // Break if a new system is encountered (system identifier in first column)
                            if (!line.empty() && (line[0] == 'G' || line[0] == 'E' || line[0] == 'R' ||
                                line[0] == 'C' || line[0] == 'J' || line[0] == 'S')) {
                                file.seekg(-static_cast<std::streamoff>(line.length() + 1), std::ios::cur); // Rewind to process new system
                                break;
                            }
                            // Break if a non-continuation header line is encountered (e.g., GLONASS SLOT / FRQ #)
                            if (line.size() >= 60 && line.substr(60).find_first_not_of(" \t") != std::string::npos &&
                                line.substr(60).find("SYS / # / OBS TYPES") == std::string::npos) {
                                file.seekg(-static_cast<std::streamoff>(line.length() + 1), std::ios::cur); // Rewind for next header line
                                break;
                            }
                            // Process continuation line
                            iss.clear();
                            iss.str(line.substr(0, line.size() < 60 ? line.size() : 60));
                            while (iss >> type) {
                                if (type.find_first_of(" \t\n") != std::string::npos) continue; // Skip whitespace
                                if (auto valid_type = validateObsCode(type, current_system)) {
                                    current_obs_types.push_back(*valid_type);
                                }
                                else {
                                    log_manager_.getLogger("rinex_parser")->warn("Including invalid observation code '{}' for system {}", type, sys);
                                    current_obs_types.push_back(type);
                                }
                            }
                        }
                        if (current_obs_types.size() != static_cast<size_t>(num_types)) {
                            log_manager_.getLogger("rinex_parser")->warn("Expected {} observation types for system {}, got {}", num_types, sys, current_obs_types.size());
                        }
                        // The network's phase-family intake (setObsCodeRenames): declared codes read under their
                        // family's name, unless the file declares that name too.
                        applyObsCodeRenames_(current_system, sys, current_obs_types);
                        if (!current_obs_types.empty()) {
                            header_.obs_types[current_system] = current_obs_types;
                            std::string obs_types_str;
                            for (size_t i = 0; i < current_obs_types.size(); ++i) {
                                obs_types_str += current_obs_types[i];
                                if (i < current_obs_types.size() - 1) obs_types_str += ", ";
                            }
                            log_manager_.getLogger("rinex_parser")->info("Parsed {} observation types for system {}: {}", current_obs_types.size(), sys, obs_types_str);
                        }
                    }
                    else if (label.find("# / TYPES OF OBSERV") != std::string::npos) {
                        // RINEX 2.x observation type list (single, shared across all systems).
                        // Format: I6 num_types, then up to 9 codes per line in 6-char fields
                        // (4 leading spaces + A2 code) starting at column 6 and ending at
                        // column 60. Continuation lines repeat the format with cols 0-5 blank.
                        int num_types = 0;
                        if (!parseFixedInt(line, 0, 6, num_types) || num_types <= 0) {
                            log_manager_.getLogger("rinex_parser")->warn(
                                "Invalid # / TYPES OF OBSERV count in line: {}", line);
                            continue;
                        }

                        std::vector<std::string> v2_obs_types;
                        v2_obs_types.reserve(static_cast<size_t>(num_types));

                        auto extractCodesFromLine = [&](const std::string& src) {
                            // Codes occupy 6-char fields starting at column 6, up to 9 per line.
                            for (size_t off = 6; off + 6 <= 60 &&
                                 v2_obs_types.size() < static_cast<size_t>(num_types); off += 6) {
                                if (off + 6 > src.size()) break;
                                std::string code = src.substr(off + 4, 2);
                                trimInPlace(code);
                                if (code.size() == 2) {
                                    v2_obs_types.push_back(code);
                                }
                            }
                        };

                        extractCodesFromLine(line);

                        // Read continuation lines until all declared types are read or
                        // a non-continuation line is reached.
                        while (v2_obs_types.size() < static_cast<size_t>(num_types)) {
                            std::string cont;
                            if (!std::getline(file, cont)) break;
                            // Strip trailing CR so column positions are reliable.
                            if (!cont.empty() && cont.back() == '\r') cont.pop_back();

                            // Sanity check: continuation lines should also carry the same label.
                            const std::string clabel = cont.size() >= 60 ? cont.substr(60) : "";
                            if (clabel.find("# / TYPES OF OBSERV") == std::string::npos) {
                                log_manager_.getLogger("rinex_parser")->warn(
                                    "Expected # / TYPES OF OBSERV continuation; got '{}'.  "
                                    "Header parsing may be incomplete.", cont);
                                break;
                            }
                            extractCodesFromLine(cont);
                        }

                        if (v2_obs_types.size() != static_cast<size_t>(num_types)) {
                            log_manager_.getLogger("rinex_parser")->warn(
                                "Expected {} v2 observation types, parsed {}",
                                num_types, v2_obs_types.size());
                        }

                        // RINEX 2.x is observation-type-shared: assign the same list to every
                        // system the file may contain. Mixed (M) files use these for all
                        // constellations; pure (G/R/E/C/J/S) files only ever exercise one.
                        static const System kAllSystems[] = {
                            System::GPS, System::GLONASS, System::Galileo,
                            System::BeiDou, System::QZSS, System::SBAS,
                        };
                        for (System sys : kAllSystems) {
                            header_.obs_types[sys] = v2_obs_types;
                        }

                        std::string types_str;
                        for (size_t i = 0; i < v2_obs_types.size(); ++i) {
                            types_str += v2_obs_types[i];
                            if (i + 1 < v2_obs_types.size()) types_str += ", ";
                        }
                        log_manager_.getLogger("rinex_parser")->info(
                            "Parsed {} RINEX 2.x observation types (shared across systems): {}",
                            v2_obs_types.size(), types_str);
                    }
                    else if (label.find("INTERVAL") != std::string::npos) {
                        header_.interval = std::stod(line.substr(0, 10));
                    }
                    else if (label.find("TIME OF FIRST OBS") != std::string::npos) {
                        // RINEX 3: time system is at columns 49-51 of this record
                        if (line.size() >= 51) {
                            std::string ts = line.substr(48, 3);
                            ts.erase(ts.find_last_not_of(" \t") + 1);
                            ts.erase(0, ts.find_first_not_of(" \t"));
                            if (!ts.empty()) {
                                header_.time_system = ts;
                            }
                        }
                        int year = std::stoi(line.substr(0, 6));
                        int month = std::stoi(line.substr(6, 6));
                        int day = std::stoi(line.substr(12, 6));
                        int hour = std::stoi(line.substr(18, 6));
                        int minute = std::stoi(line.substr(24, 6));
                        double second = std::stod(line.substr(30, 13));
                        time_of_first_obs_ = TimeUtils::GnssTimeFromDate(year, month, day, hour, minute, second, header_.time_system);
                    }
                    else if (label.find("SYS / PHASE SHIFT") != std::string::npos) {
                        // RINEX 3.x record (cols, 1-based):
                        //   1     : system letter (G, E, R, C, J, S)
                        //   2     : blank
                        //   3-5   : observation code (e.g., "L2W", "L8X")
                        //   6     : blank
                        //   7-14  : phase shift in cycles, F8.5 (may be blank → 0)
                        //   15-16 : blank
                        //   17-18 : number of satellites listed (I2.2; 0 or blank = all)
                        //   19-58 : satellite list (10 × (1X,A3), may continue on next line)
                        //   61-80 : "SYS / PHASE SHIFT"
                        //
                        // A record with a zero or blank count applies to every
                        // satellite of the system and is stored in phase_shifts.  A
                        // record with a satellite list applies to the listed
                        // satellites only and is stored per satellite in
                        // phase_shifts_by_sat; at application a per-satellite entry
                        // takes precedence over a system-wide one.  Each continuation
                        // record (columns 1-18 blank, same label) carries up to 10
                        // further satellites in the same columns.  A count that the
                        // listed satellites do not match is warned about, and a
                        // per-satellite record is never widened to the whole system.
                        // A blank shift field means the receiver recorded no shift for
                        // that observation code, so it is treated as zero.
                        if (line.size() >= 5) {
                            const std::string sys = line.substr(0, 1);
                            const System sys_enum =
                                sys == "G" ? System::GPS :
                                sys == "E" ? System::Galileo :
                                sys == "R" ? System::GLONASS :
                                sys == "C" ? System::BeiDou :
                                sys == "J" ? System::QZSS :
                                sys == "S" ? System::SBAS : System::Unknown;
                            std::string obs_code = line.substr(2, 3);
                            obs_code.erase(obs_code.find_last_not_of(" \t") + 1);
                            obs_code.erase(0, obs_code.find_first_not_of(" \t"));

                            double shift_cyc = 0.0;
                            if (line.size() >= 14) {
                                std::string shift_str = line.substr(6, 8);
                                shift_str.erase(0, shift_str.find_first_not_of(" \t"));
                                shift_str.erase(shift_str.find_last_not_of(" \t") + 1);
                                if (!shift_str.empty()) {
                                    try {
                                        shift_cyc = std::stod(shift_str);
                                    } catch (const std::exception&) {
                                        log_manager_.getLogger("rinex_parser")->warn(
                                            "Invalid SYS / PHASE SHIFT value '{}' for {} {}; skipping",
                                            shift_str, sys, obs_code);
                                        continue;
                                    }
                                }
                            }

                            int n_sats = 0;
                            if (line.size() >= 18) {
                                std::string nsats_str = line.substr(16, 2);
                                nsats_str.erase(0, nsats_str.find_first_not_of(" \t"));
                                nsats_str.erase(nsats_str.find_last_not_of(" \t") + 1);
                                if (!nsats_str.empty()) {
                                    try {
                                        n_sats = std::stoi(nsats_str);
                                    } catch (const std::exception&) {
                                        n_sats = 0;
                                    }
                                }
                            }

                            // Satellite list, 10 x (1X,A3) per record: the A3 of
                            // entry k starts at 0-based column 19 + 4k.  A blank
                            // PRN digit ("G 7") is zero-filled as on the
                            // observation records.
                            std::vector<std::string> listed_sats;
                            auto collectSats = [&listed_sats](const std::string& rec, int n_on_rec) {
                                for (int k = 0; k < n_on_rec; ++k) {
                                    const size_t pos = 19 + 4 * static_cast<size_t>(k);
                                    if (pos + 3 > rec.size()) break;
                                    std::string id = rec.substr(pos, 3);
                                    if (id.find_first_not_of(' ') == std::string::npos) continue;
                                    if (id[1] == ' ') id[1] = '0';
                                    listed_sats.push_back(id);
                                }
                            };
                            collectSats(line, std::min(n_sats, 10));

                            // Continuation records carry the rest of the list,
                            // 10 per record, with columns 1-18 blank.  A record
                            // that is not a continuation is left for the header
                            // loop (the stream is rewound to it).
                            int remaining_sats = n_sats - 10;
                            while (remaining_sats > 0) {
                                const std::streampos cont_pos = file.tellg();
                                std::string cont;
                                if (!std::getline(file, cont)) break;
                                cont.erase(cont.find_last_not_of(" \t") + 1);
                                const bool is_cont = cont.size() >= 60
                                    && cont.substr(60).find("SYS / PHASE SHIFT") != std::string::npos
                                    && cont.find_first_not_of(' ') >= 18;
                                if (!is_cont) {
                                    file.clear();
                                    file.seekg(cont_pos);
                                    break;
                                }
                                collectSats(cont, std::min(remaining_sats, 10));
                                remaining_sats -= 10;
                            }

                            if (sys_enum == System::Unknown || obs_code.empty()) {
                                log_manager_.getLogger("rinex_parser")->debug(
                                    "Skipping malformed SYS / PHASE SHIFT record: '{}'", line);
                            } else if (n_sats > 0) {
                                if (static_cast<int>(listed_sats.size()) != n_sats) {
                                    log_manager_.getLogger("rinex_parser")->warn(
                                        "SYS / PHASE SHIFT for {} {} declares {} satellites but lists {}; "
                                        "the shift is stored for the listed satellites only",
                                        sys, obs_code, n_sats, listed_sats.size());
                                }
                                size_t n_stored = 0;
                                for (const auto& id : listed_sats) {
                                    if (id[0] != sys[0]) {
                                        log_manager_.getLogger("rinex_parser")->warn(
                                            "SYS / PHASE SHIFT for {} {} lists satellite '{}' of another system; ignored",
                                            sys, obs_code, id);
                                        continue;
                                    }
                                    header_.phase_shifts_by_sat[id][obs_code] = shift_cyc;
                                    ++n_stored;
                                }
                                if (shift_cyc != 0.0) {
                                    log_manager_.getLogger("rinex_parser")->info(
                                        "SYS / PHASE SHIFT: {} {} = {:+.5f} cyc for {} listed satellites "
                                        "(will be subtracted from raw phase)",
                                        sys, obs_code, shift_cyc, n_stored);
                                }
                            } else if (shift_cyc != 0.0) {
                                header_.phase_shifts[sys_enum][obs_code] = shift_cyc;
                                log_manager_.getLogger("rinex_parser")->info(
                                    "SYS / PHASE SHIFT: {} {} = {:+.5f} cyc (will be subtracted from raw phase)",
                                    sys, obs_code, shift_cyc);
                            }
                        }
                    }
                    else if (label.find("GLONASS SLOT / FRQ #") != std::string::npos) {
                        // Header carries up to 8 (sat, freq) pairs per record; for >8 slots,
                        // continuation records have a blank count column.  Extract from iss
                        // first and refill it from the next line on failure, so the first
                        // sat of each continuation is not lost to a stale (non-eof)
                        // trailing-whitespace state.
                        std::istringstream iss(line.substr(0, 60));
                        int num_slots;
                        iss >> num_slots;
                        for (int i = 0; i < num_slots; ++i) {
                            std::string sat;
                            int freq;
                            if (!(iss >> sat >> freq)) {
                                iss.clear();
                                if (!std::getline(file, line)) break;
                                iss.str(line.substr(0, std::min<size_t>(60, line.length())));
                                if (!(iss >> sat >> freq)) break;
                            }
                            if (sat.size() >= 3 && sat[0] == 'R') {
                                glonass_freq_slots_[sat] = freq;
                            }
                        }
                    }
                }
                else {
                    // Parse observation data
                    if (is_rinex_3x) {
                        if (line.length() < 26 || line[0] != '>') continue;
                        // An event record (flag 2 to 5) may leave the time blank, as the header-information
                        // record that closes some daily files does (">", blanks, "4210": flag 4, 210 lines).
                        // Read word by word, its flag and count would be taken for the year and the rest left
                        // unread, so it is skipped here by the count in its fixed columns (flag in column 32,
                        // count in 33 to 35; RINEX 3 and 4), and the records after it are read.
                        if (line.find_first_not_of(' ', 1) >= 31) {
                            int event_flag = 0;
                            int event_lines = 0;
                            parseFixedInt(line, 31, 1, event_flag);
                            parseFixedInt(line, 32, 3, event_lines);
                            log_manager_.getLogger("rinex_parser")->debug(
                                "Skipping event record without a time (flag {}, {} lines): {}",
                                event_flag, event_lines, line);
                            for (int i = 0; i < event_lines && std::getline(file, line); ++i) {}
                            continue;
                        }
                        std::istringstream iss(line);
                        char marker = '\0';
                        int year = 0, month = 0, day = 0, hour = 0, min = 0, flag = 0;
                        double sec = 0.0;
                        int num_sats = 0;   // stays 0 when the line ends before the count
                        iss >> marker >> year >> month >> day >> hour >> min >> sec >> flag >> num_sats;
                        if (!iss || marker != '>' || flag > 1) {
                            log_manager_.getLogger("rinex_parser")->debug("Skipping invalid epoch line: {}", line);
                            for (int i = 0; i < num_sats && std::getline(file, line); ++i) {}
                            continue;
                        }
                        GnssTime epoch_time = TimeUtils::GnssTimeFromDate(year, month, day, hour, min, sec, header_.time_system);
                        if (first_epoch) {
                            time_of_first_obs_ = epoch_time;
                            first_epoch = false;
                        }

                        // Parse-window clip: RINEX epochs are time-ordered, so once an
                        // epoch is more than the requested span past the first epoch,
                        // the rest of the file is not needed; stop reading instead of
                        // materializing it.
                        if (max_obs_span_s_ > 0.0 &&
                            TimeUtils::continuousGpsSeconds(epoch_time) -
                                TimeUtils::continuousGpsSeconds(time_of_first_obs_) > max_obs_span_s_) {
                            break;
                        }

                        for (int i = 0; i < num_sats && std::getline(file, line); ++i) {
                            if (line.length() < 3) {
                                log_manager_.getLogger("rinex_parser")->warn("Invalid satellite line: {}", line);
                                continue;
                            }
                            // A writer may emit a blank in the PRN field ("G 7" for
                            // "G07"); it is zero-filled here.  Unnormalized, the id
                            // matches no orbit, no product record and no other
                            // station's id, so every satellite numbered below 10
                            // would be dropped from that station without a message.
                            // The RINEX 2 path applies the same rule
                            // (extractSatsFromLine below).  There is no knob: dropping
                            // a valid satellite is never the wanted behavior
                            //.
                            std::string sat_id = line.substr(0, 3);
                            if (sat_id[1] == ' ') sat_id[1] = '0';
                            System system = sat_id[0] == 'G' ? System::GPS :
                                sat_id[0] == 'E' ? System::Galileo :
                                sat_id[0] == 'R' ? System::GLONASS :
                                sat_id[0] == 'C' ? System::BeiDou :
                                sat_id[0] == 'J' ? System::QZSS :
                                sat_id[0] == 'S' ? System::SBAS : System::Unknown;
                            if (system == System::Unknown) {
                                log_manager_.getLogger("rinex_parser")->warn("Unknown system for satellite: {}", sat_id);
                                continue;
                            }

                            RinexObservation obs;
                            obs.satellite = sat_id;
                            obs.system = system;
                            obs.time = epoch_time;
                            obs.receiver_id = header_.marker_name;

                            const auto& obs_types = header_.obs_types[system];
                            // Share one obs-code layout across every observation of this
                            // system (codes stored once); pre-size the flat value stores so
                            // the operator[] writes below hit existing indices.
                            obs.attachLayout(getObsLayout(system, obs_types));
                            for (size_t j = 0; j < obs_types.size(); ++j) {
                                // Apply the processing.rinex_types filter: skip any
                                // observation whose RINEX-3 type letter (C/L/D/S)
                                // is not enabled.  Done before field extraction so
                                // filtered types cost no per-obs decoding.
                                if (obs_types[j].empty() ||
                                    !config_.isRinexTypeEnabled(obs_types[j][0])) {
                                    continue;
                                }
                                // Each observation field is 16 characters (14 for value, 1 for LLI, 1 for SNR)
                                size_t start_pos = 3 + j * 16;
                                if (start_pos + 16 > line.length()) {
                                    continue; // Incomplete observation data
                                }
                                // Views into the line: the 14-character value (trimmed of blanks and
                                // tabs) and the LLI character; the SNR character is not consumed.
                                const std::string_view field(line.data() + start_pos, 16);
                                const std::string_view value_str = trimmedView(field.substr(0, 14), " \t");
                                const char lli_c = field[14];
                                if (value_str.empty()) {
                                    continue; // Empty observation
                                }
                                try {
                                    double value = obsFieldToDouble(value_str);
                                    // RINEX 3 zero-sentinel guard, armed by
                                    // processing.rinex_skip_zero_values (off by
                                    // default; docs/record/SPEC_rinex_zero_sentinel.md): the
                                    // standard writes missing observations "as 0.0 or
                                    // blanks", so a written zero means data not
                                    // available, not a measurement.  The 2.x branch
                                    // below skips zeros unconditionally.  With the
                                    // guard off, a written zero is ingested (a 0-cycle
                                    // phase is a ~2e7 m pseudo-observation when the
                                    // cell sits above the elevation mask).
                                    if (value == 0.0 && config_.rinexSkipZeroValues()) {
                                        ++zero_sentinels_skipped_;
                                        continue;
                                    }
                                    /*
                                    if (system == System::GLONASS && glonass_freq_slots_.count(sat_id)) {
                                        value = rescaleGlonassMeasurement(value, obs_types[j], sat_id);
                                    }
                                    */
                                    // Optionally subtract the receiver-applied SYS / PHASE SHIFT
                                    // from raw phase observations (cycles).  Off by default:
                                    // most modern BIA products (CODE, CAS, GFZ) are calibrated
                                    // against the receiver-shifted phases as recorded in RINEX,
                                    // so leaving the shifts in place is the standard PPP
                                    // convention.  Opt in via @c model_corrections.apply_phase_shifts
                                    // when running with bias products explicitly calibrated for
                                    // the unshifted convention.  Code observations are unaffected
                                    // either way.
                                    if (config_.getModelCorrections().apply_phase_shifts
                                        && !obs_types[j].empty() && obs_types[j][0] == 'L') {
                                        const double* shift = nullptr;
                                        auto sat_it = header_.phase_shifts_by_sat.find(sat_id);
                                        if (sat_it != header_.phase_shifts_by_sat.end()) {
                                            auto code_it = sat_it->second.find(obs_types[j]);
                                            if (code_it != sat_it->second.end()) {
                                                shift = &code_it->second;
                                            }
                                        }
                                        if (shift == nullptr) {
                                            auto sys_it = header_.phase_shifts.find(system);
                                            if (sys_it != header_.phase_shifts.end()) {
                                                auto code_it = sys_it->second.find(obs_types[j]);
                                                if (code_it != sys_it->second.end()) {
                                                    shift = &code_it->second;
                                                }
                                            }
                                        }
                                        if (shift != nullptr) {
                                            value -= *shift;
                                        }
                                    }
                                    obs.measurements[obs_types[j]] = value;

                                    const auto& n = config_.getDefaultMeasurementNoise();
                                    const double default_code_var = n.code_std_m * n.code_std_m;
                                    const double default_phase_var = n.phase_std_m * n.phase_std_m;
                                    const double default_doppler_var = n.doppler_std_m * n.doppler_std_m;

                                    double variance = default_code_var;
                                    if (!obs_types[j].empty()) {
                                        switch (obs_types[j][0]) {
                                        case 'L': variance = default_phase_var; break;
                                        case 'D': variance = default_doppler_var; break;
                                        case 'S': variance = 1.0; break;
                                        default:  variance = default_code_var; break;
                                        }
                                    }

                                    obs.variances[obs_types[j]] = variance;
                                    // A digit is the flag (std::stoi of the one character); anything else is 0.
                                    obs.lli_flags[obs_types[j]] = (lli_c >= '0' && lli_c <= '9') ? lli_c - '0' : 0;
                                }
                                catch (const std::exception& e) {
                                    log_manager_.getLogger("rinex_parser")->debug("Invalid observation value for {} {}: {}", sat_id, obs_types[j], e.what());
                                }
                            }
                            if (!obs.measurements.empty() && !(drop_doppler_only && dopplerOnly(obs))) {
                                observations_.push_back(std::move(obs));
                            }
                        }
                    }
                    else {
                        // RINEX 2.x epoch + observation parsing.
                        //
                        // Epoch record, as 0-based offsets used by the code below (the
                        // RINEX spec's 1-based columns are one higher):
                        //   col 1-2   : 2-digit year
                        //   col 4-5   : month
                        //   col 7-8   : day
                        //   col 10-11 : hour
                        //   col 13-14 : minute
                        //   col 15-25 : seconds (F11.7)
                        //   col 28    : epoch flag (0 ok, 1 power fail, 2-5 events, 6 cycle slip)
                        //   col 29-31 : number of satellites (or records-to-follow for events)
                        //   col 32+   : satellite list, A1 + I2.2 per sat, max 12 per line.
                        //               Continuation lines pad cols 0-31 with spaces.
                        //
                        // Per-satellite observation block: ceil(N_obs_types / 5) lines, each
                        // with up to 5 observations laid out as F14.3, I1, I1 (16 chars each).
                        // 0.0 means "data not available".

                        // Strip a trailing CR so column-based slicing is robust on CRLF files.
                        if (!line.empty() && line.back() == '\r') line.pop_back();

                        // An epoch record starts with a space and has digits at columns 1-2
                        // (the 2-digit year). Anything else (orphan obs lines, blank rows from
                        // truncated event records, etc.) is skipped without a log entry.
                        if (line.size() < 32 ||
                            !std::isdigit(static_cast<unsigned char>(line[1])) ||
                            !std::isdigit(static_cast<unsigned char>(line[2]))) {
                            continue;
                        }

                        int year = 0, month = 0, day = 0, hour = 0, minute = 0;
                        double seconds = 0.0;
                        int epoch_flag = 0, num_records = 0;

                        if (!parseFixedInt   (line,  1,  2, year)    ||
                            !parseFixedInt   (line,  4,  2, month)   ||
                            !parseFixedInt   (line,  7,  2, day)     ||
                            !parseFixedInt   (line, 10,  2, hour)    ||
                            !parseFixedInt   (line, 13,  2, minute)  ||
                            !parseFixedDouble(line, 15, 11, seconds)) {
                            log_manager_.getLogger("rinex_parser")->debug(
                                "Skipping malformed v2 epoch line: {}", line);
                            continue;
                        }
                        // The flag and num-records columns may be blank for sparse files;
                        // both default to zero on parse failure (which is the benign case).
                        parseFixedInt(line, 28, 1, epoch_flag);
                        parseFixedInt(line, 29, 3, num_records);

                        // Event records (flag 2-5) carry num_records header-style lines that
                        // are not consumed; skip them to stay aligned with the epoch records.
                        if (epoch_flag >= 2 && epoch_flag <= 5) {
                            for (int i = 0; i < num_records; ++i) {
                                std::string skipline;
                                if (!std::getline(file, skipline)) break;
                            }
                            continue;
                        }
                        // Cycle-slip flag (6) records list satellites with no obs values; skip.
                        if (epoch_flag == 6) {
                            const int v2_sat_lines = (num_records + 11) / 12 - 1; // continuation lines only
                            for (int i = 0; i < v2_sat_lines; ++i) {
                                std::string skipline;
                                if (!std::getline(file, skipline)) break;
                            }
                            continue;
                        }
                        if (epoch_flag != 0 && epoch_flag != 1) {
                            log_manager_.getLogger("rinex_parser")->debug(
                                "Skipping v2 epoch with unsupported flag {}", epoch_flag);
                            continue;
                        }

                        // RINEX 2.x convention: years <80 belong to the 2000s, otherwise 1900s.
                        year = (year < 80) ? (2000 + year) : (1900 + year);

                        GnssTime epoch_time = TimeUtils::GnssTimeFromDate(
                            year, month, day, hour, minute, seconds, header_.time_system);
                        if (first_epoch) {
                            time_of_first_obs_ = epoch_time;
                            first_epoch = false;
                        }

                        // Parse-window clip (see the v3 path): stop once an epoch is
                        // more than the requested span past the first epoch, so the
                        // time-ordered tail is not parsed and copied.
                        if (max_obs_span_s_ > 0.0 &&
                            TimeUtils::continuousGpsSeconds(epoch_time) -
                                TimeUtils::continuousGpsSeconds(time_of_first_obs_) > max_obs_span_s_) {
                            break;
                        }

                        // Pull satellite IDs from the epoch line (cols 32+) plus continuation
                        // lines (also at cols 32+). Each ID is 3 chars: system letter + 2-digit PRN.
                        // Pre-RINEX-2.10 GPS-only files may emit a leading space in place of the
                        // system letter ("  5"); those are converted to "G05".
                        std::vector<std::string> sat_ids;
                        sat_ids.reserve(static_cast<size_t>(num_records));

                        auto extractSatsFromLine = [&](const std::string& src) {
                            for (size_t pos = 32;
                                 pos + 3 <= src.size() &&
                                 sat_ids.size() < static_cast<size_t>(num_records);
                                 pos += 3) {
                                std::string sat = src.substr(pos, 3);
                                // All-blank slot signals the end of the on-line list.
                                if (sat.find_first_not_of(' ') == std::string::npos) break;

                                // Normalize a blank system letter and a blank PRN tens digit:
                                //   "  5" or " 05" -> "G05"   (legacy GPS-only files)
                                //   "G 5"          -> "G05"
                                if (sat[0] == ' ') sat[0] = 'G';
                                if (sat[1] == ' ') sat[1] = '0';
                                if (sat.size() < 3 || sat[2] == ' ') {
                                    // Defensive: shouldn't happen if file is well-formed.
                                    log_manager_.getLogger("rinex_parser")->debug(
                                        "Malformed sat slot at col {} in: {}", pos, src);
                                    continue;
                                }
                                sat_ids.push_back(sat);
                            }
                        };
                        extractSatsFromLine(line);

                        while (sat_ids.size() < static_cast<size_t>(num_records)) {
                            std::string contline;
                            if (!std::getline(file, contline)) break;
                            if (!contline.empty() && contline.back() == '\r') contline.pop_back();
                            // Continuation lines pad cols 0-31 with spaces; if they're shorter,
                            // pad so col 32 is reachable.
                            if (contline.size() < 32) contline.resize(32, ' ');
                            extractSatsFromLine(contline);
                        }

                        if (sat_ids.size() != static_cast<size_t>(num_records)) {
                            log_manager_.getLogger("rinex_parser")->warn(
                                "Epoch declared {} satellites; recovered {} IDs",
                                num_records, sat_ids.size());
                        }

                        // RINEX 2.x shares one type list across systems, and the header
                        // parse stores it under every system; read it from the GPS entry.
                        const auto& shared_obs_types = header_.obs_types[System::GPS];
                        if (shared_obs_types.empty()) {
                            log_manager_.getLogger("rinex_parser")->error(
                                "No # / TYPES OF OBSERV declared in v2 header; cannot parse epoch.");
                            // Without an obs-types declaration the number of lines per
                            // satellite is unknown, so this epoch is abandoned.
                            continue;
                        }
                        const size_t n_obs_types = shared_obs_types.size();
                        const size_t lines_per_sat = (n_obs_types + 4) / 5; // ceil(N/5)

                        const auto& noise_cfg = config_.getDefaultMeasurementNoise();
                        const double default_code_var    = noise_cfg.code_std_m    * noise_cfg.code_std_m;
                        const double default_phase_var   = noise_cfg.phase_std_m   * noise_cfg.phase_std_m;
                        const double default_doppler_var = noise_cfg.doppler_std_m * noise_cfg.doppler_std_m;

                        for (const auto& sat_id : sat_ids) {
                            // Read the per-satellite obs block into a single buffer, each line
                            // padded to 80 chars, so obs[j] sits at a fixed offset even when
                            // the source file strips trailing whitespace.  The buffer and the
                            // line string are reused across satellites and epochs.
                            obs_buf.clear();
                            obs_buf.reserve(80 * lines_per_sat);
                            bool short_block = false;
                            for (size_t k = 0; k < lines_per_sat; ++k) {
                                if (!std::getline(file, oline)) {
                                    short_block = true;
                                    break;
                                }
                                if (!oline.empty() && oline.back() == '\r') oline.pop_back();
                                if (oline.size() < 80) oline.resize(80, ' ');
                                obs_buf += oline;
                            }
                            if (short_block) {
                                log_manager_.getLogger("rinex_parser")->warn(
                                    "Unexpected EOF while reading obs block for {}", sat_id);
                                break;
                            }

                            const System system = systemFromSatPrefix(sat_id[0]);
                            if (system == System::Unknown) {
                                log_manager_.getLogger("rinex_parser")->debug(
                                    "Unknown system for satellite '{}'; skipping epoch row", sat_id);
                                continue;
                            }

                            RinexObservation obs;
                            obs.satellite   = sat_id;
                            obs.system      = system;
                            obs.time        = epoch_time;
                            obs.receiver_id = header_.marker_name;

                            // Share one obs-code layout per system.  RINEX 2 codes are
                            // stored under their engine names (v2EngineCodes_: translated
                            // to three characters, then the phase-family intake's renames),
                            // so the layout is built from those names, once per system,
                            // then cached.
                            const std::vector<std::string>& engine_codes = v2EngineCodes_(system);
                            {
                                auto cached = obs_layouts_.find(system);
                                if (cached != obs_layouts_.end()) {
                                    obs.attachLayout(cached->second);
                                } else {
                                    obs.attachLayout(getObsLayout(system, engine_codes));
                                }
                            }

                            for (size_t j = 0; j < n_obs_types; ++j) {
                                // Apply the processing.rinex_types filter.  RINEX 2.x
                                // pseudoranges flagged as 'P' (encrypted P(Y) or
                                // GLONASS P) translate to 'C' codes in the v3 form
                                // the downstream pipeline expects, so map 'P' to
                                // 'C' before checking the filter; otherwise
                                // rinex_types="CL" against a v2 file with P1/P2
                                // would drop all pseudoranges without a message.
                                if (!shared_obs_types[j].empty()) {
                                    char tletter = shared_obs_types[j][0];
                                    if (tletter == 'P') tletter = 'C';
                                    if (!config_.isRinexTypeEnabled(tletter)) continue;
                                }
                                const size_t line_idx = j / 5;
                                const size_t slot_idx = j % 5;
                                const size_t base = line_idx * 80 + slot_idx * 16;
                                if (base + 16 > obs_buf.size()) break;

                                const std::string_view value_str =
                                    trimmedView(std::string_view(obs_buf).substr(base, 14), " \t\r\n");
                                const char lli_c = obs_buf[base + 14];
                                // (SNR strength indicator is at base+15; not currently consumed.)

                                if (value_str.empty()) continue;

                                double value = 0.0;
                                try { value = obsFieldToDouble(value_str); }
                                catch (const std::exception&) {
                                    log_manager_.getLogger("rinex_parser")->debug(
                                        "Invalid v2 obs value '{}' for {} {}",
                                        value_str, sat_id, shared_obs_types[j]);
                                    continue;
                                }
                                // Per RINEX 2.x: 0.0 indicates "observation not made".
                                if (value == 0.0) continue;

                                // The v2 2-char code under its engine name: the v3 3-char form
                                // the downstream pipeline (PppModel, MeasurementModel, etc.)
                                // expects, renamed by the phase-family intake (v2EngineCodes_).
                                const std::string& v3_code = engine_codes[j];

                                obs.measurements[v3_code] = value;

                                double variance = default_code_var;
                                switch (v3_code[0]) {
                                case 'L': variance = default_phase_var;   break;
                                case 'D': variance = default_doppler_var; break;
                                case 'S': variance = 1.0;                 break;
                                case 'C':
                                default:  variance = default_code_var;    break;
                                }
                                obs.variances[v3_code] = variance;

                                int lli = 0;
                                if (lli_c >= '0' && lli_c <= '9') lli = lli_c - '0';
                                obs.lli_flags[v3_code] = lli;
                            }

                            if (!obs.measurements.empty() && !(drop_doppler_only && dopplerOnly(obs))) {
                                observations_.push_back(std::move(obs));
                            }
                        }
                    }
                }
            }
            file.close();
            if (zero_sentinels_skipped_ > 0) {
                log_manager_.getLogger("rinex_parser")->info(
                    "RINEX 3 zero-sentinel guard: skipped {} written-0.0 observation "
                    "value(s) in {} (missing-observation sentinels, RINEX 3 convention)",
                    zero_sentinels_skipped_, rinex_path.string());
            }
            log_manager_.getLogger("rinex_parser")->info("Parsed RINEX file: {}, {} observations, version: {}, time_system: {}, "
                "marker_name: {}, marker_number: {}, antenna_type: {}, antenna_hen: ({:.3f}, {:.3f}, {:.3f}), "
                "azimuth: {:.3f} deg, elevation: {:.3f} deg, mode: {}",
                rinex_path.string(), observations_.size(), header_.version, header_.time_system,
                header_.marker_name, header_.marker_number, header_.antenna_type,
                header_.antenna_delta_hen[0], header_.antenna_delta_hen[1], header_.antenna_delta_hen[2],
                header_.antenna_azimuth_deg, header_.antenna_elevation_deg,
                config_.getProcessingMode() == ProcessingMode::PPP ? "PPP" : "PPP-RTK");
            return !observations_.empty();
        }
        catch (const std::exception& e) {
            log_manager_.getLogger("rinex_parser")->error("Error parsing RINEX file {}: {}", product_parser_.getProductPath("RNX").string(), e.what());
            file.close();
            return false;
        }
    }

    void RinexParser::applyObsCodeRenames_(System system, const std::string& label, std::vector<std::string>& codes) {
        const auto rn = obs_code_renames_.find(system);
        if (rn == obs_code_renames_.end()) return;
        const std::vector<std::string> declared = codes;
        std::string renamed, kept;
        for (std::string& code : codes) {
            const auto to = rn->second.find(code);
            if (to == rn->second.end()) continue;
            if (std::find(declared.begin(), declared.end(), to->second) != declared.end()) {
                kept += (kept.empty() ? "" : " ") + code;
                continue;
            }
            renamed += (renamed.empty() ? "" : " ") + code + ">" + to->second;
            applied_obs_code_renames_[system].emplace_back(code, to->second);
            code = to->second;
        }
        if (!renamed.empty() || !kept.empty())
            log_manager_.getLogger("rinex_parser")->info(
                "Phase-family intake for system {}: read as {}{}{}", label,
                renamed.empty() ? "(none)" : renamed, kept.empty() ? "" : "; kept (both declared): ",
                kept);
    }

    const std::vector<std::string>& RinexParser::v2EngineCodes_(System system) {
        if (const auto it = v2_engine_codes_.find(system); it != v2_engine_codes_.end()) return it->second;
        // RINEX 2.x shares one type list across systems; the header parse stores it under every system.
        const auto& shared = header_.obs_types[System::GPS];
        std::vector<std::string> codes;
        codes.reserve(shared.size());
        for (const std::string& v2_code : shared) codes.push_back(translateV2ObsCodeToV3(v2_code, system));
        applyObsCodeRenames_(system, std::string(1, rinexLetter(system)), codes);
        return v2_engine_codes_.emplace(system, std::move(codes)).first->second;
    }

    std::vector<std::string> RinexParser::engineObsCodes(System system) const {
        if (header_.version < 3.0) {
            const auto it = v2_engine_codes_.find(system);
            return it == v2_engine_codes_.end() ? std::vector<std::string>{} : it->second;
        }
        const auto it = header_.obs_types.find(system);
        return it == header_.obs_types.end() ? std::vector<std::string>{} : it->second;
    }

    Eigen::Vector3d RinexParser::getArpPositionXyz() const {
        // Marker -> ARP through the header eccentricity.  The conversion itself
        // lives in Coordinates (the single owner of the H/E/N convention); this
        // accessor only pairs the two header fields that belong together.
        return Coordinates::markerToArp(getApproxPositionXyz(), getAntennaDeltaHen());
    }

    /**
     * @brief Validate measurement rate and epoch intervals parsed from the RINEX file.
     *
     * Checks the header-declared measurement interval (if present) and validates
     * consecutive epoch intervals computed from `observations_`.
     *
     * Behavior:
     * - Returns true immediately when `observations_` is empty.
     * - If `header_.interval` is present, verifies it is in [0.01, 300.0] seconds;
     *   logs an error and returns false if outside that range, and logs a warning
     *   when it differs from the expected 30.0 s test value.
     * - Iterates consecutive observations (skips identical epoch times), computes
     *   delta-t as the difference of TOW values, and accounts for GPS week
     *   rollover by adding 604800.0 s when dt < 0.0.
     * - Requires each epoch interval dt to be within [0.01, 300.0] s; logs an error
     *   and returns false on the first invalid interval, and logs a warning when dt
     *   deviates from 30.0 s.
     *
     * @note Logs through the spdlog default logger (`Logging::safeDefaultLogger()`),
     *       not the "rinex_parser" logger.
     *
     * @return true if the header interval (if present) and all epoch intervals are
     *         within allowed ranges; false if any invalid interval is detected.
     */
    bool RinexParser::validateMeasurementRate() const {
        if (observations_.empty()) return true;

        // Resolved once, not per iteration: the epoch-interval warning below sits in
        // a loop over every observation, and each resolution takes spdlog's
        // process-wide registry mutex.  Holding the shared_ptr for the whole function
        // also pins one logger for the duration.  See logging/SafeLogger.hpp.
        const auto log = Logging::safeDefaultLogger();

        // Check header interval (expect ~30s for test file)
        if (header_.interval.has_value()) {
            double interval = header_.interval.value();
            if (interval < 0.01 || interval > 300.0) {
                log->error("Header interval {}s is outside allowed range [0.01s, 300s]", interval);
                return false;
            }
            if (std::abs(interval - 30.0) > 1e-3) {
                log->warn("Header interval {}s differs from expected 30s for test file", interval);
            }
        }

        // Validate epoch intervals
        for (size_t i = 1; i < observations_.size(); ++i) {
            if (observations_[i].time == observations_[i - 1].time) continue;
            double dt = observations_[i].time.tow - observations_[i - 1].time.tow;
            if (dt < 0.0) {
                dt += TimeUtils::SECONDS_IN_WEEK; // Handle week rollover
            }
            if (dt < 0.01 || dt > 300.0) {
                log->error("Epoch interval {}s is outside allowed range [0.01s, 300s]", dt);
                return false;
            }
            if (std::abs(dt - 30.0) > 1e-3) {
                log->warn("Epoch interval {}s differs from expected 30s", dt);
            }
        }
        return true;
    }

    /**
     * @brief Validate a RINEX 3.x observation code for a specific GNSS system.
     *
     * Validates the syntactic format of a RINEX 3.x observation code and verifies
     * it is allowed for the provided GNSS system. The expected syntactic pattern
     * is one of the observation-type letters {C,L,D,S}, followed by a digit and
     * an uppercase letter (e.g. "C1C", "L2P").
     *
     * Behavior:
     * - Performs a lightweight syntactic check: length == 3, first char in {C,L,D,S},
     *   second char is a digit, third char is an uppercase letter.
     * - Looks up the provided GNSS system in an internal table of valid codes and
     *   confirms membership. If the system has no table or the code is not listed,
     *   the code is considered invalid.
     * - Logs diagnostic messages at debug level for invalid formats, unknown systems,
     *   or unsupported codes.
     *
     * @return std::optional<std::string> containing the observation code, unchanged,
     *         on success, or std::nullopt if the code is syntactically invalid or not
     *         permitted for the given system.  The header parse keeps a rejected
     *         code in the declared list anyway (with a warning), so column order holds.
     */
    std::optional<std::string> RinexParser::validateObsCode(const std::string& code, System system) const {
        // RINEX 3.x observation code format: [CLDS][0-9][A-Z]
        if (code.length() != 3 || (code[0] != 'C' && code[0] != 'L' && code[0] != 'D' && code[0] != 'S') ||
            !std::isdigit(code[1]) || !std::isupper(code[2])) {
            log_manager_.getLogger("rinex_parser")->debug("Invalid observation code format: {} for system {}", code,
                system == System::GPS ? "GPS" : system == System::Galileo ? "Galileo" :
                system == System::GLONASS ? "GLONASS" : system == System::BeiDou ? "BeiDou" :
                system == System::QZSS ? "QZSS" : system == System::SBAS ? "SBAS" : "Unknown");
            return std::nullopt;
        }

        static const std::map<System, std::vector<std::string>> valid_codes = {
            {System::GPS, {
                // L1: C/A, L1C, P(Y), Z-tracking, M-code
                "C1C", "C1S", "C1L", "C1X", "C1P", "C1W", "C1Y", "C1M",
                "L1C", "L1S", "L1L", "L1X", "L1P", "L1W", "L1Y", "L1M",
                "D1C", "D1S", "D1L", "D1X", "D1P", "D1W", "D1Y", "D1M",
                "S1C", "S1S", "S1L", "S1X", "S1P", "S1W", "S1Y", "S1M",
                // L2: C/A, L2C, P(Y), Z-tracking, M-code
                "C2C", "C2S", "C2L", "C2X", "C2P", "C2W", "C2Y", "C2M",
                "L2C", "L2S", "L2L", "L2X", "L2P", "L2W", "L2Y", "L2M",
                "D2C", "D2S", "D2L", "D2X", "D2P", "D2W", "D2Y", "D2M",
                "S2C", "S2S", "S2L", "S2X", "S2P", "S2W", "S2Y", "S2M",
                // L5: I, Q, I+Q
                "C5I", "C5Q", "C5X", "L5I", "L5Q", "L5X", "D5I", "D5Q", "D5X", "S5I", "S5Q", "S5X"
            }},
            {System::Galileo, {
                // E1: B, C, B+C
                "C1B", "C1C", "C1X", "L1B", "L1C", "L1X", "D1B", "D1C", "D1X", "S1B", "S1C", "S1X",
                // E5a: I, Q, I+Q
                "C5I", "C5Q", "C5X", "L5I", "L5Q", "L5X", "D5I", "D5Q", "D5X", "S5I", "S5Q", "S5X",
                // E5b: I, Q, I+Q
                "C7I", "C7Q", "C7X", "L7I", "L7Q", "L7X", "D7I", "D7Q", "D7X", "S7I", "S7Q", "S7X",
                // E6: B, C, B+C
                "C6B", "C6C", "C6X", "L6B", "L6C", "L6X", "D6B", "D6C", "D6X", "S6B", "S6C", "S6X",
                // E5a+b: I, Q, I+Q
                "C8I", "C8Q", "C8X", "L8I", "L8Q", "L8X", "D8I", "D8Q", "D8X", "S8I", "S8Q", "S8X"
            }},
            {System::GLONASS, {
                // G1: C/A, P
                "C1C", "C1P", "L1C", "L1P", "D1C", "D1P", "S1C", "S1P",
                // G2: C/A, P
                "C2C", "C2P", "L2C", "L2P", "D2C", "D2P", "S2C", "S2P",
                // G3: I, Q, I+Q
                "C3I", "C3Q", "C3X", "L3I", "L3Q", "L3X", "D3I", "D3Q", "D3X", "S3I", "S3Q", "S3X"
            }},
            {System::BeiDou, {
                // B1I: I, Q, I+Q
                "C2I", "C2Q", "C2X", "L2I", "L2Q", "L2X", "D2I", "D2Q", "D2X", "S2I", "S2Q", "S2X",
                // B3I: I, Q, I+Q
                "C6I", "C6Q", "C6X", "L6I", "L6Q", "L6X", "D6I", "D6Q", "D6X", "S6I", "S6Q", "S6X",
                // B1C: D, P, D+P
                "C1D", "C1P", "C1X", "L1D", "L1P", "L1X", "D1D", "D1P", "D1X", "S1D", "S1P", "S1X",
                // B2a: D, Z, D+Z
                "C5D", "C5Z", "C5X", "L5D", "L5Z", "L5X", "D5D", "D5Z", "D5X", "S5D", "S5Z", "S5X",
                // B2I / B2b: I, Q, I+Q, D, Z
                "C7I", "C7Q", "C7X", "C7D", "C7Z", "L7I", "L7Q", "L7X", "L7D", "L7Z", "D7I", "D7Q", "D7X", "D7D", "D7Z", "S7I", "S7Q", "S7X", "S7D", "S7Z",
                // B2a+b: I, Q, I+Q
                "C8I", "C8Q", "C8X", "L8I", "L8Q", "L8X", "D8I", "D8Q", "D8X", "S8I", "S8Q", "S8X"
            }},
            {System::QZSS, {
                // L1: C/A, L1C (D, P, D+P)
                "C1C", "C1S", "C1L", "C1X", "L1C", "L1S", "L1L", "L1X", "D1C", "D1S", "D1L", "D1X",
                "S1C", "S1S", "S1L", "S1X",
                // L2: L2C
                "C2S", "C2L", "C2X", "L2S", "L2L", "L2X", "D2S", "D2L", "D2X", "S2S", "S2L", "S2X",
                // L5: I, Q, I+Q
                "C5I", "C5Q", "C5X", "L5I", "L5Q", "L5X", "D5I", "D5Q", "D5X", "S5I", "S5Q", "S5X",
                // L6: D, E
                "C6D", "C6E", "C6X", "L6D", "L6E", "L6X", "D6D", "D6E", "D6X", "S6D", "S6E", "S6X"
            }},
            {System::SBAS, {
                // L1: C/A
                "C1C", "C1X", "L1C", "L1X", "D1C", "D1X", "S1C", "S1X",
                // L5: I, Q, I+Q
                "C5I", "C5Q", "C5X", "L5I", "L5Q", "L5X", "D5I", "D5Q", "D5X", "S5I", "S5Q", "S5X"
            }}
        };

        auto it = valid_codes.find(system);
        if (it == valid_codes.end()) {
            log_manager_.getLogger("rinex_parser")->debug("No valid codes defined for system {}", system == System::GPS ? "GPS" :
                system == System::Galileo ? "Galileo" : system == System::GLONASS ? "GLONASS" : system == System::BeiDou ? "BeiDou" :
                system == System::QZSS ? "QZSS" : system == System::SBAS ? "SBAS" : "Unknown");
            return std::nullopt;
        }
        if (std::find(it->second.begin(), it->second.end(), code) != it->second.end()) {
            return std::optional<std::string>{code};
        }
        log_manager_.getLogger("rinex_parser")->debug("Observation code {} not valid for system {}", code, system == System::GPS ? "GPS" :
            system == System::Galileo ? "Galileo" : system == System::GLONASS ? "GLONASS" : system == System::BeiDou ? "BeiDou" :
            system == System::QZSS ? "QZSS" : system == System::SBAS ? "SBAS" : "Unknown");
        return std::nullopt;
    }

    /**
     * @brief Return epoch times extracted from parsed observations.
     *
     * Extracts the `time` field from each stored `RinexObservation` and returns
     * them in the same order as `observations_`. Note that the vector may contain
     * duplicate times because `observations_` stores one entry per satellite per
     * epoch (i.e., multiple observations sharing the same epoch produce repeated
     * times).
     *
     * This method does not modify internal state.
     *
     * @return std::vector<GnssTime> Vector of epoch times (GPS week + TOW) in the
     *         same iteration order as `observations_`.
     *
     * @note For a unique, sorted list of epoch times call `getEpochTimes()` and
     *       post-process the result (e.g., sort + erase unique).
     */
    std::vector<GnssTime> RinexParser::getEpochTimes() const {
        std::vector<GnssTime> epoch_times;
        for (const auto& obs : observations_) {
            epoch_times.push_back(obs.time);
        }
        return epoch_times;
    }

} // namespace GnssProcessor
