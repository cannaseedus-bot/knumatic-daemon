#pragma once
#include "attention_types.h"
#include "paragraph_accumulator.h"

namespace micronaut::attention {

// SEK_PARA_MAP (glyph ⊕): map a resolved ParagraphClaim into acc during Sek.
// Guards: phase must be Sek; Map operator must be authorized.
// Returns false if the slot is a duplicate, claim_id or slot is empty, or
// the phase gate fails. On success, traces fold:SEK_PARA_MAP:slot=... claim=...
OpResult sek_para_map(AttentionContext& ctx,
                      khanary::kuhul::ParagraphAccumulator& acc,
                      const khanary::kuhul::ParagraphClaim& claim);

// SEK_PARA_FOLD (glyph ⊛): apply a fold step function to acc during Sek.
// Guards: phase must be Sek; Fold operator must be authorized.
// fn must not be null. On success, traces fold:SEK_PARA_FOLD:claims_added=N.
OpResult sek_para_fold(AttentionContext& ctx,
                       khanary::kuhul::ParagraphAccumulator& acc,
                       khanary::kuhul::ParagraphAccumulator::FoldFn fn);

} // namespace micronaut::attention
