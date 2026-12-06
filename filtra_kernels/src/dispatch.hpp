// Port of filtra_kernels/src/dispatch.rs
//
// C++ deviation: `dispatch!` chooses the widest SIMD level that the CPU
// supports at run time. This port has a single scalar backend, so the macro
// becomes a plain pass-through.

/*
Rust source (filtra_kernels/src/dispatch.rs):
--------------------------------------------
// Like `fearless_simd::dispatch!`, but with fewer x86 copies of each kernel,
// which mostly add binary size: AVX-512 runs the AVX2 versions, since the
// kernels use 256-bit vectors, and SSE4.2 runs the SSE2 versions.
macro_rules! dispatch {
    ($simd:pat => $op:expr) => {{
        use fearless_simd::{Level, Simd};

        match Level::new() {
            ...
        }
    }};
}
*/

#pragma once

namespace filtra_kernels {

/// The single SIMD backend of this port. It stands in for the `simd` token of
/// `dispatch!`, which is passed to the kernels but not used by the scalars.
struct Simd {};

inline Simd simd() { return Simd{}; }

} // namespace filtra_kernels
