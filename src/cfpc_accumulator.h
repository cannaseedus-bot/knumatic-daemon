#pragma once
#include <functional>
#include <string>
#include <vector>

// C++ mirror of kuhul.cfpc-question-fold.v1.
// Contract:         data/grammar/cfpc-question-fold.contracts.json
// Field vocabulary: data/grammar/cfpc-field-keys.contracts.json
// Requirements:     data/grammar/cfpc-question-fold-requirements.contracts.json
//
// A CFPCQuestionFoldAccumulator is opened at Pop (fold_id/pattern_id/subject
// bound), gap_state initialized at Wo, populated at Sek via MAP/FILTER/RANK/FOLD
// operators, validated by Ch'en (CF1–CF9), and emitted at Xul. It is a question
// proposal — semantic_authority and dispatch are always false.
//
// Activated fields (CFPCFieldActivation) are vocabulary-constrained (CF9).
// Wildcard bindings (CFPCWildcardBinding) are stored but not type-constrained in v1.

namespace khanary::kuhul {

// ─── Gap states (mirror gap_state_vocabulary, cfpc-questions.gml) ────────────

enum class CFPCGapState {
    IntentGap,            // initial; pattern_id/subject not yet bound
    QueryGap,             // pattern_id bound; subject not yet resolved
    KnowledgeGapNoKeys,   // subject resolved; no matching field keys found
    KnowledgeGapNoValues, // subject and keys resolved; no field values available
    Resolved,             // terminal; at least one verified candidate present
};

const char* cfpc_gap_state_name(CFPCGapState g);
bool        cfpc_gap_state_valid(CFPCGapState g);  // range check for cast-from-int paths

// ─── Sub-types ──────────────────────────────────────────────────────────────

// An instantiated question candidate produced by the Sek fold.
struct CFPCQuestionCandidate {
    std::string candidate_id;
    std::string instantiated;      // non-empty; the resolved question text
    std::string source_template;   // the template that produced this candidate
    float       rank_score = 0.0f;
    bool        filtered_out = false;
};

// ⟁KEY semantic field activation. field_key must be in FIELD_KEY_VOCAB (CF9).
struct CFPCFieldActivation {
    std::string field_key;   // e.g. "⟁NUCLEAR" — validated against vocabulary (CF9)
    float       weight = 1.0f;
};

// Open in v1: a named wildcard binding. No slot-type constraint.
struct CFPCWildcardBinding {
    std::string slot_name;   // e.g. "*TOPIC" — stored, not validated
    std::string value;
    std::string source_ref;
};

// ─── Error codes (mirrors check_order CF1–CF9) ───────────────────────────────

enum class CFPCError {
    None = 0,
    SchemaInvalid,                 // CF1
    MissingField,                  // CF2
    SemanticAuthorityUnauthorized, // CF3
    DispatchUnauthorized,          // CF4
    PatternIdInvalid,              // CF5
    GapStateInvalid,               // CF6
    CandidateTextEmpty,            // CF7
    NoCandidates,                  // CF8
    FieldKeyInvalid,               // CF9
};

const char* cfpc_error_name(CFPCError e);

// ─── Accumulator ─────────────────────────────────────────────────────────────

struct CFPCQuestionFoldAccumulator {
    // ── Identity
    std::string   schema     = "kuhul.cfpc-question-fold.v1";
    std::string   fold_id;
    std::string   pattern_id;  // must be in pattern_id_vocabulary (CF5)
    std::string   subject;     // captured concept from the pattern

    // ── Question fold state
    CFPCGapState  gap_state = CFPCGapState::IntentGap;

    // ── Generated candidates (populated during Sek MAP/FILTER/RANK/FOLD)
    std::vector<CFPCQuestionCandidate> candidates;

    // ── Open in v1 — stored but not vocabulary-constrained
    std::vector<CFPCFieldActivation>  activated_fields;
    std::vector<CFPCWildcardBinding>  wildcard_bindings;

    // ── Authority (must remain false)
    bool semantic_authority = false;
    bool dispatch           = false;

    // ── Mutation (Sek MAP / FILTER / RANK / FOLD operations)

    // Add a question candidate. Returns false (no-op) if candidate_id already
    // exists in candidates[].
    bool add_candidate(const CFPCQuestionCandidate& cand);

    // Mark a candidate as filtered out. Returns false if not found.
    bool filter_candidate(const std::string& candidate_id);

    // Apply a FOLD step — a function that mutates the accumulator.
    using FoldFn = std::function<void(CFPCQuestionFoldAccumulator&)>;
    void fold_step(FoldFn fn);

    // ── Queries
    std::size_t active_candidate_count() const;  // candidates where !filtered_out
    const CFPCQuestionCandidate* find_candidate(const std::string& candidate_id) const;

    // ── Validation (Ch'en check_order: CF1–CF9)
    // Returns CFPCError::None on success; returns the first failing check otherwise.
    CFPCError validate() const;
};

} // namespace khanary::kuhul
