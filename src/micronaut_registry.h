#pragma once
#include "phase_engine.h"
#include "json.h"
#include "gravity_field.h"
#include "sandbox.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <memory>
#include <mutex>

namespace khanary::micronaut {

// One directed (or undirected) relation edge between two micronauts.
// Relation ISA is closed and typed (semantic/causal/epistemic/dependency/context/control/runtime),
// with compatibility aliases normalized at load time.
// directed=false → horizontal fold (Δθ=0), no XCFE gate required.
struct RelationEntry {
    std::string target_id;
    std::string verb;      // canonical relation token (e.g. @is_a, @supports, @delegates_to)
    bool        directed = true;
};

// Track fold declaration entry.
// This is a declarative capability/weight surface for phase drivers, not a fixed execution script.
struct FoldSpec {
    kuhul::Phase phase = kuhul::Phase::Pop;
    std::string  op;
    std::string  key;
    std::string  scope;
    std::string  delegate;
    std::string  note;
    std::string  gate;
    float        weight = 1.0f; // static fold preference [0,1]
};

struct TrackVectorMeta {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    bool declared = false;
    std::string source = "phase_default";
};

// Scheme-bound callable surface for a micronaut endpoint.
// Example schemes: math, time, date, plan, mx2lm, eliza, tools, memory.
//
// `schemes` is the explicit declaration and is authoritative (GAP-067). The
// router may still derive compatibility aliases from the entry id, but a derived
// alias is never stronger than a declared one and an alias that two entries claim
// incompatibly is reported as ambiguous instead of routing by luck.
//
// `pattern_ops` / `template_ops` name the operations reachable as
// `scheme://pattern/<op>` and `scheme://template/<op>` (GAP-066). An operation is
// matched by name: "the entry has some pattern" is not an address.
struct RouteContract {
    std::vector<std::string> schemes;
    std::vector<std::string> verbs;
    std::vector<std::string> aiml_patterns;
    std::vector<std::string> aiml_templates;
    std::vector<std::string> pattern_ops;
    std::vector<std::string> template_ops;
    std::vector<std::string> key_patterns;
    std::vector<std::string> key_templates;
    std::vector<std::string> key_grammar;
    std::vector<std::string> tokens;
};

// A projection may bias routing. It may not become a relation, a commit, or schema
// truth, and the type is what enforces that (GAP-069): there is no implicit
// conversion to T, so every consumer has to name the projection to read it, and no
// API can accept a projection where it expects the value itself.
template <class T>
class ProjectionOnly {
public:
    ProjectionOnly() = default;
    explicit ProjectionOnly(T value) : value_(std::move(value)), valid_(true) {}

