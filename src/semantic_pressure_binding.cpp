#include "semantic_pressure_binding.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_set>

namespace micronaut::semantic_pressure {
namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void validate(const Field& field) {
    require(field.read_only, "semantic pressure fields must be read-only");
    require(field.values.shape.size() == 2 && field.values.shape[1] == 3,
            "semantic pressure shape must be [rows,3]");
    require(field.values.shape[0] == field.identities.size(),
            "semantic pressure identity count mismatch");
    require(field.values.shape[0] <= std::numeric_limits<std::size_t>::max() / 3 &&
            field.values.values.size() == field.values.shape[0] * 3,
            "semantic pressure value count mismatch");
    require(!field.source_digest.empty(), "semantic pressure source digest is required");
    require(!field.provenance.empty(), "semantic pressure provenance is required");
    std::unordered_set<std::string> keys;
    std::unordered_set<std::uint64_t> rows;
    for (const auto& identity : field.identities) {
        require(!identity.semantic_key.empty(), "semantic pressure key is required");
        require(keys.insert(identity.semantic_key).second,
                "duplicate semantic pressure key");
        require(rows.insert(identity.physical_row).second,
                "duplicate semantic pressure physical row");
    }
    for (const float value : field.values.values)
        require(std::isfinite(value), "semantic pressure contains non-finite value");
}
}

Field bind(tensor_contract::Tensor values,
           std::vector<RowIdentity> identities,
           std::uint64_t tensor_revision,
           std::string source_digest,
           std::string provenance) {
    Field field{std::move(values), std::move(identities), tensor_revision,
                std::move(source_digest), std::move(provenance), true};
    validate(field);
    return field;
}

Field filter(const Field& input, const std::vector<bool>& keep,
             bool host_authorized) {
    validate(input);
    require(keep.size() == input.identities.size(),
            "semantic pressure filter mask length mismatch");
    const auto selected = static_cast<std::size_t>(
        std::count(keep.begin(), keep.end(), true));
    if (selected == 0) {
        require(host_authorized, "tensor execution requires host admission");
        Field empty = input;
        empty.values.shape = {0, 3};
        empty.values.values.clear();
        empty.identities.clear();
        return empty;
    }
    tensor_contract::Contract contract;
    contract.op = tensor_contract::Operator::Filter;
    contract.input_shapes = {input.values.shape};
    contract.output_shape = {selected, 3};
    auto result = tensor_contract::execute(tensor_contract::resolve(contract),
                                           {input.values}, host_authorized, keep);
    std::vector<RowIdentity> selected_ids;
    selected_ids.reserve(selected);
    for (std::size_t i = 0; i < keep.size(); ++i)
        if (keep[i]) selected_ids.push_back(input.identities[i]);
    return bind(std::move(result.output), std::move(selected_ids),
                input.tensor_revision, input.source_digest, input.provenance);
}

} // namespace micronaut::semantic_pressure
