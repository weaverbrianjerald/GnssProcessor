/**
 * @file StationInfoFile.cpp
 * @brief Implementation of the SIF loader / registry (see StationInfoFile.hpp).
 */

#include "products/StationInfoFile.hpp"
#include "products/StationInfoScanProbe.hpp"
#include "products/TextTrim.hpp"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

    /// Read a numeric field, returning @p def if missing/non-numeric.
    double jnum(const nlohmann::json& j, const char* key, double def = 0.0) {
        auto it = j.find(key);
        return (it != j.end() && it->is_number()) ? it->get<double>() : def;
    }

    /// Read a string field, returning empty if missing/non-string.
    std::string jstr(const nlohmann::json& j, const char* key) {
        auto it = j.find(key);
        return (it != j.end() && it->is_string()) ? it->get<std::string>() : std::string{};
    }

    /// Read a boolean field, returning @p def if missing/non-boolean.
    bool jbool(const nlohmann::json& j, const char* key, bool def = false) {
        auto it = j.find(key);
        return (it != j.end() && it->is_boolean()) ? it->get<bool>() : def;
    }

    /// Read a 3-element numeric array into a vector (zeros if missing/short).
    Eigen::Vector3d jvec3(const nlohmann::json& j, const char* key) {
        Eigen::Vector3d v = Eigen::Vector3d::Zero();
        auto it = j.find(key);
        if (it != j.end() && it->is_array() && it->size() >= 3) {
            for (int k = 0; k < 3; ++k)
                if ((*it)[k].is_number()) v[k] = (*it)[k].get<double>();
        }
        return v;
    }

    /// Read a numeric array of arbitrary length (empty if missing).
    std::vector<double> jarr(const nlohmann::json& j, const char* key) {
        std::vector<double> out;
        auto it = j.find(key);
        if (it != j.end() && it->is_array()) {
            out.reserve(it->size());
            for (const auto& e : *it)
                if (e.is_number()) out.push_back(e.get<double>());
        }
        return out;
    }

    /// Trim ASCII whitespace and upper-case (for case-insensitive key matching).
    std::string upperTrim(std::string s) {
        s = trimCopy(s);
        for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s;
    }

    /// Convert a SIF timestamp ("YYYY-MM-DDTHH:MM:SS TZ") to a decimal year.
    ///
    /// The timezone suffix (UTC / GPS) is ignored: the GPS-UTC offset (18 s or
    /// less) is far below the resolution that decimal-year window selection and
    /// velocity propagation need.  Any year >= 9000 (an open-ended SIF END such as
    /// "9999-...") maps to 9999.0, so it compares as later than any real epoch.
    /// A string with fewer than three parsable date fields returns 0.0.
    double decimalYearFromSif(const std::string& s) {
        int Y = 0, M = 1, D = 1, h = 0, mi = 0, se = 0;
        if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &mi, &se) < 3)
            return 0.0;
        if (Y >= 9000) return 9999.0;  // open-ended END sentinel
        if (M < 1 || M > 12) M = 1;
        if (D < 1) D = 1;
        static const int cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
        const bool leap = (Y % 4 == 0 && (Y % 100 != 0 || Y % 400 == 0));
        const int doy = cum[M - 1] + (D - 1) + ((leap && M > 2) ? 1 : 0);
        const double diy = leap ? 366.0 : 365.0;
        return Y + (doy + (h * 3600.0 + mi * 60.0 + se) / 86400.0) / diy;
    }

} // namespace

namespace {

    /// Ocean tidal loading (FES2014b, Up/East/North amplitudes & phases).
    void fillOceanTideLoading(const nlohmann::json& sj, StationInfo& st) {
        if (auto otlit = sj.find("OCEAN_TIDE_LOADING"); otlit != sj.end() && otlit->is_object()) {
            bool any = false;
            for (std::size_t k = 0; k < 11; ++k) {
                auto cit = otlit->find(SIF_OTL_CONSTITUENTS[k]);
                if (cit != otlit->end() && cit->is_object()) {
                    SifOtlConstituent c;
                    c.up_amp    = jnum(*cit, "UP_AMPLITUDE");
                    c.east_amp  = jnum(*cit, "EAST_AMPLITUDE");
                    c.north_amp = jnum(*cit, "NORTH_AMPLITUDE");
                    c.up_phase    = jnum(*cit, "UP_PHASE");
                    c.east_phase  = jnum(*cit, "EAST_PHASE");
                    c.north_phase = jnum(*cit, "NORTH_PHASE");
                    st.otl[k] = c;
                    any = true;
                }
            }
            st.has_otl = any;
        }
    }

