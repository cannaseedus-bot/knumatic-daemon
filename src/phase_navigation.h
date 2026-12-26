#pragma once
#include "phase_identity.h"
#include "phase_geometry.h"
#include <string>

namespace khanary::kuhul {

// Advance one step in G_phase = C6
constexpr Phase next_phase(Phase p) {
    return Phase(((int)p + 1) % PHASE_COUNT);
}

constexpr Phase prev_phase(Phase p) {
    return Phase(((int)p + PHASE_COUNT - 1) % PHASE_COUNT);
}

// Phase serialization / parsing (implementations in phase_engine.cpp)
const char* phase_name(Phase p);
Phase phase_from_name(const std::string& name);
bool  phase_from_name(const std::string& name, Phase& out);

class PhaseEngine {
public:
    PhaseEngine();

    Phase current() const { return current_; }
    void  set(Phase p)    { current_ = p; }

    // Step to next phase in C6 — returns new phase
    Phase advance();

    // Effective arc weight for a fold from → to.
    // Implementation in phase_engine.cpp; kept here pending review of
    // whether it adds state-dependent logic beyond arc_weight().
    double effective_weight(Phase from, Phase to) const;

    // Backward-compatible wrappers — delegate to the free functions in
    // phase_geometry.h so existing PhaseEngine::is_vertical() call sites
    // continue to compile while the semantics are now bidirectional.
    static bool is_vertical(Phase from, Phase to)  { return kuhul::is_vertical(from, to); }
    static bool is_horizontal(Phase from, Phase to) { return kuhul::is_horizontal(from, to); }

private:
    Phase current_ = Phase::Pop;
};

} // namespace khanary::kuhul
