// Port of unicode-bidi-0.3.18/src/char_data/mod.rs.
//
// The two tables live in `char_data.hpp` because they are pure lookups; this TU
// gives them a translation unit and keeps the crate's file layout.
#include "char_data.hpp"