    /// Ocean pole tide (Desai load coefficients, NEU real/imag).
    void fillOceanPoleTide(const nlohmann::json& sj, StationInfo& st) {
        if (auto optit = sj.find("OCEAN_POLE_TIDE"); optit != sj.end() && optit->is_object()) {
            st.opt.north_real = jnum(*optit, "NORTH_REAL");
            st.opt.north_imag = jnum(*optit, "NORTH_IMAGINARY");
            st.opt.east_real  = jnum(*optit, "EAST_REAL");
            st.opt.east_imag  = jnum(*optit, "EAST_IMAGINARY");
            st.opt.up_real    = jnum(*optit, "UP_REAL");
            st.opt.up_imag    = jnum(*optit, "UP_IMAGINARY");
            st.opt.valid = true;
        }
    }

    /// Antenna history.
    void fillAntennas(const nlohmann::json& sj, StationInfo& st) {
        if (auto ant = sj.find("ANTENNA"); ant != sj.end() && ant->is_array()) {
            st.antennas.reserve(ant->size());
            for (const auto& aj : *ant) {
                SifAntennaWindow w;
                w.start_year = decimalYearFromSif(jstr(aj, "START"));
                w.end_year   = decimalYearFromSif(jstr(aj, "END"));
                w.type   = jstr(aj, "TYPE");
                w.serial = jstr(aj, "SERIAL_NUMBER");
                w.arp_minus_grp_enu = jvec3(aj, "ARP_MINUS_GRP_ENU");
                w.orientation_deg = jnum(aj, "ORIENTATION");
                w.do_not_use = jbool(aj, "DO_NOT_USE");
                st.antennas.push_back(std::move(w));
            }
        }
    }

    /// Receiver history.
    void fillReceivers(const nlohmann::json& sj, StationInfo& st) {
        if (auto rec = sj.find("RECEIVER"); rec != sj.end() && rec->is_array()) {
            st.receivers.reserve(rec->size());
            for (const auto& rj : *rec) {
                SifReceiverWindow w;
                w.start_year = decimalYearFromSif(jstr(rj, "START"));
                w.end_year   = decimalYearFromSif(jstr(rj, "END"));
                w.type     = jstr(rj, "TYPE");
                w.firmware = jstr(rj, "FIRMWARE");
                w.satellite_systems = jstr(rj, "SATELLITE_SYSTEMS");
                w.do_not_use = jbool(rj, "DO_NOT_USE");
                st.receivers.push_back(std::move(w));
            }
        }
    }

    /// Occupation (ITRF coordinate solutions).
    void fillOccupations(const nlohmann::json& sj, double meta_epoch, StationInfo& st) {
        if (auto occ = sj.find("OCCUPATION"); occ != sj.end() && occ->is_array()) {
            st.occupations.reserve(occ->size());
            for (const auto& oj : *occ) {
                SifOccupation o;
                o.start_year = decimalYearFromSif(jstr(oj, "START"));
                o.end_year   = decimalYearFromSif(jstr(oj, "END"));
                // Each record's own epoch (the NCN cors_ex records carry 2010.0
                // under a 2020.0 METADATA epoch); METADATA only when absent.
                o.reference_epoch_year = jnum(oj, "REFERENCE_EPOCH", meta_epoch);
                o.coordinates  = jvec3(oj, "COORDINATES");
                o.coord_sigmas = jvec3(oj, "COORDINATE_SIGMAS");          // metres (COORDINATE_UNITS=m)
                o.velocity         = jvec3(oj, "VELOCITY") * 1.0e-3;      // mm/y -> m/y
                o.velocity_sigmas  = jvec3(oj, "VELOCITY_SIGMAS") * 1.0e-3;
                o.do_not_use = jbool(oj, "DO_NOT_USE");

                // Assemble the full symmetric 6x6 [X Y Z Vx Vy Vz] covariance.  The
                //   diagonal comes from the sigma arrays (already SI above); the
                //   off-diagonal comes from the 15-element 6X6_COVARIANCE_MATRIX
                //   (mm^2 -> m^2, one 1e-6 factor for every cross term, position and
                //   velocity alike), in row-major upper-triangle order, which is the
                //   SIF/M-PAGES convention.
                const std::vector<double> c = jarr(oj, "6X6_COVARIANCE_MATRIX");
                if (c.size() >= 15) {
                    Eigen::Matrix<double, 6, 6>& C = o.covariance;
                    C.setZero();
                    C(0, 0) = o.coord_sigmas[0] * o.coord_sigmas[0];
                    C(1, 1) = o.coord_sigmas[1] * o.coord_sigmas[1];
                    C(2, 2) = o.coord_sigmas[2] * o.coord_sigmas[2];
                    C(3, 3) = o.velocity_sigmas[0] * o.velocity_sigmas[0];
                    C(4, 4) = o.velocity_sigmas[1] * o.velocity_sigmas[1];
                    C(5, 5) = o.velocity_sigmas[2] * o.velocity_sigmas[2];
                    constexpr double s = 1.0e-6;  // mm^2 -> m^2
                    C(0, 1) = s * c[0];  C(0, 2) = s * c[1];  C(0, 3) = s * c[2];
                    C(0, 4) = s * c[3];  C(0, 5) = s * c[4];
                    C(1, 2) = s * c[5];  C(1, 3) = s * c[6];  C(1, 4) = s * c[7];
                    C(1, 5) = s * c[8];
                    C(2, 3) = s * c[9];  C(2, 4) = s * c[10]; C(2, 5) = s * c[11];
                    C(3, 4) = s * c[12]; C(3, 5) = s * c[13];
                    C(4, 5) = s * c[14];
                    for (int i = 0; i < 6; ++i)
                        for (int j = i + 1; j < 6; ++j) C(j, i) = C(i, j);
                    o.has_covariance = true;
                }
                st.occupations.push_back(std::move(o));
            }
        }
    }