    bool has_value() const { return valid_; }
    explicit operator bool() const { return valid_; }
    const T& value() const { return value_; }
    void reset() {
        value_ = T{};
        valid_ = false;
    }

private:
    T    value_{};
    bool valid_ = false;
};

// Map a relation token to its dominant K'uhul phase.
kuhul::Phase verb_to_phase(const std::string& verb);

// Field-local binding of one K₁₀ control-state address (0–9) to a fold program.
// id is a stable address; label and fold are field-local and may differ per micronaut.
// phases is the set of K'UHUL phases where this state is legal; empty = all phases.
struct ControlStateBinding {
    uint8_t                      id = 0;      // 0–9
    std::string                  label;
    std::string                  fold;        // fold program name
    std::vector<kuhul::Phase>    phases;      // valid phases (empty = unconstrained)
    float                        weight = 1.0f; // WCR selection prior [0,1]
};

// One sequence entry in a micronaut glyph-pattern grammar.
// sequence elements are glyph tokens or wildcards: "*" (one), "**" (any span).
struct GlyphPattern {
    std::vector<std::string> sequence;  // ordered glyph tokens / wildcards
    std::string fold;      // fold program to execute on match
    std::string capture;   // wildcard capture variable name (empty = no capture)
    std::string delegate;  // micronaut id to delegate to on match (empty = none)
    float weight = 1.0f;   // WCR selection prior [0,1]
};

// Glyph-pattern grammar owned by a micronaut.
// Parsed from @glyph / @patterns / @field / @selection in the track file.
struct PatternGrammar {
    std::string glyph;                           // identity glyph (Unicode; empty = not declared)
    std::vector<GlyphPattern> patterns;
    std::string field_namespace;                 // semantic field namespace
    bool shared_dictionary = true;               // reference canonical glyph namespace
    bool local_weights = true;                   // maintain per-micronaut WCR weights
    std::string selection = "WCR";               // pattern selection algorithm
    std::vector<ControlStateBinding> control_states; // K₁₀ field-local state → fold bindings
    bool declared = false;                       // true iff any pattern grammar was present in track file
};

// Closed projection vocabulary: what a neighborhood node or edge contributes to
// in Stage 2 authoritative mode. Stage 1 stores declarations without acting on them.
enum class NeighborhoodProjection : uint8_t {
    Governs   = 0,  // node.label → entry.governs
    Relations = 1,  // edge (external target) → entry.relations
    Tokens    = 2,  // node.label → route_contract.tokens
};

// One concept node in the intra-micronaut semantic graph.
// label feeds governs projection; glyph feeds @patterns vocabulary.
struct NeighborhoodNode {
    std::string id;
    std::string label;
    std::string glyph;
    float weight = 1.0f;
    std::vector<NeighborhoodProjection> projects_to;
};

// One typed semantic edge in the neighborhood graph.
// from_id/to_id are local node IDs (e.g. "n:decide") or external micronaut IDs (e.g. "MATH-µ").
// verb is a canonical RelationVerb. projects_to=Relations on an external edge auto-derives
// a RelationEntry in Stage 2.
struct NeighborhoodEdge {
    std::string from_id;
    std::string to_id;
    std::string verb;        // canonical RelationVerb
    float weight = 1.0f;
    bool directed = true;
    std::vector<NeighborhoodProjection> projects_to;
};

// Intra-micronaut semantic graph (@neighborhood).
// Stage 1: additive — parsed and stored, not projected into runtime views.
// Stage 2: projects_to declarations drive governs/relations/tokens derivation.
// Stage 3: auto-promoted when diff == 0. Stage 4: authoritative=true skips diff gate.
struct Neighborhood {
    std::vector<NeighborhoodNode> nodes;
    std::vector<NeighborhoodEdge> edges;
    bool declared = false;
    // Stage 4 opt-in: when true, derived governs/relations are merged unconditionally.
    // Tokens are still declaration-driven regardless of this flag.
    bool authoritative = false;
};

// Stage 2 shadow projection result.
// Computed from @neighborhood after full parse; never mutates live dispatch fields.
// governs/relations_not_in_declared = projected values absent from declared arrays (stage-3 promotion candidates).
// tokens_not_in_declared = projected token labels absent from route_contract.tokens (informational diff).
struct NeighborhoodShadow {
    std::unordered_set<std::string> derived_governs;
    std::vector<std::string>        derived_tokens;    // deduped ordered list
    std::vector<RelationEntry>      derived_relations; // deduped
    std::vector<std::string>        governs_not_in_declared;
    std::vector<std::string>        tokens_not_in_declared;
    std::vector<RelationEntry>      relations_not_in_declared;
    bool computed = false;
};

struct MicronautEntry {
    std::string                   id;
    std::string                   description;
    kuhul::Phase                  primary_phase;
    std::string                   category;        // "executive"|"cognitive"|"storage"|"creative"|""
    std::string                   intent;          // optional intent label (e.g. "define","explain"); empty = unclassified
    std::vector<std::string>      capabilities;
    // Executor capabilities this micronaut claims to realize, as
    // "<Phase>.<operation>" (GAP-091 E8). A claim, never authority: the fold
    // binding registry must be able to answer it, otherwise consuming the
    // declaration yields a typed declination instead of a silent drop.
    std::vector<std::string>      realizes;
    std::vector<std::string>      sub_micronauts;  // plain delegation targets (legacy / no verb)
    std::vector<RelationEntry>    relations;        // typed relational verb edges
    std::vector<FoldSpec>         folds;            // phase-typed fold capability declarations
    std::unordered_set<std::string> governs;        // token domain
    RouteContract               route_contract;   // scheme/verb/pattern/template/token callable surface
    ProjectionOnly<util::JsonPtr> profile_projection; // optional brain/personality/progression projection; non-authoritative by type
    TrackVectorMeta               vector_meta;      // semantic Key vector metadata (K in W·C·cos(Q,K))
    PatternGrammar                pattern_grammar;  // glyph-pattern grammar (@glyph/@patterns/@field/@selection)
    Neighborhood                  neighborhood;     // semantic graph (@neighborhood); Stage 1: additive
    NeighborhoodShadow            neighborhood_shadow; // Stage 2: shadow projection result (read-only)
    bool                          neighborhood_authoritative = false; // Stage 3: true after equivalence gate passed; derived governs/relations merged into live fields
    float                         static_weight = 1.0f; // deterministic routing prior [0,1]
    float                         health = 1.0f;        // liveness/availability signal [0,1]
    float                         confidence;       // L_t score [0, 1]
    bool                          no_eval = true;   // hard policy: tracks are declarative, not eval-enabled scripts
    bool                          active;
    TrackSandbox                  sandbox;          // declared capability bounds
    // Preferred in-process GGUF for LLM inference (from "model"."gguf" in track file).
    // Empty = use server default. Absolute path; relative filenames are rejected at load time.
    std::string                   preferred_model_gguf;
    // Chat template for preferred_model_gguf: "gemma" or "chatml". Empty = "gemma".
    std::string                   preferred_model_template;
    // Pattern corpus to load as LFM sys context: "aiml", "eliza", "aiml+eliza", or "".
    // Drives load_pattern_meta_for_track() in the llm_infer handler.
    std::string                   pattern_source;
};

using DispatchFn = std::function<std::string(const std::string& query, const MicronautEntry&)>;

class MicronautRegistry {
public:
    MicronautRegistry();

