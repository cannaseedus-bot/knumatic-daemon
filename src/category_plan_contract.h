#pragma once

#include <cstddef>
#include <string>

namespace micronaut::category_plan {

// The executable subset of a ccc4.category-plan.v1 declaration: only the
// fields the AIML runtime must obey. Category nodes are never parsed here, so
// reading a contract costs nothing beyond a small sidecar.
struct Contract {
    std::size_t srai_depth_bound = 0;
    std::string on_depth_exhausted;
    std::string plan_hash;
    std::string source;
    bool from_plan = false;
};

// Used only when no plan contract is present. When a contract is readable the
// runtime takes its bound from the plan and this value is not consulted.
Contract compiled_default();

// Reads and validates a contract sidecar. Throws std::runtime_error on a
// malformed document, an out-of-range bound, or an exhaustion policy the
// runtime cannot honour (anything but category_fail would reintroduce the
// silent substitution the contract exists to prevent).
Contract read_contract(const std::string& path);

} // namespace micronaut::category_plan