    /// Periodic (seasonal) terms.
    void fillPeriodicTerms(const nlohmann::json& nlt, double meta_epoch, StationInfo& st) {
        if (auto per = nlt.find("PERIODIC_TERMS"); per != nlt.end() && per->is_array()) {
            st.periodic.reserve(per->size());
            for (const auto& bj : *per) {
                SifPeriodicBlock b;
                b.start_year = decimalYearFromSif(jstr(bj, "START"));
                b.end_year   = decimalYearFromSif(jstr(bj, "END"));
                b.reference_epoch_year = meta_epoch;
                if (auto fr = bj.find("FREQUENCIES"); fr != bj.end() && fr->is_array()) {
                    b.freqs.reserve(fr->size());
                    for (const auto& fj : *fr) {
                        SifPeriodicFreq pf;
                        pf.period_yr = jnum(fj, "PERIOD", 1.0);
                        constexpr double mm = 1.0e-3;  // mm -> m (PERIODIC_COEFF_UNITS=mm)
                        pf.x_cos = mm * jnum(fj, "X_COS");
                        pf.x_sin = mm * jnum(fj, "X_SIN");
                        pf.y_cos = mm * jnum(fj, "Y_COS");
                        pf.y_sin = mm * jnum(fj, "Y_SIN");
                        pf.z_cos = mm * jnum(fj, "Z_COS");
                        pf.z_sin = mm * jnum(fj, "Z_SIN");
                        b.freqs.push_back(pf);
                    }
                }
                st.periodic.push_back(std::move(b));
            }
        }
    }

    /// Post-seismic deformation.
    void fillPostSeismic(const nlohmann::json& nlt, StationInfo& st) {
        if (auto psd = nlt.find("POST_SEISMIC"); psd != nlt.end() && psd->is_array()) {
            st.psd.reserve(psd->size());
            for (const auto& pj : *psd) {
                SifPsdBlock pb;
                pb.event_year = decimalYearFromSif(jstr(pj, "EVENT_EPOCH"));
                const auto readComp = [&](const char* key, SifPsdComponent& comp) {
                    if (auto cit = pj.find(key); cit != pj.end() && cit->is_object()) {
                        comp.aexp = jarr(*cit, "AEXP");  // PSD_COEFF_UNITS=m, PSD_TIME_UNITS=y
                        comp.texp = jarr(*cit, "TEXP");
                        comp.alog = jarr(*cit, "ALOG");
                        comp.tlog = jarr(*cit, "TLOG");
                    }
                };
                readComp("EAST",  pb.east);
                readComp("NORTH", pb.north);
                readComp("UP",    pb.up);
                st.psd.push_back(std::move(pb));
            }
        }
    }

    /**
     * Fill one station record from its JSON object: everything below the ID, which the caller has read.
     * Shared by the whole-file load and the build at first lookup, so a record is the same either way.
     */
    void fillStation(const nlohmann::json& sj, double meta_epoch, const std::string& meta_frame, StationInfo& st) {
        st.domes = jstr(sj, "DOMES");
        st.description = jstr(sj, "DESCRIPTION");
        st.reference_frame = meta_frame;
        st.reference_epoch_year = meta_epoch;
        st.approximate_coordinates = jvec3(sj, "APPROXIMATE_COORDINATES");

        fillOceanTideLoading(sj, st);
        fillOceanPoleTide(sj, st);
        fillAntennas(sj, st);
        fillReceivers(sj, st);
        fillOccupations(sj, meta_epoch, st);
        if (auto nlt = sj.find("NONLINEAR_TERMS"); nlt != sj.end() && nlt->is_object()) {
            fillPeriodicTerms(*nlt, meta_epoch, st);
            fillPostSeismic(*nlt, st);
        }
    }

    /// The rest of a stream read in large blocks: in text mode, the characters `f >> doc` read.
    std::string readText(std::ifstream& f) {
        constexpr std::size_t kBlock = std::size_t{1} << 22;
        std::string text;
        std::vector<char> block(kBlock);
        while (f.read(block.data(), static_cast<std::streamsize>(kBlock)) || f.gcount() > 0)
            text.append(block.data(), static_cast<std::size_t>(f.gcount()));
        return text;
    }

    /// Input iterator over a text that publishes how far the JSON parser has read.
    struct CursorIterator {
        using iterator_category = std::input_iterator_tag;
        using value_type = char;
        using difference_type = std::ptrdiff_t;
        using pointer = const char*;
        using reference = const char&;