    // Register a micronaut
    void add(const MicronautEntry& entry);
    void add(MicronautEntry&& entry);

    // Remove a micronaut (only if confidence >= threshold)
    bool remove(const std::string& id, float confidence_floor = 0.7f);

    // GAP-096: monotone registry mutation version (add/remove bump it).
    // MouRouter captures this at sync_index(); a route that sees a different
    // version auto-resyncs instead of routing from a stale expert index.
    uint64_t mutation_version() const;

    bool has(const std::string& id) const;
    const MicronautEntry* get(const std::string& id) const;
    MicronautEntry* get_mut(const std::string& id);

    // Hard dispatch: single best match (kept for legacy call sites)
    std::string dispatch(kuhul::Phase phase,
                         const std::vector<std::string>& tokens,
                         float gravity_threshold = 0.1f) const;

    // LBS soft dispatch: top-k tracks with normalized weights summing to 1.0.
    // Equivalent to 4-bone blend weights in skeletal animation.
    std::vector<std::pair<std::string, float>> dispatch_blend(
        kuhul::Phase phase,
        const std::vector<std::string>& tokens,
        float gravity_threshold = 0.1f,
        size_t top_k = 4) const;

    // Relational dispatch: return all micronauts reachable from `from_id` via `verb`.
    // Uses the declared relations table — does not score by gravity.
    std::vector<std::string> relational_dispatch(
        const std::string& from_id,
        const std::string& verb) const;

    // List all micronauts
    std::vector<std::string> ids() const;

    GravityField& gravity() { return gravity_; }

    void set_dispatch_fn(DispatchFn fn) { dispatch_fn_ = std::move(fn); }

private:
    mutable std::mutex mtx_;
    std::unordered_map<std::string, MicronautEntry> entries_;
    GravityField gravity_;
    DispatchFn   dispatch_fn_;
    uint64_t     version_ = 0;  // guarded by mtx_; GAP-096 mutation counter
};

} // namespace khanary::micronaut
