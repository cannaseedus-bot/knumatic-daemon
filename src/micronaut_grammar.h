#pragma once
#include "micronaut_registry.h"
#include "phase_engine.h"
#include "json.h"
#include "micronaut_tensor_ref.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <optional>
#include <functional>

namespace khanary::io {

// ── Grammar AST ──────────────────────────────────────────────────────────────

struct PatternTerm {
    enum class Kind { Literal, NamedCapture, Star };
    Kind        kind = Kind::Literal;
    std::string text; // literal (lowercased) or capture name; empty for bare *
};

struct PatternBranch {
    std::vector<PatternTerm> terms;
};

// Parsed Micronaut Grammar Declaration (surface AST — XML source)
struct MicronautGrammarDecl {
    std::string                 id;
    std::vector<PatternBranch>  branches;       // ordered alternative branches
    std::vector<std::string>    wildcard_decls; // positional names from <wildcard name="..."/>
    std::string                 function;       // VerbName (INFER | PERCEIVE | GUARD | COLLAPSE | ...)
    std::string                 input_capture;  // identifier after @ in <input>
    kuhul::Phase                phase      = kuhul::Phase::Pop;
    float                       confidence = 0.75f;
    float                       relevance  = 1.0f;
    // v1.1 tensor weight refs from <weights W="..." C="..." R="..."/>
    std::optional<TensorRef>    weight_ref;
    std::optional<TensorRef>    confidence_ref;
    std::optional<TensorRef>    relevance_ref;
};

// ── Match result ─────────────────────────────────────────────────────────────

struct MatchCaptures {
    size_t branch_index = 0;
    std::unordered_map<std::string, std::string> bindings; // capture name → matched text
};

// ── Execute_µ contract ────────────────────────────────────────────────────────
//
//   Execute_µ(Address, Input, State) → (Result, Next Address, Proposed State)
//
// Address identifies which micronaut + lane to execute.
// Input carries the query text and read-only session state.
// Result is typed by domain; Next Address chains execution; Proposed State
// accumulates mutations for Xul-phase validation before any commit.

struct ExecuteAddress {
    std::string micronaut_id;
    std::string lane; // optional dispatch lane (e.g. "key_query_pop")
};

struct ExecuteInput {
    std::string   text;
    util::JsonPtr state; // read-only session/conversation state; may be null
};

struct ExecuteResult {
    enum class Domain {
        None,   // no match — did not fire
        String, // pattern recognized + template text produced
        Graph,  // pattern recognized + graph reference resolved
        Vector, // pattern recognized + WCR tensor result
        Error,  // match succeeded but function dispatch failed
    };
    Domain      domain = Domain::None;

    std::string text;  // Domain::String or error message for Domain::Error
    std::string error; // Domain::Error detail

    std::optional<MatchCaptures> captures; // bindings from matched branch

    ExecuteAddress next_address;    // proposed next micronaut to invoke
    util::JsonPtr  proposed_state;  // Xul-phase candidate mutation; null = no proposal

    bool matched() const { return domain != Domain::None && domain != Domain::Error; }
};

// Function registered for a VerbName.
// Receives the original input, captures from the matched branch, and the decl.
// Returns a fully populated ExecuteResult.
using GrammarFn = std::function<ExecuteResult(
    const ExecuteInput&,
    const MatchCaptures&,
    const MicronautGrammarDecl&)>;

// ── Compiler + executor ───────────────────────────────────────────────────────

class MicronautGrammarCompiler {
public:
    // Parse XML surface text → MicronautGrammarDecl.
    // Throws std::runtime_error on any parse or constraint violation.
    static MicronautGrammarDecl parse(const std::string& xml);

    // Compile decl → MicronautEntry.
    // Populates: id, phase, confidence/static_weight, category, governs (literal
    // terms), route_contract.{aiml_patterns, aiml_templates, tokens}, capabilities,
    // and a single FoldSpec for the declared phase.
    static micronaut::MicronautEntry compile(const MicronautGrammarDecl& decl);

    // Whole-input, ignore-case pattern match against all branches in order.
    // First branch whose terms consume the entire input wins.
    // Wildcard capture spans to the next literal in the same branch, or to end.
    // Returns captures from the first matching branch, or nullopt.
    static std::optional<MatchCaptures> match(
        const MicronautGrammarDecl& decl,
        const std::string& input);

    // Execute_µ: match + dispatch to fn_registry[decl.function].
    // If the verb is not registered, returns Domain::String with the value of
    // the input_capture binding (or the full input text if not found).
    static ExecuteResult execute(
        const ExecuteInput& input,
        const MicronautGrammarDecl& decl,
        const std::unordered_map<std::string, GrammarFn>& fn_registry = {});
};

} // namespace khanary::io