        const char* p{ nullptr };
        const char** cursor{ nullptr };   ///< Set to the position after each character read.

        reference operator*() const { return *p; }
        CursorIterator& operator++() {
            ++p;
            *cursor = p;
            return *this;
        }
        CursorIterator operator++(int) {
            CursorIterator old = *this;
            ++*this;
            return old;
        }
        bool operator==(const CursorIterator& o) const { return p == o.p; }
        bool operator!=(const CursorIterator& o) const { return p != o.p; }
    };

    /// One element of the STATIONS array as the scan saw it: its text and the two keys the index needs.
    struct ScannedRecord {
        std::size_t begin{ 0 };   ///< Offset of the record's '{' in the file text.
        std::size_t end{ 0 };     ///< One past its '}'.
        std::string id;           ///< As jstr(record, "ID") reads it: the last ID key's string value, else empty.
        std::string domes;        ///< As jstr(record, "DOMES") reads it.
    };

    /**
     * The SAX pass over a SIF file: the whole JSON syntax check (the parser the whole-document parse uses, non-strict
     * as `f >> doc` is, so its error text is the same), and what the DOM reads would find: the last METADATA value and
     * its text, the last STATIONS value, and for each object element of that array its text span with its ID and
     * DOMES.  A repeated key keeps its last value, as the DOM does.
     */
    class SifScan {
    public:
        using json = nlohmann::json;

        explicit SifScan(const char* base) : base_(base), cursor_(base) {}

        const char** cursor() { return &cursor_; }

        bool failed{ false };                 ///< The syntax check failed.
        std::string error;                    ///< The parser's message (the whole-document parse's e.what()).
        bool meta_object{ false };            ///< The last METADATA value is an object.
        std::size_t meta_begin{ 0 }, meta_end{ 0 };   ///< Its text span.
        bool stations_array{ false };         ///< The last STATIONS value is an array.
        std::vector<ScannedRecord> records;   ///< Its object elements, in order.

        bool null() { return scalar(nullptr); }
        bool boolean(bool) { return scalar(nullptr); }
        bool number_integer(json::number_integer_t) { return scalar(nullptr); }
        bool number_unsigned(json::number_unsigned_t) { return scalar(nullptr); }
        bool number_float(json::number_float_t, const json::string_t&) { return scalar(nullptr); }
        bool string(json::string_t& v) { return scalar(&v); }
        bool binary(json::binary_t&) { return scalar(nullptr); }

        bool start_object(std::size_t) { return start(true); }
        bool start_array(std::size_t) { return start(false); }

        bool key(json::string_t& k) {
            if (depth_ == 1 && root_object_)
                pending_ = (k == "METADATA") ? Root::Meta : (k == "STATIONS") ? Root::Stations : Root::Other;
            else if (depth_ == 3 && in_record_)
                field_ = (k == "ID") ? Field::Id : (k == "DOMES") ? Field::Domes : Field::None;
            return true;
        }

        bool end_object() {
            if (depth_ == 3 && in_record_) {
                cur_.end = offset();
                records.push_back(std::move(cur_));
                in_record_ = false;
            } else if (depth_ == 2 && in_meta_) {
                meta_end = offset();
                in_meta_ = false;
            }
            --depth_;
            return true;
        }

        bool end_array() {
            if (depth_ == 2 && in_stations_) in_stations_ = false;
            --depth_;
            return true;
        }

        bool parse_error(std::size_t, const std::string&, const nlohmann::detail::exception& ex) {
            failed = true;
            error = ex.what();
            return false;
        }

    private:
        enum class Root { None, Meta, Stations, Other };
        enum class Field { None, Id, Domes };

        std::size_t offset() const { return static_cast<std::size_t>(cursor_ - base_); }

        /// A value whose parent is the root object.
        void rootValue(bool object, bool array) {
            const Root r = pending_;
            pending_ = Root::None;
            if (r == Root::Meta) {
                meta_object = object;
                in_meta_ = object;
                if (object) meta_begin = offset() - 1;
            } else if (r == Root::Stations) {
                records.clear();
                stations_array = array;
                in_stations_ = array;
            }
        }

        /// A value whose parent is a record: ID and DOMES keep a string value, any other value reads as empty.
        void recordValue(const std::string* v) {
            if (field_ == Field::Id) cur_.id = v ? *v : std::string();
            else if (field_ == Field::Domes) cur_.domes = v ? *v : std::string();
            field_ = Field::None;
        }

        bool scalar(const std::string* v) {
            if (depth_ == 1 && root_object_) rootValue(false, false);
            else if (depth_ == 3 && in_record_) recordValue(v);
            return true;
        }

        bool start(bool object) {
            if (depth_ == 0) {
                root_object_ = object;
            } else if (depth_ == 1 && root_object_) {
                rootValue(object, !object);
            } else if (depth_ == 2 && in_stations_) {
                if (object) {
                    in_record_ = true;
                    cur_ = ScannedRecord{};
                    cur_.begin = offset() - 1;
                    field_ = Field::None;
                }
            } else if (depth_ == 3 && in_record_) {
                recordValue(nullptr);
            }
            ++depth_;
            return true;
        }

