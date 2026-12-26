#include "paragraph_sek_ops.h"
#include "phase_gate.h"
#include "phase.hpp"
#include <stdexcept>

namespace micronaut::attention {

OpResult sek_para_map(AttentionContext& ctx,
                      khanary::kuhul::ParagraphAccumulator& acc,
                      const khanary::kuhul::ParagraphClaim& claim) {
    constexpr const char* opcode = "SEK_PARA_MAP";
    constexpr const char* glyph  = "⊕";
    if (!phase_is(ctx, RuntimePhase::Sek) ||
        !kuhul::phase::operatorAuthorized(kuhul::phase::Name::Sek,
                                          kuhul::phase::Operator::Map)) {
        return {false, opcode, glyph, "",
                "phase gate: SEK_PARA_MAP is executable only during Sek"};
    }
    try {
        if (claim.claim_id.empty() || claim.slot.empty())
            throw std::runtime_error("claim_id and slot must be non-empty");
        if (!acc.add_claim(claim))
            throw std::runtime_error("duplicate slot: " + claim.slot);
        ctx.trace.push_back("fold:SEK_PARA_MAP:slot=" + claim.slot
                            + " claim=" + claim.claim_id);
        return {true, opcode, glyph, claim.claim_id,
                "mapped claim " + claim.claim_id + " to slot " + claim.slot};
    } catch (const std::exception& e) {
        return {false, opcode, glyph, "", e.what()};
    }
}

OpResult sek_para_fold(AttentionContext& ctx,
                       khanary::kuhul::ParagraphAccumulator& acc,
                       khanary::kuhul::ParagraphAccumulator::FoldFn fn) {
    constexpr const char* opcode = "SEK_PARA_FOLD";
    constexpr const char* glyph  = "⊛";
    if (!phase_is(ctx, RuntimePhase::Sek) ||
        !kuhul::phase::operatorAuthorized(kuhul::phase::Name::Sek,
                                          kuhul::phase::Operator::Fold)) {
        return {false, opcode, glyph, "",
                "phase gate: SEK_PARA_FOLD is executable only during Sek"};
    }
    try {
        if (!fn)
            throw std::runtime_error("fold function must not be null");
        const std::size_t claims_before = acc.claims.size();
        acc.fold_step(fn);
        const std::size_t claims_added  = acc.claims.size() - claims_before;
        ctx.trace.push_back("fold:SEK_PARA_FOLD:claims_added="
                            + std::to_string(claims_added));
        return {true, opcode, glyph, acc.para_graph_id,
                "fold step applied; " + std::to_string(claims_added) + " claim(s) added"};
    } catch (const std::exception& e) {
        return {false, opcode, glyph, "", e.what()};
    }
}

} // namespace micronaut::attention
