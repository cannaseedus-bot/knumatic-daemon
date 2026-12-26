#include "cfpc_sek_ops.h"
#include "phase_gate.h"
#include "phase.hpp"
#include <stdexcept>

namespace micronaut::attention {

OpResult sek_cfpc_map_candidate(
        AttentionContext& ctx,
        khanary::kuhul::CFPCQuestionFoldAccumulator& acc,
        const khanary::kuhul::CFPCQuestionCandidate& cand) {
    constexpr const char* opcode = "SEK_CFPC_MAP_CANDIDATE";
    constexpr const char* glyph  = "⊕⟁";
    if (!phase_is(ctx, RuntimePhase::Sek) ||
        !kuhul::phase::operatorAuthorized(kuhul::phase::Name::Sek,
                                          kuhul::phase::Operator::Map)) {
        return {false, opcode, glyph, "",
                "phase gate: SEK_CFPC_MAP_CANDIDATE is executable only during Sek"};
    }
    try {
        if (cand.candidate_id.empty())
            throw std::runtime_error("candidate_id must be non-empty");
        if (cand.instantiated.empty())
            throw std::runtime_error("instantiated text must be non-empty");
        if (!acc.add_candidate(cand))
            throw std::runtime_error("duplicate candidate_id: " + cand.candidate_id);
        ctx.trace.push_back("cfpc:SEK_CFPC_MAP_CANDIDATE:id=" + cand.candidate_id
                            + " subject=" + acc.subject);
        return {true, opcode, glyph, cand.candidate_id,
                "mapped candidate " + cand.candidate_id};
    } catch (const std::exception& e) {
        return {false, opcode, glyph, "", e.what()};
    }
}

OpResult sek_cfpc_filter_candidates(
        AttentionContext& ctx,
        khanary::kuhul::CFPCQuestionFoldAccumulator& acc,
        const std::string& candidate_id) {
    constexpr const char* opcode = "SEK_CFPC_FILTER_CANDIDATES";
    constexpr const char* glyph  = "⊘⟁";
    if (!phase_is(ctx, RuntimePhase::Sek) ||
        !kuhul::phase::operatorAuthorized(kuhul::phase::Name::Sek,
                                          kuhul::phase::Operator::Filter)) {
        return {false, opcode, glyph, "",
                "phase gate: SEK_CFPC_FILTER_CANDIDATES is executable only during Sek"};
    }
    try {
        if (candidate_id.empty())
            throw std::runtime_error("candidate_id must be non-empty");
        if (!acc.filter_candidate(candidate_id))
            throw std::runtime_error("candidate not found: " + candidate_id);
        ctx.trace.push_back("cfpc:SEK_CFPC_FILTER_CANDIDATES:id=" + candidate_id);
        return {true, opcode, glyph, candidate_id,
                "filtered candidate " + candidate_id};
    } catch (const std::exception& e) {
        return {false, opcode, glyph, "", e.what()};
    }
}

OpResult sek_cfpc_rank_candidates(
        AttentionContext& ctx,
        khanary::kuhul::CFPCQuestionFoldAccumulator& acc,
        CFPCScorerFn scorer) {
    constexpr const char* opcode = "SEK_CFPC_RANK_CANDIDATES";
    constexpr const char* glyph  = "⊳⟁";
    if (!phase_is(ctx, RuntimePhase::Sek) ||
        !kuhul::phase::operatorAuthorized(kuhul::phase::Name::Sek,
                                          kuhul::phase::Operator::Reduce)) {
        return {false, opcode, glyph, "",
                "phase gate: SEK_CFPC_RANK_CANDIDATES is executable only during Sek"};
    }
    try {
        if (!scorer)
            throw std::runtime_error("scorer function must not be null");
        std::size_t ranked = 0;
        for (auto& cand : acc.candidates) {
            if (!cand.filtered_out) {
                scorer(cand);
                ++ranked;
            }
        }
        ctx.trace.push_back("cfpc:SEK_CFPC_RANK_CANDIDATES:ranked="
                            + std::to_string(ranked));
        return {true, opcode, glyph, acc.fold_id,
                "ranked " + std::to_string(ranked) + " candidate(s)"};
    } catch (const std::exception& e) {
        return {false, opcode, glyph, "", e.what()};
    }
}

OpResult sek_cfpc_fold_candidates(
        AttentionContext& ctx,
        khanary::kuhul::CFPCQuestionFoldAccumulator& acc,
        khanary::kuhul::CFPCQuestionFoldAccumulator::FoldFn fn) {
    constexpr const char* opcode = "SEK_CFPC_FOLD_CANDIDATES";
    constexpr const char* glyph  = "⊛⟁";
    if (!phase_is(ctx, RuntimePhase::Sek) ||
        !kuhul::phase::operatorAuthorized(kuhul::phase::Name::Sek,
                                          kuhul::phase::Operator::Fold)) {
        return {false, opcode, glyph, "",
                "phase gate: SEK_CFPC_FOLD_CANDIDATES is executable only during Sek"};
    }
    try {
        if (!fn)
            throw std::runtime_error("fold function must not be null");
        const std::size_t before = acc.candidates.size();
        acc.fold_step(fn);
        const std::size_t added = acc.candidates.size() - before;
        ctx.trace.push_back("cfpc:SEK_CFPC_FOLD_CANDIDATES:candidates_added="
                            + std::to_string(added));
        return {true, opcode, glyph, acc.fold_id,
                "fold step applied; " + std::to_string(added) + " candidate(s) added"};
    } catch (const std::exception& e) {
        return {false, opcode, glyph, "", e.what()};
    }
}

} // namespace micronaut::attention