        const char* base_;
        const char* cursor_;
        int depth_{ 0 };
        bool root_object_{ false };
        Root pending_{ Root::None };
        bool in_meta_{ false };
        bool in_stations_{ false };
        bool in_record_{ false };
        Field field_{ Field::None };
        ScannedRecord cur_;
    };

    /**
     * The fast path of the scan: a strict tokenizer that reads a subset of JSON and drives SifScan with the events
     * nlohmann::json::sax_parse would send, in the same order, with the parser's cursor where SifScan reads it (one
     * past each '{' and '}', the only positions SifScan records).  The subset is chosen so that every text it accepts
     * is a text the nlohmann parser accepts with the same events:
     *  - the root value is an object, and nothing after it is read (the scan's parse is non-strict);
     *  - whitespace is space, tab, line feed and carriage return;
     *  - a string holds bytes 0x20 to 0x7F only, without a backslash: no escape, no control character and no byte
     *    of 0x80 or above (no UTF-8 is accepted, so none needs checking);
     *  - a number follows the JSON grammar, with at most 18 integer digits, at most 300 fraction digits and an
     *    exponent of at most three digits and at most 280, so its value is finite and an integer form cannot overflow:
     *    nlohmann sends an unsigned integer for a form without '-', '.' or exponent, a signed integer for such a form
     *    with '-', and a float otherwise, and so does this path (SifScan reads no number value: every number
     *    callback is the same scalar);
     *  - true, false and null; nesting at most 64 deep.
     * Anything else returns false at once, and the caller discards this path's work and runs the nlohmann pass on
     * the same text from its first byte (see scanText).  The real SIF files are inside the subset.
     */
    class FastSifTokenizer {
    public:
        FastSifTokenizer(const std::string& text, SifScan& scan)
            : p_(text.data()), end_(text.data() + text.size()), scan_(scan) {}

        /// Read the root object.  False: the text is outside the subset (the scan's state is then of no use).
        bool run() {
            skipWhitespace();
            return p_ != end_ && *p_ == '{' && value(0);
        }

    private:
        static constexpr int kMaxDepth = 64;

