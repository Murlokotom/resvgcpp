// Port of filtra_core/src/color_space.rs

/*
Rust source (filtra_core/src/color_space.rs):
--------------------------------------------
/// The color space of an image.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum ColorSpace {
    /// Gamma-encoded sRGB.
    Srgb,
    /// Linear-light sRGB.
    LinearRgb,
}
*/

#include "color_space.hpp"
