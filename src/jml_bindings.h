#pragma once
#include <optional>
#include <string>
#include <vector>

// JsonML model/embed/think bindings for AIML template rendering.
//
// Three tags:
//   <model>  — non-deterministic LLM string generation via Ollama. Requires @assert gate.
//   <embed>  — deterministic gemma2 vector encoding (placeholder; routes to vector lane).
//   <think>  — Qwen/model chain-of-thought capture; stores thinking in session predicate,
//              returns empty string (side effect only, like AIML <think>).
//
// All calls are synchronous and block the calling thread.

namespace micronaut::jml {

struct ModelConfig {
    std::string host    = "localhost";
    int         port    = 17882;        // Ollama default
    std::string model   = "gemma2:2b";  // override with MICRONAUT_JML_MODEL env var
    int         keep_alive = 0;         // 0 = unload after inference (per Ollama keep_alive:0 policy)
    int         timeout_ms = 30000;
};

// Read model config from env, overlaying defaults.
ModelConfig default_config();

// Synchronous LLM text generation via Ollama /api/generate.
// Returns the generated text or nullopt on timeout/network error.
// error is set when nullopt is returned.
std::optional<std::string> model_call(const std::string& prompt,
                                      const ModelConfig& cfg = {},
                                      std::string* error = nullptr);

// Extract <think>...</think> content from a Qwen-style LLM response.
// Strips the first <think>...</think> block and returns its content.
// Sets *remaining to the response text after the think block.
// If no <think> block is found, returns empty and sets *remaining = response.
std::string extract_think(const std::string& response, std::string* remaining = nullptr);

// Encode text as a float vector via Ollama /api/embed.
// Returns the embedding vector, or nullopt on error (never a zero vector).
// On success, writes a local audit record to stderr:
//   {"embed_audit":{"text_hash":"<hex>","model":"...","dim":N,"source":"embed_tag"}}
// This record is the seed for a future XCFE binding record if admission is ever required.
std::optional<std::vector<float>> embed_encode(const std::string& text,
                                               std::string* error = nullptr);

} // namespace micronaut::jml
