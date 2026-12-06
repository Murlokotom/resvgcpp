// Port of filtra_types/src/filter.rs (implementation parts)
//
// `Filter::from_functions` is a template over the `feImage` content type in
// the Rust source, so the C++ equivalent lives in
// filter_function.hpp where `FilterFunction` is complete. This translation
// unit is kept so the 1:1 file mapping from the Rust crate is preserved.

#include "filter.hpp"
