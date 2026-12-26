#include "paragraph_accumulator.h"
#include <algorithm>

namespace khanary::kuhul {

// ─── Template slot vocabularies (mirror paragraph-requirements.contracts.json) ─

static const std::vector<std::string> SLOTS_EXPLAIN   = {"CLAIM", "CAUSE", "MECHANISM", "CONCLUSION"};
static const std::vector<std::string> SLOTS_COMPARE   = {"SUBJECT_A", "SUBJECT_B", "DIFFERENCES", "SYNTHESIS"};
static const std::vector<std::string> SLOTS_INSTRUCT  = {"GOAL", "PREREQUISITES", "STEPS", "VERIFICATION"};
static const std::vector<std::string> SLOTS_REASON    = {"PREMISE", "EVIDENCE", "INFERENCE", "CONCLUSION"};
static const std::vector<std::string> SLOTS_CONVERSE  = {"ACKNOWLEDGMENT", "ANSWER", "CONTEXT", "FOLLOWUP"};

static const char* const OUTPUT_FORMAT_VOCAB[] = {"prose", "json", "structured", nullptr};

static bool in_vocab(const char* const* vocab, const std::string& v) {
    for (; *vocab; ++vocab)
        if (v == *vocab) return true;
    return false;
}

// ─── Template helpers ────────────────────────────────────────────────────────

const char* paragraph_template_name(ParagraphTemplateType t) {
    switch (t) {
        case ParagraphTemplateType::Explain:  return "Explain";
        case ParagraphTemplateType::Compare:  return "Compare";
        case ParagraphTemplateType::Instruct: return "Instruct";
        case ParagraphTemplateType::Reason:   return "Reason";
        case ParagraphTemplateType::Converse: return "Converse";
    }
    return "Unknown";
}

bool paragraph_template_from_name(const std::string& s, ParagraphTemplateType& out) {
    if (s == "Explain")  { out = ParagraphTemplateType::Explain;  return true; }
    if (s == "Compare")  { out = ParagraphTemplateType::Compare;  return true; }
    if (s == "Instruct") { out = ParagraphTemplateType::Instruct; return true; }
    if (s == "Reason")   { out = ParagraphTemplateType::Reason;   return true; }
    if (s == "Converse") { out = ParagraphTemplateType::Converse; return true; }
    return false;
}

const std::vector<std::string>& paragraph_template_slots(ParagraphTemplateType t) {
    switch (t) {
        case ParagraphTemplateType::Explain:  return SLOTS_EXPLAIN;
        case ParagraphTemplateType::Compare:  return SLOTS_COMPARE;
        case ParagraphTemplateType::Instruct: return SLOTS_INSTRUCT;
        case ParagraphTemplateType::Reason:   return SLOTS_REASON;
        case ParagraphTemplateType::Converse: return SLOTS_CONVERSE;
    }
    return SLOTS_EXPLAIN;
}

// ─── Error naming ────────────────────────────────────────────────────────────

const char* paragraph_error_name(ParagraphError e) {
    switch (e) {
        case ParagraphError::None:                          return "None";
        case ParagraphError::SchemaInvalid:                 return "PG_SCHEMA_INVALID";
        case ParagraphError::MissingField:                  return "PG_MISSING_FIELD";
        case ParagraphError::SemanticAuthorityUnauthorized: return "PG_SEMANTIC_AUTHORITY_UNAUTHORIZED";
        case ParagraphError::DispatchUnauthorized:          return "PG_DISPATCH_UNAUTHORIZED";
        case ParagraphError::TemplateTypeInvalid:           return "PG_TEMPLATE_TYPE_INVALID";
        case ParagraphError::OutputFormatInvalid:           return "PG_OUTPUT_FORMAT_INVALID";
        case ParagraphError::GenerationInvalid:             return "PG_GENERATION_INVALID";
        case ParagraphError::EvidenceRefMissingBacking:     return "PG_EVIDENCE_REF_MISSING_BACKING";
        case ParagraphError::ResponseOrderClaimNotFound:    return "PG_RESPONSE_ORDER_CLAIM_NOT_FOUND";
        case ParagraphError::DependencyOrderViolated:       return "PG_DEPENDENCY_ORDER_VIOLATED";
    }
    return "UNKNOWN";
}

// ─── Construction ────────────────────────────────────────────────────────────

void ParagraphAccumulator::init_requirements() {
    unresolved_requirements = paragraph_template_slots(template_type);
}

// ─── Mutation ────────────────────────────────────────────────────────────────

bool ParagraphAccumulator::add_claim(const ParagraphClaim& claim) {
    if (has_claim_for_slot(claim.slot))
        return false;
    claims.push_back(claim);
    auto it = std::find(unresolved_requirements.begin(), unresolved_requirements.end(), claim.slot);
    if (it != unresolved_requirements.end())
        unresolved_requirements.erase(it);
    return true;
}

void ParagraphAccumulator::add_dependency(const ParagraphDependency& dep) {
    dependencies.push_back(dep);
}

void ParagraphAccumulator::add_sentence_candidate(const SentenceCandidate& candidate) {
    sentence_candidates.push_back(candidate);
}

void ParagraphAccumulator::add_evidence_ref(const ParagraphEvidenceRef& ref) {
    evidence_refs.push_back(ref);
}

void ParagraphAccumulator::push_response_order(const std::string& claim_id) {
    response_order.push_back(claim_id);
}

void ParagraphAccumulator::fold_step(FoldFn fn) {
    fn(*this);
}

// ─── Queries ─────────────────────────────────────────────────────────────────

bool ParagraphAccumulator::is_complete() const {
    return unresolved_requirements.empty();
}

bool ParagraphAccumulator::has_claim_for_slot(const std::string& slot) const {
    for (const auto& c : claims)
        if (c.slot == slot) return true;
    return false;
}

const ParagraphClaim* ParagraphAccumulator::find_claim(const std::string& claim_id) const {
    for (const auto& c : claims)
        if (c.claim_id == claim_id) return &c;
    return nullptr;
}

// ─── Validation (mirrors Python check_order: PG1–PG10) ──────────────────────

ParagraphError ParagraphAccumulator::validate() const {
    // PG1 — schema identity
    if (schema != "kuhul.paragraph-graph.v1")
        return ParagraphError::SchemaInvalid;

    // PG2 — required identity fields must be non-empty
    if (para_graph_id.empty() || intent.empty() || topic_key.empty())
        return ParagraphError::MissingField;

    // PG3 — semantic_authority must be explicitly false
    if (semantic_authority)
        return ParagraphError::SemanticAuthorityUnauthorized;

    // PG4 — dispatch must be explicitly false
    if (dispatch)
        return ParagraphError::DispatchUnauthorized;

    // PG5 — template_type must be in declared vocabulary
    // Cast-safety check: enum values 0–4 are the declared vocabulary.
    {
        const int t = static_cast<int>(template_type);
        if (t < 0 || t > 4)
            return ParagraphError::TemplateTypeInvalid;
    }

    // PG6 — output_format must be in declared vocabulary
    if (!in_vocab(OUTPUT_FORMAT_VOCAB, output_format))
        return ParagraphError::OutputFormatInvalid;

    // PG7 — generation_at_open must be non-negative
    if (generation_at_open < 0)
        return ParagraphError::GenerationInvalid;

    // PG8 — each evidence_ref must carry key_id (non-empty) OR jrom_seq (non-zero)
    for (const auto& ref : evidence_refs) {
        if (ref.key_id.empty() && ref.jrom_seq == 0)
            return ParagraphError::EvidenceRefMissingBacking;
    }

    // PG9 — each claim_id in response_order must exist in claims[]
    for (const auto& cid : response_order) {
        if (!find_claim(cid))
            return ParagraphError::ResponseOrderClaimNotFound;
    }

    // PG10 — dependency order: for each {from, to}, to must precede from in response_order
    if (!response_order.empty()) {
        auto index_of = [this](const std::string& cid) -> int {
            for (int i = 0; i < static_cast<int>(response_order.size()); ++i)
                if (response_order[static_cast<std::size_t>(i)] == cid) return i;
            return -1;
        };
        for (const auto& dep : dependencies) {
            const int from_idx = index_of(dep.from_claim_id);
            const int to_idx   = index_of(dep.to_claim_id);
            if (from_idx < 0 || to_idx < 0) continue;  // one side absent: vacuously satisfied
            if (to_idx >= from_idx)
                return ParagraphError::DependencyOrderViolated;
        }
    }

    return ParagraphError::None;
}

} // namespace khanary::kuhul
