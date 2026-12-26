#pragma once
#include <string>
#include <vector>
#include <cstdint>

namespace khanary::micronaut {

// Declared sandbox for one track.
// Loaded from the "sandbox" block in .semantic-tracks.v1.json.
// Enforced at fold-op boundaries: gramRead/Write namespacing, effect checks, port checks.
struct TrackSandbox {
    std::string              gram_ns;          // gram key prefix (e.g. "ELIZA" → "ELIZA::key")
    std::vector<std::string> manifest_access;  // which manifests this track may resolve
    std::vector<std::string> effects;          // allowed effect strings (see below)
    std::vector<uint16_t>    ports;            // allowed outbound TCP ports (empty = no network)
    bool                     coordinator = false; // true → may read across all gram namespaces

    // Effect vocabulary:
    //   gramRead             — read from own gram_ns
    //   gramWrite            — write to own gram_ns
    //   semantic_graph:write — mutate G_semantic (requires ⟁EVOLVE⟁ gate)
    //   micronaut:create     — create new micronauts (Factory)
    //   micronaut:delete     — delete micronauts (Factory, confidence-gated)
    //   route:delegate       — invoke sub-micronauts (Coordinator only)
    //   manifest:write       — write to manifest files (KNOWLED-1, EVOLVE-gated)

    bool allows_effect(const std::string& eff) const {
        for (const auto& e : effects) if (e == eff) return true;
        return false;
    }

    bool allows_port(uint16_t port) const {
        for (uint16_t p : ports) if (p == port) return true;
        return false;
    }

    bool allows_manifest(const std::string& name) const {
        for (const auto& m : manifest_access) if (m == name) return true;
        return false;
    }

    // Namespace a gram key for this track. Non-coordinators cannot supply a
    // foreign namespace; an empty result means the key was rejected.
    std::string ns_key(const std::string& key) const {
        if (coordinator) return key;
        if (gram_ns.empty() || key.empty()) return {};
        const std::string prefix = gram_ns + "::";
        if (key.rfind(prefix, 0) == 0) return key;
        if (key.find("::") != std::string::npos) return {};
        return prefix + key;
    }
};

// Missing sandbox declarations are data-only: no effects, no ports, no manifest
// access, and a private namespace assigned by the track loader.
inline TrackSandbox deny_by_default_sandbox(const std::string& track_id) {
    return TrackSandbox{
        .gram_ns = track_id,
        .manifest_access = {},
        .effects = {},
        .ports = {},
        .coordinator = false,
    };
}

} // namespace khanary::micronaut
