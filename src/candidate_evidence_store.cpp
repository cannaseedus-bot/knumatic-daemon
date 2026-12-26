#include "candidate_evidence_store.h"
#include "json.h"
#include <chrono>
#include <iomanip>
#include <sstream>

namespace khanary::kuhul {

// --- Contract vocabulary (mirrors mx2lm-candidate-evidence.contracts.json) ---

static const char* const SOURCE_CONTRACT_VOCAB[] = {
    "metric.fold-delta.v1",
    "mx2lm.gram-proposal.v1",
    nullptr
};

static const char* const PHASE_VOCAB[] = {
    "Pop", "Wo", "Yax", "Sek", "Chen", "Xul", nullptr
};

static const char* const EXPIRY_POLICY_VOCAB[] = {
    "session", "bounded_count", "ttl_days", "permanent", nullptr
};

static bool in_vocab(const char* const* vocab, const std::string& v) {
    for (; *vocab; ++vocab)
        if (v == *vocab) return true;
    return false;
}

// --- Error naming ---

const char* candidate_evidence_error_name(CandidateEvidenceError e) {
    switch (e) {
        case CandidateEvidenceError::None:
            return "None";
        case CandidateEvidenceError::SchemaInvalid:
            return "EVIDENCE_SCHEMA_INVALID";
        case CandidateEvidenceError::MissingField:
            return "EVIDENCE_MISSING_FIELD";
        case CandidateEvidenceError::SemanticAuthorityUnauthorized:
            return "EVIDENCE_SEMANTIC_AUTHORITY_UNAUTHORIZED";
        case CandidateEvidenceError::DispatchUnauthorized:
            return "EVIDENCE_DISPATCH_UNAUTHORIZED";
        case CandidateEvidenceError::SourceContractInvalid:
            return "EVIDENCE_SOURCE_CONTRACT_INVALID";
        case CandidateEvidenceError::RejectedPhaseInvalid:
            return "EVIDENCE_REJECTED_PHASE_INVALID";
        case CandidateEvidenceError::GenerationInvalid:
            return "EVIDENCE_GENERATION_INVALID";
        case CandidateEvidenceError::ExpiryPolicyInvalid:
            return "EVIDENCE_EXPIRY_POLICY_INVALID";
        case CandidateEvidenceError::SnapshotGramOrderInvalid:
            return "EVIDENCE_SNAPSHOT_GRAM_ORDER_INVALID";
        case CandidateEvidenceError::JROMWriteFailed:
            return "JROM_WRITE_FAILED";
    }
    return "UNKNOWN";
}

// --- Validation (mirrors Python check_order: FE1-FE10) ---
// FE9 (evidence_snapshot must be an array) is not needed in C++ — the field
// is always a std::vector, so the type constraint is structural.

CandidateEvidenceError validate_candidate_evidence(const CandidateEvidenceRecord& r) {
    // FE1 — schema identity
    if (r.schema != "mx2lm.candidate-evidence.v1")
        return CandidateEvidenceError::SchemaInvalid;

    // FE2 — required string fields must be non-empty
    if (r.entry_id.empty() || r.source_proposal_id.empty() ||
        r.source_contract.empty() || r.rejected_at_phase.empty() ||
        r.rejection_reason.empty() || r.expiry_policy.empty())
        return CandidateEvidenceError::MissingField;

    // FE3 — semantic_authority must be explicitly false
    if (r.semantic_authority)
        return CandidateEvidenceError::SemanticAuthorityUnauthorized;

    // FE4 — dispatch must be explicitly false
    if (r.dispatch)
        return CandidateEvidenceError::DispatchUnauthorized;

    // FE5 — source_contract must be in declared vocabulary
    if (!in_vocab(SOURCE_CONTRACT_VOCAB, r.source_contract))
        return CandidateEvidenceError::SourceContractInvalid;

    // FE6 — rejected_at_phase must be in K'UHUL phase vocabulary
    if (!in_vocab(PHASE_VOCAB, r.rejected_at_phase))
        return CandidateEvidenceError::RejectedPhaseInvalid;

    // FE7 — generation_at_rejection must be non-negative
    if (r.generation_at_rejection < 0)
        return CandidateEvidenceError::GenerationInvalid;

    // FE8 — expiry_policy must be in declared vocabulary
    if (!in_vocab(EXPIRY_POLICY_VOCAB, r.expiry_policy))
        return CandidateEvidenceError::ExpiryPolicyInvalid;

    // FE10 — each snapshot entry gram_order must be in {1, 2, 3}
    for (const auto& e : r.evidence_snapshot) {
        if (e.gram_order < 1 || e.gram_order > 3)
            return CandidateEvidenceError::SnapshotGramOrderInvalid;
    }

    return CandidateEvidenceError::None;
}

// --- JSON serialization (uses khanary::util JSON for JROM write-contract compliance) ---

static util::JsonPtr snapshot_entry_to_json(const EvidenceSnapshotEntry& e) {
    util::JsonObject obj;
    obj["key_id"]     = util::json_string(e.key_id);
    obj["direction"]  = util::json_string(e.direction);
    obj["fold_depth"] = util::json_number(static_cast<double>(e.fold_depth));
    obj["gram_order"] = util::json_number(static_cast<double>(e.gram_order));
    obj["gram"]       = util::json_string(e.gram);
    obj["score"]      = util::json_number(e.score);
    return util::json_object(std::move(obj));
}

static std::string record_to_json_payload(const CandidateEvidenceRecord& r) {
    util::JsonArray snapshot;
    snapshot.reserve(r.evidence_snapshot.size());
    for (const auto& e : r.evidence_snapshot)
        snapshot.push_back(snapshot_entry_to_json(e));

    util::JsonObject obj;
    obj["schema"]                  = util::json_string(r.schema);
    obj["entry_id"]                = util::json_string(r.entry_id);
    obj["source_proposal_id"]      = util::json_string(r.source_proposal_id);
    obj["source_contract"]         = util::json_string(r.source_contract);
    obj["rejected_at_phase"]       = util::json_string(r.rejected_at_phase);
    obj["rejection_reason"]        = util::json_string(r.rejection_reason);
    obj["evidence_snapshot"]       = util::json_array(std::move(snapshot));
    obj["generation_at_rejection"] = util::json_number(
                                        static_cast<double>(r.generation_at_rejection));
    obj["expiry_policy"]           = util::json_string(r.expiry_policy);
    obj["semantic_authority"]      = util::json_bool(r.semantic_authority);
    obj["dispatch"]                = util::json_bool(r.dispatch);

    return util::stringify(util::json_object(std::move(obj)));
}

static std::string iso8601_now() {
    auto now = std::chrono::system_clock::now();
    auto t   = std::chrono::system_clock::to_time_t(now);
    std::ostringstream ss;
    ss << std::put_time(std::gmtime(&t), "%Y-%m-%dT%H:%M:%SZ");
    return ss.str();
}

// --- Store ---

CandidateEvidenceStore::CandidateEvidenceStore(khanary::io::JROM& jrom,
                                               std::size_t capacity,
                                               GraphFn  graph_fn,
                                               BridgeFn bridge_fn)
    : jrom_(jrom)
    , capacity_(capacity)
    , graph_fn_(std::move(graph_fn))
    , bridge_fn_(std::move(bridge_fn))
{}

uint64_t CandidateEvidenceStore::store(const CandidateEvidenceRecord& record,
                                        CandidateEvidenceError& err_out) {
    err_out = validate_candidate_evidence(record);
    if (err_out != CandidateEvidenceError::None)
        return 0;

    const std::string payload = record_to_json_payload(record);
    const uint64_t seq = jrom_.log("candidate_evidence_stored", payload, "observation");
    if (seq == 0) {
        err_out = CandidateEvidenceError::JROMWriteFailed;
        return 0;
    }

    if (ring_.size() >= capacity_)
        ring_.pop_front();

    ring_.push_back({ record, seq, iso8601_now() });
    return seq;
}

CorroborationResult CandidateEvidenceStore::corroborate(const std::vector<float>& query,
                                                         const std::string& root,
                                                         std::size_t top_k) const {
    if (!bridge_fn_)
        return {};

    CorroborationResult result;
    result.retrieval_json = bridge_fn_(root, query, top_k);
    result.found = !result.retrieval_json.empty();

    if (result.found && graph_fn_)
        result.annotated_json = graph_fn_(result.retrieval_json, root);

    return result;
}

std::size_t CandidateEvidenceStore::size()       const { return ring_.size(); }
std::size_t CandidateEvidenceStore::capacity()   const { return capacity_; }
bool        CandidateEvidenceStore::has_graph()  const { return bool(graph_fn_); }
bool        CandidateEvidenceStore::has_bridge() const { return bool(bridge_fn_); }

std::vector<StoredCandidateEntry> CandidateEvidenceStore::entries() const {
    return { ring_.begin(), ring_.end() };
}

} // namespace khanary::kuhul
