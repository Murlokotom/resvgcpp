// Port of unicode-vo-0.1.0/src/lib.rs (a single `char_orientation` function).
//
// The table lives in `lib.hpp` because it is a pure lookup with no state; this
// TU keeps the crate's one-file shape and gives the header a real translation
// unit in the build.
#include "lib.hpp"
