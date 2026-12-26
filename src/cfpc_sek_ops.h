#pragma once
#include "attention_types.h"
#include "cfpc_accumulator.h"
#include <functional>
#include <vector>

// Phase-gated Sek operators for CFPCQuestionFoldAccumulator.
// NOT in attention_ops.h — these take extra parameters beyond AttentionContext&
// and are therefore not OpFn-shaped bindings.
//
// All four ops guard on RuntimePhase::Sek and operatorAuthorized(Sek, ...).
// None set semantic_authority or dispatch.

namespace micronaut::attention {

// MAP a question candidate into the accumulator.
// Opcode: SEK_CFPC_MAP_CANDIDATE  Glyph: ⊕⟁
// Guards: Sek phase + Map authorized.
// Rejects: empty candidate_id, empty instantiated text, duplicate candidate_id.
OpResult sek_cfpc_map_candidate(
    AttentionContext& ctx,
    khanary::kuhul::CFPCQuestionFoldAccumulator& acc,
    const khanary::kuhul::CFPCQuestionCandidate& cand);

// FILTER — mark a candidate as filtered_out by id.
// Opcode: SEK_CFPC_FILTER_CANDIDATES  Glyph: ⊘⟁
// Guards: Sek phase + Filter authorized.
// Rejects: empty candidate_id, candidate not found.
OpResult sek_cfpc_filter_candidates(
    AttentionContext& ctx,
    khanary::kuhul::CFPCQuestionFoldAccumulator& acc,
    const std::string& candidate_id);

// RANK — apply a scoring function to all active candidates.
// Opcode: SEK_CFPC_RANK_CANDIDATES  Glyph: ⊳⟁
// Guards: Sek phase + Reduce authorized (rank is a Reduce-class op).
// Rejects: null scoring function.
// The scorer receives a candidate by reference and sets rank_score in place.
using CFPCScorerFn = std::function<void(khanary::kuhul::CFPCQuestionCandidate&)>;
OpResult sek_cfpc_rank_candidates(
    AttentionContext& ctx,
    khanary::kuhul::CFPCQuestionFoldAccumulator& acc,
    CFPCScorerFn scorer);

// FOLD — apply a fold function that mutates the full accumulator.
// Opcode: SEK_CFPC_FOLD_CANDIDATES  Glyph: ⊛⟁
// Guards: Sek phase + Fold authorized.
// Rejects: null fold function.
OpResult sek_cfpc_fold_candidates(
    AttentionContext& ctx,
    khanary::kuhul::CFPCQuestionFoldAccumulator& acc,
    khanary::kuhul::CFPCQuestionFoldAccumulator::FoldFn fn);

} // namespace micronaut::attention
