#pragma once
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace khanary::io {

// ── Tensor dtype ─────────────────────────────────────────────────────────────

enum class TensorDType { F32, F64, I32, I64, U8, Bool };

// ── Axis specs ───────────────────────────────────────────────────────────────
//
// TensorSliceAxis — keeps the axis; null fields mean Python-default.
//   start:stop:step  (stop exclusive; negative step → reverse view)
// TensorIndexAxis — drops the axis (T[2] vs T[2:3] disambiguation).

struct TensorSliceAxis {
    std::optional<int> start;
    std::optional<int> stop;
    std::optional<int> step;
};

struct TensorIndexAxis {
    int index;
};

using TensorAxis = std::variant<TensorSliceAxis, TensorIndexAxis>;

struct TensorSlice {
    std::vector<TensorAxis> axes;
};

// ── Tensor reference types ────────────────────────────────────────────────────
//
// AddressRef  — @identifier[optional_slice]
//               slice == nullopt → whole tensor (skip materialization entirely)
// InlineTensor — compact literal: {shape:[...], dtype:..., data:[...]}

struct AddressRef {
    std::string                address; // e.g. "@W0"
    std::optional<TensorSlice> slice;   // nullopt = whole tensor
};

struct InlineTensor {
    std::vector<int>    shape;
    TensorDType         dtype;
    std::vector<double> data;
};

// Variant: a TensorRef is either an @address or an inline value.
// Matches the EBNF: TensorRef = AddressRef | InlineTensor
using TensorRef = std::variant<AddressRef, InlineTensor>;

// ── Parser + shape utilities ─────────────────────────────────────────────────

class TensorRefParser {
public:
    // Parse "@address[...]" or "{shape:[...],dtype:...,data:[...]}".
    // Throws std::runtime_error on any format violation.
    static TensorRef parse(const std::string& source);

    // Derive the output shape given a base shape and an optional slice spec.
    //   IndexAxis  → axis is dropped (not added to output)
    //   SliceAxis  → axis is kept; length = ceil((stop-start)/|step|)
    //   Missing axes (beyond slice.axes.size()) → kept at full dimension
    // Throws on bounds or arity violations.
    static std::vector<int> derive_shape(
        const std::vector<int>&            base_shape,
        const std::optional<TensorSlice>&  slice);

    // Validate an inline tensor's cardinality and dtype constraints.
    // Throws std::runtime_error on violation.
    static void validate_inline(const InlineTensor& tensor);
};

} // namespace khanary::io
