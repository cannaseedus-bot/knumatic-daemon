#pragma once
#include <optional>
#include <string>

namespace khanary::io {

// Best-match result from the drivers/micronauts/semantic/ corpus.
struct SemanticDriverMatch {
    std::string id;        // driver file stem (e.g. "saturn-moon-totals")
    std::string response;  // the meta text to inject as LLM sys prompt
    float       score;     // overlap score [0,1]
};

// Scan `data_dir/drivers/micronauts/semantic/*.json` and return the driver
// whose subject/id/tags best overlap with `query` tokens.
// Returns std::nullopt when no file scores above `threshold`.
// Thread-safe; no caching — scans on every call.
std::optional<SemanticDriverMatch> find_best_semantic_meta(
    const std::string& query,
    const std::string& data_dir,
    float              threshold = 0.15f);

} // namespace khanary::io
