#pragma once
#include "phase_identity.h"
#include <string>

namespace khanary::kuhul {

// Declares the canonical K'UHUL phase for a semantic atom.
// This is a lookup table — it identifies which phase "owns" an atom
// by declaration, not by execution authority.
// XCFE must still determine whether the atom is permitted to execute.
bool canonical_phase_for_semantic_atom(const std::string& atom, Phase& out);
std::string canonical_phase_name_for_semantic_atom(const std::string& atom);

} // namespace khanary::kuhul
