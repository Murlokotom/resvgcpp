// Port of zune-jpeg-0.5.15/src/idct/scalar.rs
//
// Faithful transcription: all arithmetic is `i32` with Rust's wrapping semantics
// (`wa`/`ws`/`wm`), and the shifts are arithmetic. Every `wrapping_*` in the Rust
// source maps to the corresponding helper below, so no signed-overflow UB can
// occur in C++.
#include "idct/scalar.hpp"

#include <algorithm>

namespace zune_jpeg::idct {

namespace {

// `x << n` on `i32` in C++ is UB on overflow, while Rust's `<<` on signed values
// is a well-defined bit shift (two's complement, no overflow check). Use the
// unsigned form and cast back so the bit pattern matches exactly.
inline int32_t shl(int32_t a, int n) {
    return static_cast<int32_t>(static_cast<uint32_t>(a) << n);
}

constexpr int32_t SCALE_BITS = 512 + 65536 + (128 << 17);

inline int32_t wa(int32_t a, int32_t b) {
    return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b));
}
inline int32_t ws(int32_t a, int32_t b) {
    return static_cast<int32_t>(static_cast<uint32_t>(a) - static_cast<uint32_t>(b));
}
inline int32_t wm(int32_t a, int32_t b) {
    return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b));
}

// `x >> n` for `i32`: arithmetic shift, implementation-defined but universally
// arithmetic on the toolchains used here; Rust's `>>` on `i32` is arithmetic too.
inline int32_t asr(int32_t a, int n) { return a >> n; }

// Multiply a number by 4096 (`f2f`).
inline int32_t f2f(float x) { return static_cast<int32_t>(x * 4096.0f + 0.5f); }

// Multiply a number by 4096 (`fsh`).
inline int32_t fsh(int32_t x) { return shl(x, 12); }

// `a.clamp(0, 255) as i16`.
inline int16_t clamp_u8(int32_t a) {
    return static_cast<int16_t>(std::clamp(a, 0, 255));
}

} // namespace

void idct_int_1x1(int32_t in_vector[64], int16_t* out_vector, size_t stride) {
    const int16_t coeff = clamp_u8(asr(wa(wa(in_vector[0], 4), 1024), 3));

    for (size_t k = 0; k < 8; ++k) out_vector[k] = coeff;
    for (size_t r = 0; r < 7; ++r) {
        out_vector += stride;
        for (size_t k = 0; k < 8; ++k) out_vector[k] = coeff;
    }
}

