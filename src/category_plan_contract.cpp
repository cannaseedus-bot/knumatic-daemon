#include "category_plan_contract.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <fstream>
#include <stdexcept>

namespace micronaut::category_plan {
namespace {
using Json = nlohmann::json;

constexpr const char* kContract = "ccc4.category-plan.v1";
constexpr std::size_t kMaxDepthLimit = 16;

bool is_hash(const std::string& value) {
    if (value.size() != 64) return false;
    for (char ch : value)
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return false;
    return true;
}
} // namespace

Contract compiled_default() {
    Contract contract;
    contract.srai_depth_bound = 8;
    contract.on_depth_exhausted = "category_fail";
    contract.source = "compiled fallback";
    contract.from_plan = false;
    return contract;
}

Contract read_contract(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open category plan contract: " + path);
    Json document;
    try {
        input >> document;
    } catch (const std::exception&) {
        throw std::runtime_error("category plan contract is not valid JSON: " + path);
    }
    if (!document.is_object()) throw std::runtime_error("category plan contract must be an object");
    if (document.value("contract", std::string{}) != kContract)
        throw std::runtime_error("unknown category plan contract in " + path);

    const auto hash = document.value("category_plan_hash", std::string{});
    if (!is_hash(hash))
        throw std::runtime_error("category plan contract needs a lowercase sha256 category_plan_hash");
    if (!document.contains("declared") || !document["declared"].is_object())
        throw std::runtime_error("category plan contract is missing the declared block");
    const auto& declared = document["declared"];

    if (!declared.contains("srai_depth_bound") || !declared["srai_depth_bound"].is_number_integer())
        throw std::runtime_error("category plan contract needs an integer srai_depth_bound");
    const auto bound = declared["srai_depth_bound"].get<std::int64_t>();
    if (bound < 1 || bound > static_cast<std::int64_t>(kMaxDepthLimit))
        throw std::runtime_error("category plan declares an srai_depth_bound outside 1..16");
    if (!declared.contains("srai_on_depth_exhausted") || !declared["srai_on_depth_exhausted"].is_string())
        throw std::runtime_error("category plan contract needs a string srai_on_depth_exhausted");
    const auto exhausted = declared["srai_on_depth_exhausted"].get<std::string>();
    if (exhausted != "category_fail")
        throw std::runtime_error("category plan declares srai_on_depth_exhausted=" + exhausted +
                                 "; the runtime honours only category_fail");

    Contract contract;
    contract.srai_depth_bound = static_cast<std::size_t>(bound);
    contract.on_depth_exhausted = exhausted;
    contract.plan_hash = hash;
    contract.source = path;
    contract.from_plan = true;
    return contract;
}

} // namespace micronaut::category_plan
