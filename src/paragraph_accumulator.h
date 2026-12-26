#pragma once
#include <functional>
#include <string>
#include <vector>
#include <cstdint>
#include <cstddef>

// C++ mirror of kuhul.paragraph-graph.v1.
// Contract: data/grammar/paragraph-graph.contracts.json
// Slot vocabulary: data/grammar/paragraph-requirements.contracts.json (key-grammar-kit)
//
// A ParagraphAccumulator is opened at Pop, intent-bound at Wo, populated at
// Sek via MAP/FOLD, and verified by Ch'en before Xul emits the composed
// response. It is a composition proposal — semantic_authority and dispatch are
// always false. Only Ch'en's verify_paragraph_completeness may clear
// unresolved_requirements.

namespace khanary::kuhul {

// ─── Template types (mirror template_type_vocabulary) ─────────────────────

enum class ParagraphTemplateType {
    Explain,    // CLAIM → CAUSE → MECHANISM → CONCLUSION
    Compare,    // SUBJECT_A → SUBJECT_B → DIFFERENCES → SYNTHESIS
    Instruct,   // GOAL → PREREQUISITES → STEPS → VERIFICATION
    Reason,     // PREMISE → EVIDENCE → INFERENCE → CONCLUSION
    Converse,   // ACKNOWLEDGMENT → ANSWER → CONTEXT → FOLLOWUP
};

const char*                      paragraph_template_name(ParagraphTemplateType t);
bool                             paragraph_template_from_name(const std::string& s,
                                                               ParagraphTemplateType& out);
const std::vector<std::string>&  paragraph_template_slots(ParagraphTemplateType t);

// ─── Sub-types ──────────────────────────────────────────────────────────────

// A resolved semantic claim. `content` is meaning, not prose.
// At least one of backing_key_id (non-empty) or jrom_seq (non-zero) is required
// for the claim to pass the backing check at Ch'en.
struct ParagraphClaim {
    std::string claim_id;
    std::string slot;             // must be in the template's slot vocabulary
    std::string content;
    std::string backing_key_id;   // key grammar key reference (may be empty)
    uint64_t    jrom_seq = 0;     // JROM evidence link (0 = no link)
};

// Directed dependency edge: `from_claim_id` depends on `to_claim_id`.
// to_claim_id must appear before from_claim_id in response_order.
struct ParagraphDependency {
    std::string from_claim_id;
    std::string to_claim_id;
};

// One possible prose/structured realization of a claim. Multiple candidates
// for the same claim are permitted; the realizer lane picks one.
struct SentenceCandidate {
    std::string candidate_id;
    std::string claim_id;      // which ParagraphClaim this realizes
    std::string text;
    std::string source;        // "key_grammar" | "srai" | "model_unverified"
    std::string source_ref;    // key_id, srai target, or model descriptor
};

// Key grammar / JROM evidence pointer.
// PG8: at least one of key_id (non-empty) or jrom_seq (non-zero) must be set.
struct ParagraphEvidenceRef {
    std::string key_id;
    uint64_t    jrom_seq = 0;
};

// ─── Error codes (mirrors check_order PG1–PG10) ─────────────────────────────

enum class ParagraphError {
    None = 0,
    SchemaInvalid,                 // PG1
    MissingField,                  // PG2
    SemanticAuthorityUnauthorized, // PG3
    DispatchUnauthorized,          // PG4
    TemplateTypeInvalid,           // PG5
    OutputFormatInvalid,           // PG6
    GenerationInvalid,             // PG7
    EvidenceRefMissingBacking,     // PG8
    ResponseOrderClaimNotFound,    // PG9
    DependencyOrderViolated,       // PG10
};

const char* paragraph_error_name(ParagraphError e);

// ─── Accumulator ─────────────────────────────────────────────────────────────

struct ParagraphAccumulator {
    // ── Identity
    std::string           schema         = "kuhul.paragraph-graph.v1";
    std::string           para_graph_id;
    ParagraphTemplateType template_type  = ParagraphTemplateType::Explain;
    std::string           intent;         // set at Wo phase
    std::string           topic_key;      // key grammar reference for the topic

    // ── Semantic content (populated during Sek MAP/FOLD)
    std::vector<ParagraphClaim>       claims;
    std::vector<ParagraphDependency>  dependencies;
    std::vector<SentenceCandidate>    sentence_candidates;
    std::vector<ParagraphEvidenceRef> evidence_refs;

    // ── Requirement tracking
    std::vector<std::string> unresolved_requirements;  // slot names not yet claimed
    std::vector<std::string> response_order;           // ordered claim IDs for assembly

    // ── Output
    std::string output_format = "prose";  // "prose" | "json" | "structured"

    // ── Authority (must remain false — do not set from outside)
    bool semantic_authority = false;
    bool dispatch           = false;

    // ── Provenance
    int generation_at_open = 0;    // M_tau generation when accumulator was opened

    // ── Construction
    // Populate unresolved_requirements from the template's slot vocabulary.
    // Call once after setting template_type. Must be called before add_claim.
    void init_requirements();

    // ── Mutation (Sek MAP / FOLD operations)

    // Add a resolved claim. If claim.slot is in unresolved_requirements, removes it.
    // Returns false (no-op) if a claim for the same slot already exists.
    bool add_claim(const ParagraphClaim& claim);

    // Register an explicit dependency edge between two claim IDs.
    void add_dependency(const ParagraphDependency& dep);

    // Register a sentence candidate for a given claim.
    void add_sentence_candidate(const SentenceCandidate& candidate);

    // Add a key grammar / JROM evidence pointer.
    void add_evidence_ref(const ParagraphEvidenceRef& ref);

    // Append a claim ID to the response order.
    void push_response_order(const std::string& claim_id);

    // Apply a FOLD step — a function that mutates the accumulator.
    using FoldFn = std::function<void(ParagraphAccumulator&)>;
    void fold_step(FoldFn fn);

    // ── Queries
    bool is_complete() const;  // unresolved_requirements is empty
    bool has_claim_for_slot(const std::string& slot) const;
    const ParagraphClaim* find_claim(const std::string& claim_id) const;

    // ── Validation (Ch'en check_order: PG1–PG10)
    // Returns None on success; returns the first failing check otherwise.
    // Check order mirrors the Python conformance checker (paragraph-graph.contracts.json).
    ParagraphError validate() const;
};

} // namespace khanary::kuhul