        void skipWhitespace() {
            while (p_ != end_ && (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t')) ++p_;
        }

        /// The parser's cursor as SifScan reads it at a '{' or '}' event: one past that character.
        void publishCursor() { *scan_.cursor() = p_; }

        bool value(int depth) {
            if (p_ == end_) return false;
            switch (*p_) {
            case '{': return object(depth);
            case '[': return array(depth);
            case '"': return string() && scan_.string(token_);
            case 't': return literal("true", 4) && scan_.boolean(true);
            case 'f': return literal("false", 5) && scan_.boolean(false);
            case 'n': return literal("null", 4) && scan_.null();
            default: return number();
            }
        }

        bool object(int depth) {
            if (depth >= kMaxDepth) return false;
            ++p_;   // '{'
            publishCursor();
            if (!scan_.start_object(static_cast<std::size_t>(-1))) return false;
            skipWhitespace();
            if (p_ != end_ && *p_ == '}') return closeObject();
            for (;;) {
                if (p_ == end_ || *p_ != '"' || !string() || !scan_.key(token_)) return false;
                skipWhitespace();
                if (p_ == end_ || *p_ != ':') return false;
                ++p_;
                skipWhitespace();
                if (!value(depth + 1)) return false;
                skipWhitespace();
                if (p_ == end_) return false;
                if (*p_ == '}') return closeObject();
                if (*p_ != ',') return false;
                ++p_;
                skipWhitespace();
            }
        }

        bool closeObject() {
            ++p_;   // '}'
            publishCursor();
            return scan_.end_object();
        }

        bool array(int depth) {
            if (depth >= kMaxDepth) return false;
            ++p_;   // '['
            if (!scan_.start_array(static_cast<std::size_t>(-1))) return false;
            skipWhitespace();
            if (p_ != end_ && *p_ == ']') {
                ++p_;
                return scan_.end_array();
            }
            for (;;) {
                if (!value(depth + 1)) return false;
                skipWhitespace();
                if (p_ == end_) return false;
                if (*p_ == ']') {
                    ++p_;
                    return scan_.end_array();
                }
                if (*p_ != ',') return false;
                ++p_;
                skipWhitespace();
            }
        }

        /// A string of bytes 0x20 to 0x7F without a backslash, into token_.
        bool string() {
            const char* const first = ++p_;   // after the opening quote
            while (p_ != end_) {
                const unsigned char c = static_cast<unsigned char>(*p_);
                if (c == '"') {
                    token_.assign(first, static_cast<std::size_t>(p_ - first));
                    ++p_;
                    return true;
                }
                if (c < 0x20 || c >= 0x80 || c == '\\') return false;
                ++p_;
            }
            return false;
        }

        bool literal(const char* word, std::size_t n) {
            if (static_cast<std::size_t>(end_ - p_) < n || std::memcmp(p_, word, n) != 0) return false;
            p_ += n;
            return true;
        }

        /// The digits at p_, at most @p max of them; false when there are none or more than @p max.
        bool digits(std::size_t max, std::size_t& n) {
            n = 0;
            while (p_ != end_ && *p_ >= '0' && *p_ <= '9') {
                if (++n > max) return false;
                ++p_;
            }
            return n > 0;
        }

        bool number() {
            const bool negative = (*p_ == '-');
            if (negative) ++p_;
            if (p_ == end_) return false;
            std::size_t n = 0;
            if (*p_ == '0') {
                ++p_;   // a leading zero stands alone; a digit after it ends the number (and fails the container)
            } else if (!digits(18, n)) {
                return false;
            }
            bool is_float = false;
            if (p_ != end_ && *p_ == '.') {
                ++p_;
                if (!digits(300, n)) return false;
                is_float = true;
            }
            if (p_ != end_ && (*p_ == 'e' || *p_ == 'E')) {
                ++p_;
                if (p_ != end_ && (*p_ == '+' || *p_ == '-')) ++p_;
                const char* const exponent = p_;
                if (!digits(3, n) || std::atoi(std::string(exponent, n).c_str()) > 280) return false;
                is_float = true;
            }
            // The event of the kind nlohmann sends; SifScan reads no number value.
            if (is_float) return scan_.number_float(0.0, empty_);
            if (negative) return scan_.number_integer(0);
            return scan_.number_unsigned(0);
        }

        const char* p_;
        const char* const end_;
        SifScan& scan_;
        std::string token_;         ///< The last key or string value read (reused).
        const std::string empty_;   ///< The number text a float event carries (SifScan does not read it).
    };

    /// Today's pass: the nlohmann parser over the whole text, non-strict as `f >> doc` is.
    void nlohmannPass(const std::string& t, SifScan& scan) {
        const char* const b = t.data();
        const CursorIterator first{ b, scan.cursor() };
        const CursorIterator last{ b + t.size(), scan.cursor() };
        nlohmann::json::sax_parse(first, last, &scan, nlohmann::json::input_format_t::json, /*strict=*/false);
    }

    /**
     * The scan of @p t: the fast path when the text is inside its subset, else today's nlohmann pass on a fresh scan
     * from the first byte (nothing of the fast path survives).  @p force_nlohmann skips the fast path (for the test
     * that compares the two); @p fast_taken, when given, says which path produced the scan.
     */
    SifScan scanEither(const std::string& t, bool force_nlohmann, bool* fast_taken) {
        if (!force_nlohmann) {
            SifScan fast(t.data());
            if (FastSifTokenizer(t, fast).run()) {
                if (fast_taken) *fast_taken = true;
                return fast;
            }
        }
        if (fast_taken) *fast_taken = false;
        SifScan scan(t.data());
        nlohmannPass(t, scan);
        return scan;
    }

    /// What the scan of one file's text found: everything load() reads, so that a repeated load needs no scan.
    struct ScannedFile {
        std::shared_ptr<const std::string> text;   ///< The file as read in text mode.
        bool failed{ false };                      ///< The syntax check failed.
        std::string error;                         ///< The parser's message.
        double meta_epoch{ 2020.0 };               ///< METADATA REFERENCE_EPOCH (2020.0 when absent).
        std::string meta_frame;                    ///< METADATA REFERENCE_FRAME (empty when absent).
        bool stations_array{ false };              ///< The last STATIONS value is an array.
        std::vector<ScannedRecord> records;        ///< Its object elements, in order.
    };

    /// The syntax check and record scan of a file's text, with the METADATA values its records take.
    /// @p force_nlohmann and @p fast_taken: see scanEither.
    std::shared_ptr<const ScannedFile> scanText(std::string text, bool force_nlohmann = false,
                                                bool* fast_taken = nullptr) {
        auto out = std::make_shared<ScannedFile>();
        auto kept = std::make_shared<const std::string>(std::move(text));
        const std::string& t = *kept;
        out->text = kept;
        SifScan scan = scanEither(t, force_nlohmann, fast_taken);
        const char* const b = t.data();
        out->failed = scan.failed;
        out->error = std::move(scan.error);
        if (out->failed) return out;
        if (scan.meta_object) {
            const nlohmann::json meta = nlohmann::json::parse(b + scan.meta_begin, b + scan.meta_end);
            out->meta_epoch = jnum(meta, "REFERENCE_EPOCH", 2020.0);
            out->meta_frame = jstr(meta, "REFERENCE_FRAME");
        }
        out->stations_array = scan.stations_array;
        out->records = std::move(scan.records);
        return out;
    }

    /**
     * The scan of @p text, the file at @p path as just read: the process's kept scan of that path when its text is
     * this text byte for byte, else a new scan, which is kept in its place.  The engine loads each SIF file once; the
     * unit tests load the same files many times, and a repeated scan of the NCN file is most of a load's time.
     */
    std::shared_ptr<const ScannedFile> keptScan(const std::filesystem::path& path, std::string text) {
        static std::mutex kept_mutex;
        static std::map<std::filesystem::path, std::shared_ptr<const ScannedFile>> kept;
        {
            std::lock_guard<std::mutex> lock(kept_mutex);
            const auto it = kept.find(path);
            if (it != kept.end() && *it->second->text == text) return it->second;
        }
        std::shared_ptr<const ScannedFile> scanned = scanText(std::move(text));
        std::lock_guard<std::mutex> lock(kept_mutex);
        kept[path] = scanned;
        return scanned;
    }

} // namespace

namespace sif_scan_probe {

