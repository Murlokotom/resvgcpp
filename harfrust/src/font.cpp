// Port of harfrust-0.16.1/src/font.rs, the part the interface needs.
//
// `Font` itself is a plain struct of the face bytes and index, so there is
// nothing to define here; `ShaperFont`'s constructor that takes one lives
// in `shaper_font.hpp`, where the class is complete.

#include "font.hpp"
