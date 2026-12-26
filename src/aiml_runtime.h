#pragma once

#include <cstddef>
#include <optional>
#include <string>

namespace micronaut {

bool aiml_runtime_load(const std::string& path, std::string* error = nullptr);
bool aiml_runtime_ensure_loaded(std::string* error = nullptr);
// Machine-readable code for the most recent load failure:
// AIML_CORPUS_UNAVAILABLE, AIML_CATEGORY_PLAN_REJECTED, or empty on success.
std::string aiml_runtime_error_code();
bool aiml_runtime_ready();
std::string aiml_runtime_path();
void aiml_runtime_reset_session(const std::string& session_id);
void aiml_runtime_record_response(const std::string& session_id,
    const std::string& prompt,const std::string& response);
std::optional<std::string> aiml_runtime_generate(
    const std::string& session_id,
    const std::string& prompt,
    std::string* error = nullptr
);
// Typed gap for the last failed turn as JSON, or empty when the last turn
// succeeded. A category that fails on SRAI depth exhaustion yields no response
// and records a gap here rather than substituting an empty value.
std::string aiml_runtime_last_gap(const std::string& session_id);
// Makes a ccc4.category-plan.v1 contract sidecar authoritative for the srai
// depth bound and its failure policy. Returns false, leaving the previous
// contract in place, when the plan declares terms the runtime cannot honour.
bool aiml_runtime_load_category_plan(const std::string& path, std::string* error = nullptr);
std::size_t aiml_runtime_srai_depth_bound();
std::string aiml_runtime_category_plan_hash();

} // namespace micronaut
