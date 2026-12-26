#pragma once
#include "phase_identity.h"
#include "config.h"
#include <cmath>

namespace khanary::kuhul {

// C6 cycle angle (radians) for a Phase
constexpr double phase_angle(Phase p) {
    switch (p) {
        case Phase::Pop:  return PHASE_POP;
        case Phase::Wo:   return PHASE_WO;
        case Phase::Yax:  return PHASE_YAX;
        case Phase::Sek:  return PHASE_SEK;
        case Phase::Chen: return PHASE_CHEN;
        case Phase::Xul:  return PHASE_XUL;
    }
    return 0.0;
}

// arc_weight(from, to) = cos(angle(to) - angle(from))
// Symmetric: arc_weight(a,b) == arc_weight(b,a).
// Only four distinct values exist for the C6 cycle:
//   0 steps  → +1.0   1 or 5 steps → +0.5
//   2 or 4 steps → -0.5   3 steps → -1.0
inline double arc_weight(Phase from, Phase to) {
    return std::cos(phase_angle(to) - phase_angle(from));
}

// Phase difference in units of π/3 steps (mod 6, forward-directed)
constexpr int phase_distance(Phase from, Phase to) {
    return ((int)to - (int)from + PHASE_COUNT) % PHASE_COUNT;
}

// Vertical transition: adjacent in either direction around the C6 cycle.
// Bidirectional by design — the geometry is symmetric.
// is_vertical(a,b) == is_vertical(b,a) for all pairs.
constexpr bool is_vertical(Phase from, Phase to) {
    const int d = phase_distance(from, to);
    return d == 1 || d == PHASE_COUNT - 1;
}

// Horizontal transition: same-phase fold (Δθ = 0).
constexpr bool is_horizontal(Phase from, Phase to) {
    return from == to;
}

} // namespace khanary::kuhul
