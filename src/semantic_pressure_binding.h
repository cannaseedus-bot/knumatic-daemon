#pragma once

#include "tensor_contract.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace micronaut::semantic_pressure {

enum class Lane : std::uint8_t { Pattern = 0, Category = 1, Template = 2 };

struct RowIdentity {
    std::string semantic_key;
    std::uint64_t physical_row = 0;
};

// Read-only metadata view over the existing native Tensor. It owns no tensor
// registry and deliberately leaves numerical operations to tensor_contract.
struct Field {
    tensor_contract::Tensor values;
    std::vector<RowIdentity> identities;
    std::uint64_t tensor_revision = 0;
    std::string source_digest;
    std::string provenance;
    bool read_only = true;
};

Field bind(tensor_contract::Tensor values,
           std::vector<RowIdentity> identities,
           std::uint64_t tensor_revision,
           std::string source_digest,
           std::string provenance);

// Applies the existing axis-0 Tensor Filter and carries selected row identity
// and physical-row mappings forward in exactly the same order.
Field filter(const Field& input, const std::vector<bool>& keep,
             bool host_authorized);

} // namespace micronaut::semantic_pressure
