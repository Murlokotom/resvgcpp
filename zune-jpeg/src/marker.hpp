// Port of zune-jpeg-0.5.15/src/marker.rs

#pragma once

#include <cstdint>
#include <optional>

namespace zune_jpeg {

/// Port of `Marker`.
///
/// C++ deviation: Rust's `Marker::SOF(u8)` / `RST(u8)` / `APP(u8)` / `UNKNOWN(u8)`
/// payloads are modelled as a tag plus a `value` field, matching the port's
/// enum-with-payload convention.
struct Marker {
    enum class Kind { SOF, DHT, DAC, RST, SOI, EOI, SOS, DQT, DNL, DRI, APP, COM, UNKNOWN };

    Kind kind = Kind::UNKNOWN;
    uint8_t value = 0;

    static Marker sof(uint8_t n) { return {Kind::SOF, n}; }
    static Marker rst(uint8_t n) { return {Kind::RST, n}; }
    static Marker app(uint8_t n) { return {Kind::APP, n}; }
    static Marker unknown(uint8_t n) { return {Kind::UNKNOWN, n}; }
    static Marker plain(Kind k) { return {k, 0}; }

    /// Port of `Marker::from_u8`. Rust returns `Option<Marker>` but never `None`,
    /// so the port keeps the same shape for fidelity.
    static std::optional<Marker> from_u8(uint8_t n) {
        switch (n) {
            case 0xFE: return plain(Kind::COM);
            case 0xC0: return sof(0);
            case 0xC1: return sof(1);
            case 0xC2: return sof(2);
            case 0xC4: return plain(Kind::DHT);
            case 0xCC: return plain(Kind::DAC);
            case 0xD0: return rst(0);
            case 0xD1: return rst(1);
            case 0xD2: return rst(2);
            case 0xD3: return rst(3);
            case 0xD4: return rst(4);
            case 0xD5: return rst(5);
            case 0xD6: return rst(6);
            case 0xD7: return rst(7);
            case 0xD8: return plain(Kind::SOI);
            case 0xD9: return plain(Kind::EOI);
            case 0xDA: return plain(Kind::SOS);
            case 0xDB: return plain(Kind::DQT);
            case 0xDC: return plain(Kind::DNL);
            case 0xDD: return plain(Kind::DRI);
            case 0xE0: return app(0);
            case 0xE1: return app(1);
            case 0xE2: return app(2);
            case 0xED: return app(13);
            case 0xEE: return app(14);
            default: return unknown(n);
        }
    }

    bool operator==(const Marker& o) const { return kind == o.kind && value == o.value; }
};

} // namespace zune_jpeg
