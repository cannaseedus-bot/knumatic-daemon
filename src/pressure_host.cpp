#include "semantic_pressure_binding.h"
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

using nlohmann::json;

// Caller owns the returned UTF-8 buffer through pressure_release.
extern "C" int pressure_bind(const char* request, char** response) noexcept {
    if (!request || !response) return 1;
    *response = nullptr;
    try {
        auto input = json::parse(request);
        const auto& rows = input.at("rows");
        if (!rows.is_array() || !input.at("revision").is_number_unsigned())
            throw std::invalid_argument("invalid native pressure request");
        micronaut::tensor_contract::Tensor tensor{{rows.size(), 3}, {}};
        using namespace micronaut::semantic_pressure;
        std::vector<RowIdentity> ids;
        for (const auto& row : rows) {
            const auto& scores = row.at("pressure");
            if (!scores.is_array() || scores.size() != 3 || !row.at("row_index").is_number_unsigned())
                throw std::invalid_argument("invalid pressure row");
            for (const auto& score : scores) tensor.values.push_back(score.get<float>());
            ids.push_back({row.at("semantic_key").get<std::string>(), row.at("row_index").get<uint64_t>()});
        }
        auto field = micronaut::semantic_pressure::bind(std::move(tensor), std::move(ids), input.at("revision").get<uint64_t>(),
                          input.at("digest").get<std::string>(), "scorer.semantic_pressure");
        json result = {{"schema","kuhul.semantic-pressure-field.v1"},
            {"shape",field.values.shape}, {"lanes",{"pattern","category","template"}},
            {"dtype","f32"}, {"tensor_revision",field.tensor_revision},
            {"source_digest",field.source_digest}, {"provenance",field.provenance},
            {"authority","read_only"}, {"rows",json::array()}};
        for (size_t i = 0; i < field.identities.size(); ++i) {
            const auto start = field.values.values.begin() + 3 * i;
            result["rows"].push_back({{"semantic_key",field.identities[i].semantic_key},
                {"physical_row",field.identities[i].physical_row},
                {"pressure",std::vector<float>(start,start+3)}});
        }
        auto bytes = result.dump();
        *response = static_cast<char*>(std::malloc(bytes.size()+1));
        if (!*response) return 2;
        std::memcpy(*response,bytes.c_str(),bytes.size()+1);
        return 0;
    } catch (...) { return 1; }
}

extern "C" void pressure_release(char* buffer) noexcept { std::free(buffer); }