    // Declared in products/StationInfoScanProbe.hpp (the seam of the suite StationInfoFastScan).
    std::string scanOutcome(const std::string& text, bool force_nlohmann, bool* fast_taken) {
        const std::shared_ptr<const ScannedFile> s = scanText(text, force_nlohmann, fast_taken);
        std::string o = fmt::format("failed {}\nerror {}\n", s->failed, s->error);
        if (s->failed) return o;
        // ScannedFile keeps the values parsed from the METADATA span, not the span, so the same path runs again
        // for it.
        const SifScan span = scanEither(text, force_nlohmann, nullptr);
        o += fmt::format("meta_span {} {} {}\n", span.meta_object, span.meta_begin, span.meta_end);
        o += fmt::format("meta_epoch {:a}\nmeta_frame {}\nstations_array {}\nrecords {}\n", s->meta_epoch,
                         s->meta_frame, s->stations_array, s->records.size());
        for (const ScannedRecord& r : s->records)
            o += fmt::format("{} {} [{}] [{}]\n", r.begin, r.end, r.id, r.domes);
        return o;
    }

} // namespace sif_scan_probe

StationInfoFile::StationInfoFile(LogManager& log_manager)
    : log_manager_(log_manager) {}

std::size_t StationInfoFile::load(const std::filesystem::path& sif_json) {
    auto log = log_manager_.getLogger("station_info");

    std::ifstream f(sif_json);
    if (!f.is_open()) {
        log->error("SIF: cannot open '{}'", sif_json.string());
        return 0;
    }
    // The whole file passes the syntax check, as the whole-document parse did; the records are only located.  A
    // text this process has scanned before (the same path, the same bytes) takes the kept scan.
    const std::shared_ptr<const ScannedFile> scan = keptScan(sif_json, readText(f));
    if (scan->failed) {
        log->error("SIF: JSON parse error in '{}': {}", sif_json.string(), scan->error);
        return 0;
    }
    if (!scan->stations_array) {
        log->error("SIF: '{}' has no STATIONS array", sif_json.string());
        return 0;
    }
    auto file = std::make_unique<LoadedFile>();
    file->text = scan->text;
    file->meta_epoch = scan->meta_epoch;
    file->meta_frame = scan->meta_frame;

    // Index every record now (the same keys, the same order, first wins); build each at its first lookup.
    const std::size_t file_index = files_.size();
    std::size_t added = 0;
    for (const ScannedRecord& r : scan->records) {
        if (r.id.empty()) continue;  // a station with no ID is unusable
        const std::size_t idx = stations_.size();
        const std::string id_u = upperTrim(r.id);
        const std::string dm   = upperTrim(r.domes);
        stations_.emplace_back();
        pending_.push_back(PendingRecord{ file_index, r.begin, r.end });
        if (!id_u.empty()) {
            by_id_.emplace(id_u, idx);
            if (id_u.size() >= 4) by_id4_.emplace(id_u.substr(0, 4), idx);  // first wins
        }
        if (!dm.empty()) by_domes_.emplace(dm, idx);
        ++added;
    }
    if (added > 0) files_.push_back(std::move(file));

    log->info("SIF: ingested {} stations from '{}'", added, sif_json.string());
    return added;
}

const StationInfo& StationInfoFile::record_(std::size_t idx) const {
    std::lock_guard<std::mutex> lock(build_mutex_);
    std::optional<StationInfo>& slot = stations_[idx];
    if (!slot) {
        const PendingRecord& p = pending_[idx];
        const LoadedFile& f = *files_[p.file];
        const nlohmann::json sj = nlohmann::json::parse(f.text->data() + p.begin, f.text->data() + p.end);
        StationInfo st;
        st.id = jstr(sj, "ID");
        fillStation(sj, f.meta_epoch, f.meta_frame, st);
        slot = std::move(st);
    }
    return *slot;
}

std::size_t StationInfoFile::loadWhole_(const std::filesystem::path& sif_json) {
    auto log = log_manager_.getLogger("station_info");

    std::ifstream f(sif_json);
    if (!f.is_open()) {
        log->error("SIF: cannot open '{}'", sif_json.string());
        return 0;
    }

    nlohmann::json doc;
    try {
        f >> doc;
    } catch (const std::exception& e) {
        log->error("SIF: JSON parse error in '{}': {}", sif_json.string(), e.what());
        return 0;
    }

    double meta_epoch = 2020.0;
    std::string meta_frame;
    if (auto mit = doc.find("METADATA"); mit != doc.end() && mit->is_object()) {
        meta_epoch = jnum(*mit, "REFERENCE_EPOCH", 2020.0);
        meta_frame = jstr(*mit, "REFERENCE_FRAME");
    }

    auto sit = doc.find("STATIONS");
    if (sit == doc.end() || !sit->is_array()) {
        log->error("SIF: '{}' has no STATIONS array", sif_json.string());
        return 0;
    }

    std::size_t added = 0;
    for (const auto& sj : *sit) {
        StationInfo st;
        st.id = jstr(sj, "ID");
        if (st.id.empty()) continue;  // a station with no ID is unusable
        fillStation(sj, meta_epoch, meta_frame, st);

        // --- Index and store ---
        const std::size_t idx = stations_.size();
        const std::string id_u = upperTrim(st.id);
        const std::string dm   = upperTrim(st.domes);
        stations_.emplace_back(std::move(st));
        pending_.push_back(PendingRecord{});   // built: nothing pending
        if (!id_u.empty()) {
            by_id_.emplace(id_u, idx);
            if (id_u.size() >= 4) by_id4_.emplace(id_u.substr(0, 4), idx);  // first wins
        }
        if (!dm.empty()) by_domes_.emplace(dm, idx);
        ++added;
    }

    log->info("SIF: ingested {} stations from '{}'", added, sif_json.string());
    return added;
}

namespace {