void idct_int(int32_t in_vector[64], int16_t* out_vector, size_t stride) {
    bool only_dc = true;
    for (size_t k = 1; k < 64; ++k) {
        if (in_vector[k] != 0) {
            only_dc = false;
            break;
        }
    }
    if (only_dc) {
        idct_int_1x1(in_vector, out_vector, stride);
        return;
    }

    // vertical pass
    for (size_t ptr = 0; ptr < 8; ++ptr) {
        int32_t p2 = in_vector[ptr + 16];
        int32_t p3 = in_vector[ptr + 48];

        int32_t p1 = wm(wa(p2, p3), 2217);

        int32_t t2 = wa(p1, wm(p3, -7567));
        int32_t t3 = wa(p1, wm(p2, 3135));

        p2 = in_vector[ptr];
        p3 = in_vector[32 + ptr];

        int32_t t0 = fsh(wa(p2, p3));
        int32_t t1 = fsh(ws(p2, p3));

        int32_t x0 = wa(wa(t0, t3), 512);
        int32_t x3 = wa(ws(t0, t3), 512);
        int32_t x1 = wa(wa(t1, t2), 512);
        int32_t x2 = wa(ws(t1, t2), 512);

        t0 = in_vector[ptr + 56];
        t1 = in_vector[ptr + 40];
        t2 = in_vector[ptr + 24];
        t3 = in_vector[ptr + 8];

        p3 = wa(t0, t2);
        int32_t p4 = wa(t1, t3);
        p1 = wa(t0, t3);
        p2 = wa(t1, t2);
        int32_t p5 = wm(wa(p3, p4), 4816);

        t0 = wm(t0, 1223);
        t1 = wm(t1, 8410);
        t2 = wm(t2, 12586);
        t3 = wm(t3, 6149);

        p1 = wa(p5, wm(p1, -3685));
        p2 = wa(p5, wm(p2, -10497));
        p3 = wm(p3, -8034);
        p4 = wm(p4, -1597);

        t3 = wa(t3, wa(p1, p4));
        t2 = wa(t2, wa(p2, p3));
        t1 = wa(t1, wa(p2, p4));
        t0 = wa(t0, wa(p1, p3));

        in_vector[ptr] = asr(ws(wa(x0, t3), 0), 10);
        in_vector[ptr + 8] = asr(ws(wa(x1, t2), 0), 10);
        in_vector[ptr + 16] = asr(ws(wa(x2, t1), 0), 10);
        in_vector[ptr + 24] = asr(ws(wa(x3, t0), 0), 10);
        in_vector[ptr + 32] = asr(ws(ws(x3, t0), 0), 10);
        in_vector[ptr + 40] = asr(ws(ws(x2, t1), 0), 10);
        in_vector[ptr + 48] = asr(ws(ws(x1, t2), 0), 10);
        in_vector[ptr + 56] = asr(ws(ws(x0, t3), 0), 10);
    }

    // horizontal pass
    size_t pos = 0;
    for (size_t i = 0; i < 64; i += 8) {
        int32_t p2 = in_vector[i + 2];
        int32_t p3 = in_vector[i + 6];

        int32_t p1 = wm(wa(p2, p3), 2217);
        int32_t t2 = wa(p1, wm(p3, -7567));
        int32_t t3 = wa(p1, wm(p2, 3135));

        p2 = in_vector[i];
        p3 = in_vector[i + 4];

        int32_t t0 = fsh(wa(p2, p3));
        int32_t t1 = fsh(ws(p2, p3));

        int32_t x0 = wa(wa(t0, t3), SCALE_BITS);
        int32_t x3 = wa(ws(t0, t3), SCALE_BITS);
        int32_t x1 = wa(wa(t1, t2), SCALE_BITS);
        int32_t x2 = wa(ws(t1, t2), SCALE_BITS);

        t0 = in_vector[i + 7];
        t1 = in_vector[i + 5];
        t2 = in_vector[i + 3];
        t3 = in_vector[i + 1];

        p3 = wa(t0, t2);
        int32_t p4 = wa(t1, t3);
        p1 = wa(t0, t3);
        p2 = wa(t1, t2);
        int32_t p5 = wm(wa(p3, p4), f2f(1.175875602f));

        t0 = wm(t0, 1223);
        t1 = wm(t1, 8410);
        t2 = wm(t2, 12586);
        t3 = wm(t3, 6149);

        p1 = wa(p5, wm(p1, -3685));
        p2 = wa(p5, wm(p2, -10497));
        p3 = wm(p3, -8034);
        p4 = wm(p4, -1597);

        t3 = wa(t3, wa(p1, p4));
        t2 = wa(t2, wa(p2, p3));
        t1 = wa(t1, wa(p2, p4));
        t0 = wa(t0, wa(p1, p3));

        // Rust writes into `out_vector[pos..pos+8]`, falling back to a scratch
        // buffer when the range is out of bounds ("to prevent some bad images
        // from crashing").
        int16_t tmp[8] = {0};
        int16_t* out = tmp;
        if (pos + 8 <= stride * 8) out = out_vector + pos;

        out[0] = clamp_u8(asr(wa(x0, t3), 17));
        out[1] = clamp_u8(asr(wa(x1, t2), 17));
        out[2] = clamp_u8(asr(wa(x2, t1), 17));
        out[3] = clamp_u8(asr(wa(x3, t0), 17));
        out[4] = clamp_u8(asr(ws(x3, t0), 17));
        out[5] = clamp_u8(asr(ws(x2, t1), 17));
        out[6] = clamp_u8(asr(ws(x1, t2), 17));
        out[7] = clamp_u8(asr(ws(x0, t3), 17));

        pos += stride;
    }
}

