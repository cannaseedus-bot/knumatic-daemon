#pragma once
#include "jrom.h"
#include <functional>
#include <deque>
#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>

namespace khanary::kuhul {

// C++ mirror of the mx2lm.candidate-evidence.v1 schema.
// A candidate evidence record is a rejected proposal retained for future
// corroboration. It is not a verified fact and carries no semantic authority
// or execution permission — semantic_authority and dispatch must be false (FE3/FE4).

struct EvidenceSnapshotEntry {
    std::string key_id;
    std::string direction;
    int         fold_depth = 0;
    int         gram_order = 0;    // must be 1, 2, or 3 (FE10)
    std::string gram;
    double      score      = 0.0;
};

struct CandidateEvidenceRecord {
    // FE1 — schema identity
    std::string schema = "mx2lm.candidate-evidence.v1";

    std::string entry_id;              // unique; used to deduplicate ring entries
    std::string source_proposal_id;    // delta_id or proposal_id of the rejected source
    std::string source_contract;       // "metric.fold-delta.v1" | "mx2lm.gram-proposal.v1"
    std::string rejected_at_phase;     // K'UHUL phase: Pop|Wo|Yax|Sek|Chen|Xul
    std::string rejection_reason;      // error code from source_contract check_order
    std::vector<EvidenceSnapshotEntry> evidence_snapshot; // may be empty (Pop/Wo rejections)
    int         generation_at_rejection = 0;   // M_tau generation counter; must be >= 0
    std::string expiry_policy = "bounded_count"; // session|bounded_count|ttl_days|permanent
    bool        semantic_authority = false;    // MUST remain false (FE3)
    bool        dispatch           = false;    // MUST remain false (FE4)
};

// Error codes mirror the contract check_order (FE1–FE10).
// JROMWriteFailed is a write-side error raised after validation.
enum class CandidateEvidenceError {
    None = 0,
    SchemaInvalid,
    MissingField,
    SemanticAuthorityUnauthorized,
    DispatchUnauthorized,
    SourceContractInvalid,
    RejectedPhaseInvalid,
    GenerationInvalid,
    ExpiryPolicyInvalid,
    SnapshotGramOrderInvalid,
    JROMWriteFailed,
};

const char* candidate_evidence_error_name(CandidateEvidenceError e);

// Validate a record against the mx2lm.candidate-evidence.v1 contract.
// Returns None on success; returns the first failing check otherwise.
// Check order mirrors the Python conformance checker (FE1→FE10).
CandidateEvidenceError validate_candidate_evidence(const CandidateEvidenceRecord& r);

// Ring entry — adds JROM provenance to the validated record.
struct StoredCandidateEntry {
    CandidateEvidenceRecord record;
    uint64_t                jrom_seq;    // seq returned by jrom.log() for this event
    std::string             stored_at;   // ISO-8601 timestamp
};

// Injected callbacks for the corroboration path (Pop/Yax phase).
// Both are optional. Store is usable without them (write-only).
//
// BridgeFn: (root, query, top_k) → JSON string
//   Wraps semantic_bridge::retrieve. root is the corpus root path.
//
// GraphFn: (retrieval_json, root) → annotated JSON string
//   Wraps relational_graph::attach_aiml_pilot.
using BridgeFn = std::function<std::string(const std::string&, const std::vector<float>&, std::size_t)>;
using GraphFn  = std::function<std::string(const std::string&, const std::string&)>;

struct CorroborationResult {
    bool        found           = false;
    std::string retrieval_json;    // raw JSON from bridge
    std::string annotated_json;    // after graph annotation; empty when no graph_fn
};

class CandidateEvidenceStore {
public:
    // jrom:      provenance journal — must outlive the store.
    // capacity:  max ring entries before oldest is evicted (bounded_count policy).
    // graph_fn:  optional — annotation step in corroborate(). Null = skip annotation.
    // bridge_fn: optional — corroborate() returns found=false when null.
    CandidateEvidenceStore(khanary::io::JROM& jrom,
                           std::size_t capacity,
                           GraphFn  graph_fn  = nullptr,
                           BridgeFn bridge_fn = nullptr);

    // Ch'en phase: validate, write to JROM, and add to ring.
    // Returns JROM seq (>=1) on success; 0 on validation failure or JROM refusal.
    // err_out is set to None on success, or to the first failing check on failure.
    uint64_t store(const CandidateEvidenceRecord& record,
                   CandidateEvidenceError& err_out);

    // Pop/Yax phase: call bridge_fn for supporting evidence, optionally annotate
    // via graph_fn. Returns found=false when bridge_fn is not set.
    CorroborationResult corroborate(const std::vector<float>& query,
                                    const std::string& root,
                                    std::size_t top_k = 5) const;

    std::size_t size()     const;
    std::size_t capacity() const;
    bool        has_graph()  const;
    bool        has_bridge() const;

    // Snapshot of ring contents, oldest entry first.
    std::vector<StoredCandidateEntry> entries() const;

private:
    khanary::io::JROM&               jrom_;
    std::size_t                      capacity_;
    GraphFn                          graph_fn_;
    BridgeFn                         bridge_fn_;
    std::deque<StoredCandidateEntry> ring_;
};

} // namespace khanary::kuhul