    /// A position the prefix guard can use: all finite and off the origin by more
    /// than 1e6 m (rejects the zero vector a missing RINEX APPROX header leaves).
    bool usableEcef(const Eigen::Vector3d& p) {
        return p.allFinite() && p.norm() > 1e6;
    }

    /// Reference position of a prefix candidate for the distance test:
    /// APPROXIMATE_COORDINATES, else the first non-DO_NOT_USE occupation's
    /// coordinates, else the first occupation's; the first usable one wins.
    /// Empty when none is usable.
    std::optional<Eigen::Vector3d> prefixReferencePosition(const StationInfo& s) {
        if (usableEcef(s.approximate_coordinates)) return s.approximate_coordinates;
        for (const auto& o : s.occupations) {
            if (o.do_not_use) continue;
            if (usableEcef(o.coordinates)) return o.coordinates;
            break;  // only the FIRST non-flagged occupation is consulted
        }
        if (!s.occupations.empty() && usableEcef(s.occupations.front().coordinates))
            return s.occupations.front().coordinates;
        return std::nullopt;
    }

} // namespace

const StationInfo* StationInfoFile::find(const std::string& station_key,
                                         const Eigen::Vector3d* approx_ecef,
                                         double max_prefix_distance_m) const {
    const std::string k = upperTrim(station_key);
    if (k.empty()) return nullptr;
    // Exact matches are authoritative: no position test.
    if (auto it = by_id_.find(k); it != by_id_.end()) return &record_(it->second);
    if (auto it = by_domes_.find(k); it != by_domes_.end()) return &record_(it->second);
    if (k.size() < 4) return nullptr;
    const auto it4 = by_id4_.find(k.substr(0, 4));
    if (it4 == by_id4_.end()) return nullptr;

    // A 4-char prefix match is only a candidate: a 9-char ID missing from the
    // registry can share its code with an unrelated station (GAMB00PYF vs
    // GAMB00USA, 7,688 km apart).  Confirm it by position when the caller has
    // one, else accept only a bare 4-char key.
    const StationInfo& cand = record_(it4->second);
    if (approx_ecef != nullptr && usableEcef(*approx_ecef)) {
        const std::optional<Eigen::Vector3d> ref = prefixReferencePosition(cand);
        if (!ref) {
            log_manager_.getLogger("station_info")->warn(
                "SIF: '{}' is not a station ID or DOMES; 4-char prefix candidate {} "
                "rejected (the candidate has no usable reference position to compare "
                "with the approximate position)", trimCopy(station_key), cand.id);
            return nullptr;
        }
        const double dist_m = (*ref - *approx_ecef).norm();
        if (dist_m <= max_prefix_distance_m) return &cand;
        log_manager_.getLogger("station_info")->warn(
            "SIF: '{}' is not a station ID or DOMES; 4-char prefix candidate {} "
            "rejected: {:.1f} m from the approximate position (limit {:.1f} m)",
            trimCopy(station_key), cand.id, dist_m, max_prefix_distance_m);
        return nullptr;
    }
    if (k.size() == 4) return &cand;  // a bare code carries no conflicting information
    log_manager_.getLogger("station_info")->warn(
        "SIF: '{}' is not a station ID or DOMES; 4-char prefix candidate {} rejected "
        "(no approximate position to confirm it; without one only a bare 4-char "
        "code is accepted)", trimCopy(station_key), cand.id);
    return nullptr;
}

} // namespace GnssProcessor