void idct4x4(int32_t in_vector[64], int16_t* out_vector, size_t stride) {
    size_t pos = 0;

    // vertical pass
    for (size_t ptr = 0; ptr < 4; ++ptr) {
        int32_t i0 = wa(fsh(in_vector[ptr]), 512);
        int32_t i2 = in_vector[ptr + 16];

        int32_t p1 = wm(i2, 2217);
        int32_t p3 = wm(i2, 5352);

        int32_t x0 = wa(i0, p3);
        int32_t x1 = wa(i0, p1);
        int32_t x2 = ws(i0, p1);
        int32_t x3 = ws(i0, p3);

        // odd part
        int32_t i4 = in_vector[ptr + 24];
        int32_t i3 = in_vector[ptr + 8];

        int32_t p5 = wm(wa(i4, i3), 4816);

        p1 = wa(p5, wm(i3, -3685));
        int32_t p2 = wa(p5, wm(i4, -10497));

        int32_t t3 = wa(p5, wm(i3, 867));
        int32_t t2 = wa(p5, wm(i4, -5945));

        int32_t t1 = wa(p2, wm(i3, -1597));
        int32_t t0 = wa(p1, wm(i4, -8034));

        in_vector[ptr] = asr(wa(x0, t3), 10);
        in_vector[ptr + 8] = asr(wa(x1, t2), 10);
        in_vector[ptr + 16] = asr(wa(x2, t1), 10);
        in_vector[ptr + 24] = asr(wa(x3, t0), 10);
        in_vector[ptr + 32] = asr(ws(x3, t0), 10);
        in_vector[ptr + 40] = asr(ws(x2, t1), 10);
        in_vector[ptr + 48] = asr(ws(x1, t2), 10);
        in_vector[ptr + 56] = asr(ws(x0, t3), 10);
    }

    // horizontal pass
    for (size_t row = 0; row < 8; ++row) {
        const size_t i = 8 * row;
        int32_t i2 = in_vector[i + 2];
        int32_t i0 = in_vector[i];

        int32_t t0 = wa(fsh(i0), SCALE_BITS);
        int32_t t2 = wm(i2, 2217);
        int32_t t3 = wm(i2, 5352);

        int32_t x0 = wa(t0, t3);
        int32_t x3 = ws(t0, t3);
        int32_t x1 = wa(t0, t2);
        int32_t x2 = ws(t0, t2);

        // odd part
        int32_t i3 = in_vector[i + 3];
        int32_t i1 = in_vector[i + 1];

        int32_t p5 = wm(wa(i3, i1), f2f(1.175875602f));

        int32_t p1 = wa(p5, wm(i1, -3685));
        int32_t p2 = wa(p5, wm(i3, -10497));

        t3 = wa(p5, wm(i1, 867));
        t2 = wa(p5, wm(i3, -5945));

        int32_t t1 = wa(p2, wm(i1, -1597));
        t0 = wa(p1, wm(i3, -8034));

        int16_t tmp[8] = {0};
        int16_t* out = tmp;
        if (pos + 8 <= stride * 8) out = out_vector + pos;

        out[0] = clamp_u8(asr(wa(x0, t3), 17));
        out[1] = clamp_u8(asr(wa(x1, t2), 17));
        out[2] = clamp_u8(asr(wa(x2, t1), 17));
        out[3] = clamp_u8(asr(wa(x3, t0), 17));
        out[4] = clamp_u8(asr(ws(x3, t0), 17));
        out[5] = clamp_u8(asr(ws(x2, t1), 17));
        out[6] = clamp_u8(asr(ws(x1, t2), 17));
        out[7] = clamp_u8(asr(ws(x0, t3), 17));

        pos += stride;
    }

    for (size_t k = 32; k < 36; ++k) in_vector[k] = 0;
    for (size_t k = 40; k < 44; ++k) in_vector[k] = 0;
    for (size_t k = 48; k < 52; ++k) in_vector[k] = 0;
    for (size_t k = 56; k < 60; ++k) in_vector[k] = 0;
}

} // namespace zune_jpeg::idct
