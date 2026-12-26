#pragma once

namespace khanary::kuhul {

enum class Phase : int {
    Pop  = 0,  // 0
    Wo   = 1,  // π/3
    Yax  = 2,  // 2π/3
    Sek  = 3,  // π
    Chen = 4,  // 4π/3  (Ch'en)
    Xul  = 5,  // 5π/3
};

constexpr int PHASE_COUNT = 6;

} // namespace khanary::kuhul
