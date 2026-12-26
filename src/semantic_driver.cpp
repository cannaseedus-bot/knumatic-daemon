#include "semantic_driver.h"
#include "json.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <unordered_set>
#include <vector>

namespace khanary::io {

namespace fs = std::filesystem;

namespace {

// Stop-words to exclude from overlap scoring.
static const std::unordered_set<std::string>& stop_words() {
    static const std::unordered_set<std::string> kStop = {
        "a","an","the","this","that","is","are","was","were","be","been","being",
        "have","has","had","do","does","did","can","could","may","might","will",
        "would","shall","should","i","me","you","he","she","it","we","they",
        "my","your","his","her","its","our","their","in","on","at","by","for",
        "from","to","of","with","and","or","but","not","no","yes","what","how",
        "why","when","where","who","which","about","into","than","then","so",
        "more","some","any","all","one","two","three","also","as","if","too",
        "very","just","even","such","each","both","only","now","here","there",
        "up","down","out","off","new","old","big","small","good","bad","get",
        "like","know","think","make","go","see","come","tell","give","take",
        "want","use","find","look","need","feel","try","ask","say",
    };
    return kStop;
}

static std::vector<std::string> tokenize(const std::string& text) {
    std::vector<std::string> out;
    std::string tok;
    for (unsigned char c : text) {
        if (std::isalnum(c)) {
            tok += static_cast<char>(std::tolower(c));
        } else {
            if (!tok.empty()) {
                if (!stop_words().count(tok) && tok.size() >= 3)
                    out.push_back(tok);
                tok.clear();
            }
        }
    }
    if (!tok.empty() && !stop_words().count(tok) && tok.size() >= 3)
        out.push_back(tok);
    return out;
}

static std::string collect_match_text(const util::JsonValue& root) {
    std::string out;
    auto append = [&](const std::string& v) { out += ' '; out += v; };

    if (auto v = root.get_string("id"))         append(*v);
    if (auto v = root.get_string("subject"))    append(*v);
    if (auto v = root.get_string("capability")) append(*v);

    if (const auto* rel = root.get("related"); rel && rel->is_array())
        for (const auto& r : rel->as_array())
            if (r && r->is_string()) append(r->as_string());

    if (const auto* tags = root.get("tags"); tags && tags->is_object()) {
        for (const auto& [k, v] : tags->as_object())
            if (v && v->is_string()) append(v->as_string());
    }

    // Include first 120 chars of response — adds topic-words without too much noise
    if (auto v = root.get_string("response"))
        append(v->size() > 120 ? v->substr(0, 120) : *v);

    return out;
}

} // namespace

std::optional<SemanticDriverMatch> find_best_semantic_meta(
    const std::string& query,
    const std::string& data_dir,
    float              threshold)
{
    const fs::path drivers_dir =
        fs::path(data_dir) / "drivers" / "micronauts" / "semantic";
    if (!fs::exists(drivers_dir)) return std::nullopt;

    const auto query_tokens = tokenize(query);
    if (query_tokens.empty()) return std::nullopt;

    const std::unordered_set<std::string> query_set(query_tokens.begin(), query_tokens.end());

    SemanticDriverMatch best;
    float best_score = threshold;

    for (const auto& entry : fs::directory_iterator(drivers_dir)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".json") continue;

        std::ifstream f(entry.path());
        if (!f) continue;
        std::ostringstream ss; ss << f.rdbuf();

        util::JsonPtr root;
        try { root = util::parse(ss.str()); } catch (...) { continue; }
        if (!root || !root->is_object()) continue;

        const std::string match_text = collect_match_text(*root);
        const auto driver_tokens = tokenize(match_text);
        const std::unordered_set<std::string> driver_set(driver_tokens.begin(), driver_tokens.end());

        float hits = 0.0f;
        for (const auto& qt : query_set)
            if (driver_set.count(qt)) hits += 1.0f;

        const float score = hits / static_cast<float>(query_set.size());
        if (score <= best_score) continue;

        auto resp = root->get_string("response");
        if (!resp || resp->empty()) continue;

        best_score   = score;
        best.id       = entry.path().stem().string();
        best.response = *resp;
        best.score    = score;
    }

    if (best.response.empty()) return std::nullopt;
    return best;
}

} // namespace khanary::io
