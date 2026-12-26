#include "cfpc_accumulator.h"
#include <algorithm>

namespace khanary::kuhul {

// ─── Pattern-id vocabulary (mirror pattern_id_vocabulary) ────────────────────

static const char* const PATTERN_ID_VOCAB[] = {
    "what-is", "why-does", "how-to", "how-does-affect", "how-does-relate",
    "what-is-the-difference", "explain", "tell-me-about", "how-many", nullptr,
};

static bool in_pattern_vocab(const std::string& v) {
    for (const char* const* p = PATTERN_ID_VOCAB; *p; ++p)
        if (v == *p) return true;
    return false;
}

// ─── Field-key vocabulary (mirror cfpc-field-keys.contracts.json) ────────────

static const char* const FIELD_KEY_VOCAB[] = {
    // domain keys (11)
    "⟁EDUCATION", "⟁TEACHER",  "⟁STUDENT",  "⟁EVENTS",   "⟁COUNTRY",
    "⟁TECHNOLOGY","⟁ENERGY",   "⟁WASTE",    "⟁NUCLEAR",  "⟁DANGER",  "⟁WARNING",
    // reasoning keys (8)
    "⟁CAUSE",     "⟁EFFECT",   "⟁EVIDENCE", "⟁COMPARISON","⟁SOLUTION",
    "⟁HISTORY",   "⟁FUTURE",   "⟁RISK",
    nullptr,
};

static bool in_field_key_vocab(const std::string& v) {
    for (const char* const* p = FIELD_KEY_VOCAB; *p; ++p)
        if (v == *p) return true;
    return false;
}

// ─── Gap state helpers ────────────────────────────────────────────────────────

const char* cfpc_gap_state_name(CFPCGapState g) {
    switch (g) {
        case CFPCGapState::IntentGap:            return "IntentGap";
        case CFPCGapState::QueryGap:             return "QueryGap";
        case CFPCGapState::KnowledgeGapNoKeys:   return "KnowledgeGapNoKeys";
        case CFPCGapState::KnowledgeGapNoValues: return "KnowledgeGapNoValues";
        case CFPCGapState::Resolved:             return "Resolved";
    }
    return "Unknown";
}

bool cfpc_gap_state_valid(CFPCGapState g) {
    const int v = static_cast<int>(g);
    return v >= 0 && v <= 4;
}

// ─── Error naming ────────────────────────────────────────────────────────────

const char* cfpc_error_name(CFPCError e) {
    switch (e) {
        case CFPCError::None:                          return "None";
        case CFPCError::SchemaInvalid:                 return "CF_SCHEMA_INVALID";
        case CFPCError::MissingField:                  return "CF_MISSING_FIELD";
        case CFPCError::SemanticAuthorityUnauthorized: return "CF_SEMANTIC_AUTHORITY_UNAUTHORIZED";
        case CFPCError::DispatchUnauthorized:          return "CF_DISPATCH_UNAUTHORIZED";
        case CFPCError::PatternIdInvalid:              return "CF_PATTERN_ID_INVALID";
        case CFPCError::GapStateInvalid:               return "CF_GAP_STATE_INVALID";
        case CFPCError::CandidateTextEmpty:            return "CF_CANDIDATE_TEXT_EMPTY";
        case CFPCError::NoCandidates:                  return "CF_NO_CANDIDATES";
        case CFPCError::FieldKeyInvalid:               return "CF_FIELD_KEY_INVALID";
    }
    return "UNKNOWN";
}

// ─── Mutation ────────────────────────────────────────────────────────────────

bool CFPCQuestionFoldAccumulator::add_candidate(const CFPCQuestionCandidate& cand) {
    if (find_candidate(cand.candidate_id))
        return false;
    candidates.push_back(cand);
    return true;
}

bool CFPCQuestionFoldAccumulator::filter_candidate(const std::string& candidate_id) {
    for (auto& c : candidates) {
        if (c.candidate_id == candidate_id) {
            c.filtered_out = true;
            return true;
        }
    }
    return false;
}

void CFPCQuestionFoldAccumulator::fold_step(FoldFn fn) {
    fn(*this);
}

// ─── Queries ─────────────────────────────────────────────────────────────────

std::size_t CFPCQuestionFoldAccumulator::active_candidate_count() const {
    std::size_t n = 0;
    for (const auto& c : candidates)
        if (!c.filtered_out) ++n;
    return n;
}

const CFPCQuestionCandidate*
CFPCQuestionFoldAccumulator::find_candidate(const std::string& candidate_id) const {
    for (const auto& c : candidates)
        if (c.candidate_id == candidate_id) return &c;
    return nullptr;
}

// ─── Validation (mirrors Python check_order: CF1–CF9) ────────────────────────

CFPCError CFPCQuestionFoldAccumulator::validate() const {
    // CF1 — schema identity
    if (schema != "kuhul.cfpc-question-fold.v1")
        return CFPCError::SchemaInvalid;

    // CF2 — required identity fields must be non-empty
    if (fold_id.empty() || pattern_id.empty() || subject.empty())
        return CFPCError::MissingField;

    // CF3 — semantic_authority must be false
    if (semantic_authority)
        return CFPCError::SemanticAuthorityUnauthorized;

    // CF4 — dispatch must be false
    if (dispatch)
        return CFPCError::DispatchUnauthorized;

    // CF5 — pattern_id must be in declared vocabulary
    if (!in_pattern_vocab(pattern_id))
        return CFPCError::PatternIdInvalid;

    // CF6 — gap_state must be in declared vocabulary
    if (!cfpc_gap_state_valid(gap_state))
        return CFPCError::GapStateInvalid;

    // CF7 — every candidate must have non-empty instantiated text
    for (const auto& cand : candidates) {
        if (cand.instantiated.empty())
            return CFPCError::CandidateTextEmpty;
    }

    // CF8 — candidates must be non-empty
    if (candidates.empty())
        return CFPCError::NoCandidates;

    // CF9 — if activated_fields is non-empty, all field_keys must be in vocabulary
    for (const auto& f : activated_fields) {
        if (!in_field_key_vocab(f.field_key))
            return CFPCError::FieldKeyInvalid;
    }

    return CFPCError::None;
}

} // namespace khanary::kuhul
