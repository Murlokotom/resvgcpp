// Port of filtra_kernels/src/lib.rs

/*
Rust source (filtra_kernels/src/lib.rs):
---------------------------------------
//! Filter effect kernels on premultiplied RGBA8 pixmaps.

mod alpha;
mod arithmetic;
mod blend;
mod blur;
mod color_matrix;
mod color_space;
mod component_transfer;
mod composite;
mod convolve_matrix;
mod dispatch;
mod displacement_map;
mod flood;
mod lighting;
mod merge;
mod morphology;
mod mul_q15;
mod offset;
mod pixmap;
mod simd;
mod tile;
mod turbulence;

pub use alpha::alpha;
pub use blend::blend;
pub use blur::gaussian_blur;
pub use color_matrix::color_matrix;
pub use color_space::convert;
pub use component_transfer::component_transfer;
pub use composite::composite;
pub use convolve_matrix::convolve_matrix;
pub use displacement_map::displacement_map;
pub use flood::flood;
pub use lighting::lighting;
pub use merge::merge;
pub use morphology::morphology;
pub use offset::offset;
pub use pixmap::{Source, Target};
pub use tile::tile;
pub use turbulence::turbulence;

pub use filtra_core::Convolution;
pub use filtra_core::Turbulence;
pub use filtra_core::{ColorSpace, IntRect};
pub use filtra_core::{Light, Lighting, Reflection};
pub use filtra_types as types;
*/

#pragma once

#include "alpha.hpp"
#include "arithmetic.hpp"
#include "blend.hpp"
#include "blur.hpp"
#include "color_matrix.hpp"
#include "color_space.hpp"
#include "component_transfer.hpp"
#include "composite.hpp"
#include "convolve_matrix.hpp"
#include "displacement_map.hpp"
#include "flood.hpp"
#include "lighting.hpp"
#include "merge.hpp"
#include "morphology.hpp"
#include "mul_q15.hpp"
#include "offset.hpp"
#include "pixmap.hpp"
#include "tile.hpp"
#include "turbulence.hpp"

namespace filtra_kernels {
namespace types = filtra_types;
}
