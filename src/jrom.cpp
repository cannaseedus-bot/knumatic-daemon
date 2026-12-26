#include "jrom.h"
#include "json.h"
#include "sha256.h"
#include <ctime>
#include <fstream>
#include <iostream>
#include <filesystem>
#include <unordered_set>

namespace khanary::io {

namespace fs = std::filesystem;
namespace u = ::khanary::util;

JROM::JROM() {}

JROM::JROM(const std::string& path) { open(path); }

bool JROM::open(const std::string& path) {
    path_ = path;
    fs::path p(path);
    if (p.has_parent_path())
        fs::create_directories(p.parent_path());

    // Genesis marker — overwritten below if the file has prior entries
    prev_hash_ = "sha256:" + std::string(64, '0');

    {
        std::ifstream f(path);
        if (f) {
            std::string line;
            std::string last_line;
            while (std::getline(f, line)) {
                ++seq_;
                if (!line.empty()) last_line = line;
            }
            if (!last_line.empty())
                prev_hash_ = "sha256:" + u::sha256_hex(last_line);
        }
    }

    // Unique per session: hash of path + monotonic timestamp (truncated)
    const auto now = static_cast<long long>(std::time(nullptr));
    run_id_ = u::sha256_hex(path + ":" + std::to_string(now)).substr(0, 16);

    out_.open(path, std::ios::app);
    return out_.is_open();
}

void JROM::close() {
    out_.close();
}

bool JROM::is_valid_epistemic_type(const std::string& value) {
    static const std::unordered_set<std::string> kAllowed = {
        "observation",
        "preference",
        "plan",
        "generated_output",
        "verified_fact",
        "failed_retrieval",
        "capability_metric",
        "execution_trace",
    };
    return kAllowed.count(value) != 0;
}

uint64_t JROM::log(const std::string& event_type, const std::string& payload_json) {
    return log(event_type, payload_json, "");
}

uint64_t JROM::log(const std::string& event_type,
                   const std::string& payload_json,
                   const std::string& epistemic_type) {
    std::lock_guard lk(mtx_);

    // Write contract (GAP-064/T3.5): validate the payload as a JSON object
    // with the shared parser BEFORE any append. Invalid or non-object
    // payloads are refused: no seq is consumed, no bytes are written, and
    // the stream stays parseable. Callers that log user-derived text must
    // build payloads with the JSON utilities — a refused write (return 0)
    // means the payload was not valid JSON, not that the journal dropped it.
    u::JsonPtr payload;
    {
        std::string payload_err;
        try {
            payload = u::parse(payload_json);
        } catch (const std::exception& e) {
            payload_err = e.what();
        }
        if (!payload || !payload->is_object()) {
            ++rejected_;
            last_error_ = payload_err.empty()
                ? "payload is not a JSON object"
                : payload_err;
            std::cerr << "[jrom] write refused (type='" << event_type << "'): "
                      << last_error_ << "\n";
            return 0;
        }
    }

    const uint64_t s = ++seq_;
    const std::string safe_epistemic_type =
        (epistemic_type.empty()
            ? std::string()
            : (is_valid_epistemic_type(epistemic_type)
                  ? epistemic_type
                  : std::string("generated_output")));

    // Compute payload_hash from the re-serialized payload (what will be stored).
    const std::string payload_str = u::stringify(*payload);
    const std::string payload_hash = "sha256:" + u::sha256_hex(payload_str);

    // {"schema_version":"1","run_id":"...","seq":N,"type":"...",
    //  "epistemic_type":"...","payload_hash":"sha256:...","prev_hash":"sha256:...","payload":{...}}
    // Chain fields enable verify_chain() to detect any out-of-order or
    // tampered lines without re-executing replay.
    u::JsonObject row;
    row["schema_version"] = u::json_string("1");
    row["run_id"]         = u::json_string(run_id_);
    row["seq"]            = u::json_number(static_cast<double>(s));
    row["type"]           = u::json_string(event_type);
    if (!safe_epistemic_type.empty())
        row["epistemic_type"] = u::json_string(safe_epistemic_type);
    row["payload_hash"]   = u::json_string(payload_hash);
    row["prev_hash"]      = u::json_string(prev_hash_);
    row["payload"]        = payload;
    if (out_.is_open()) {
        const std::string entry = u::stringify(u::json_object(std::move(row)));
        prev_hash_ = "sha256:" + u::sha256_hex(entry);
        out_ << entry << '\n';
        out_.flush();
    }
    return s;
}

uint64_t JROM::rejected_writes() const {
    std::lock_guard lk(mtx_);
    return rejected_;
}

std::string JROM::last_write_error() const {
    std::lock_guard lk(mtx_);
    return last_error_;
}

uint64_t JROM::malformed_lines() const {
    std::lock_guard lk(mtx_);
    return malformed_;
}

void JROM::replay(uint64_t from_seq,
                  std::function<void(const JROMEvent&)> cb) const
{
    if (path_.empty()) return;
    {
        std::lock_guard lk(mtx_);
        malformed_ = 0;
    }
    std::ifstream f(path_);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;

        // Replay contract (GAP-065/NG-J2): parse the WHOLE line as JSON with
        // the shared parser. A malformed or foreign line is skipped and
        // counted — never thrown — so a corrupted or tampered journal cannot
        // crash startup replay. Substring extraction is gone (it could be
        // spoofed with an escaping-sensitive payload and it threw on garbage).
        u::JsonPtr row;
        try {
            row = u::parse(line);
        } catch (const std::exception&) {
            row.reset();
        }
        if (!row || !row->is_object()) {
            std::lock_guard lk(mtx_);
            ++malformed_;
            continue;
        }

        const auto seq_value = row->get_number("seq");
        if (!seq_value) {
            std::lock_guard lk(mtx_);
            ++malformed_;
            continue;
        }
        const auto s = static_cast<uint64_t>(*seq_value);
        if (s < from_seq) continue;

        const auto type_val       = row->get_string("type");
        const auto epistemic_val  = row->get_string("epistemic_type");
        const u::JsonValue* payload_val = row->get("payload");

        cb({type_val.value_or(""),
            epistemic_val.value_or(""),
            payload_val ? u::stringify(*payload_val) : "",
            s});
    }
}

std::vector<JROMEvent> JROM::read_all() const {
    std::vector<JROMEvent> out;
    replay(0, [&](const JROMEvent& e){ out.push_back(e); });
    return out;
}

uint64_t JROM::last_seq() const {
    std::lock_guard lk(mtx_);
    return seq_;
}

bool JROM::is_open() const {
    return out_.is_open();
}

bool JROM::verify_chain() const {
    if (path_.empty()) return true; // no file, trivially valid
    std::ifstream f(path_);
    if (!f) return false;
    std::string expected_prev = "sha256:" + std::string(64, '0');
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        u::JsonPtr row;
        try { row = u::parse(line); } catch (...) {}
        if (!row || !row->is_object()) return false;
        const auto stored_prev = row->get_string("prev_hash");
        if (!stored_prev || *stored_prev != expected_prev) return false;
        expected_prev = "sha256:" + u::sha256_hex(line);
    }
    return true;
}

} // namespace khanary::io
