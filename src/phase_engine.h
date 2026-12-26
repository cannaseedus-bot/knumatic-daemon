#pragma once
// Umbrella header — backward-compatible single include for all phase machinery.
// New code should include only the sub-header it needs:
//   phase_identity.h   — Phase enum + PHASE_COUNT
//   phase_geometry.h   — angles, arc weights, distances, is_vertical/is_horizontal
//   phase_navigation.h — next/prev, phase_name/from_name, PhaseEngine
//   semantic_binding.h — canonical_phase_for_semantic_atom (lookup, not authority)
#include "phase_identity.h"
#include "phase_geometry.h"
#include "phase_navigation.h"
#include "semantic_binding.h"
