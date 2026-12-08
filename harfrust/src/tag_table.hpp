// GENERATED FILE -- do not edit.
//
// Produced by resvgcpp/tools/gen-harfrust-tag-table.py from
// rust-libs/harfrust-0.16.1/src/tag_table.rs, which is itself
// `gen-tag-table.py` output from HarfBuzz.
//
// Two things are transcribed: `OPEN_TYPE_LANGUAGES`, the BCP 47 -> OpenType
// language-system mapping, and `tags_from_complex_language`, whose branches are
// a fixed set of shapes that are translated one for one.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "tag.hpp"

namespace harfrust::tag_table {

/// Port of `LangTag`: a BCP 47 language prefix and the OpenType
/// language-system tag it maps to.
struct LangTag {
    std::array<uint8_t, 4> language{};
    Tag tag;
};

/// Port of `OPEN_TYPE_LANGUAGES`, in the order the Rust table states.
inline constexpr std::array<LangTag, 1499> OPEN_TYPE_LANGUAGES = {{
    {{97, 97, 0, 0}, Tag::from_bytes("AFR ")},
    {{97, 97, 101, 0}, Tag::from_bytes("SQI ")},
    {{97, 97, 111, 0}, Tag::from_bytes("ARA ")},
    {{97, 97, 113, 0}, Tag::from_bytes("AAQ ")},
    {{97, 97, 116, 0}, Tag::from_bytes("SQI ")},
    {{97, 98, 0, 0}, Tag::from_bytes("ABK ")},
    {{97, 98, 104, 0}, Tag::from_bytes("ARA ")},
    {{97, 98, 113, 0}, Tag::from_bytes("ABA ")},
    {{97, 98, 115, 0}, Tag::from_bytes("CPP ")},
    {{97, 98, 118, 0}, Tag::from_bytes("ARA ")},
    {{97, 99, 102, 0}, Tag::from_bytes("FAN ")},
    {{97, 99, 102, 0}, Tag::from_bytes("CPP ")},
    {{97, 99, 104, 0}, Tag::from_bytes("ACH ")},
    {{97, 99, 109, 0}, Tag::from_bytes("ARA ")},
    {{97, 99, 113, 0}, Tag::from_bytes("ARA ")},
    {{97, 99, 114, 0}, Tag::from_bytes("ACR ")},
    {{97, 99, 114, 0}, Tag::from_bytes("MYN ")},
    {{97, 99, 119, 0}, Tag::from_bytes("ARA ")},
    {{97, 99, 120, 0}, Tag::from_bytes("ARA ")},
    {{97, 99, 121, 0}, Tag::from_bytes("ACY ")},
    {{97, 99, 121, 0}, Tag::from_bytes("ARA ")},
    {{97, 100, 97, 0}, Tag::from_bytes("DNG ")},
    {{97, 100, 102, 0}, Tag::from_bytes("ARA ")},
    {{97, 100, 112, 0}, Tag::from_bytes("DZN ")},
    {{97, 100, 121, 0}, Tag::from_bytes("ADY ")},
    {{97, 101, 98, 0}, Tag::from_bytes("ARA ")},
    {{97, 101, 99, 0}, Tag::from_bytes("ARA ")},
    {{97, 102, 0, 0}, Tag::from_bytes("AFK ")},
    {{97, 102, 98, 0}, Tag::from_bytes("ARA ")},
    {{97, 102, 115, 0}, Tag::from_bytes("CPP ")},
    {{97, 103, 117, 0}, Tag::from_bytes("MYN ")},
    {{97, 104, 103, 0}, Tag::from_bytes("AGW ")},
    {{97, 104, 116, 0}, Tag::from_bytes("ATH ")},
    {{97, 105, 103, 0}, Tag::from_bytes("CPP ")},
    {{97, 105, 105, 0}, Tag::from_bytes("SWA ")},
    {{97, 105, 105, 0}, Tag::from_bytes("SYR ")},
    {{97, 105, 111, 0}, Tag::from_bytes("AIO ")},
    {{97, 105, 119, 0}, Tag::from_bytes("ARI ")},
    {{97, 106, 112, 0}, Tag::from_bytes("ARA ")},
    {{97, 106, 116, 0}, Tag::from_bytes("ARA ")},
    {{97, 107, 0, 0}, Tag::from_bytes("AKA ")},
    {{97, 107, 98, 0}, Tag::from_bytes("AKB ")},
    {{97, 107, 98, 0}, Tag::from_bytes("BTK ")},
    {{97, 108, 110, 0}, Tag::from_bytes("SQI ")},
    {{97, 108, 115, 0}, Tag::from_bytes("SQI ")},
    {{97, 108, 116, 0}, Tag::from_bytes("ALT ")},
    {{97, 109, 0, 0}, Tag::from_bytes("AMH ")},
    {{97, 109, 102, 0}, Tag::from_bytes("HBN ")},
    {{97, 109, 119, 0}, Tag::from_bytes("SYR ")},
    {{97, 110, 0, 0}, Tag::from_bytes("ARG ")},
    {{97, 110, 103, 0}, Tag::from_bytes("ANG ")},
    {{97, 111, 97, 0}, Tag::from_bytes("CPP ")},
    {{97, 112, 97, 0}, Tag::from_bytes("ATH ")},
    {{97, 112, 99, 0}, Tag::from_bytes("ARA ")},
    {{97, 112, 100, 0}, Tag::from_bytes("ARA ")},
    {{97, 112, 106, 0}, Tag::from_bytes("ATH ")},
    {{97, 112, 107, 0}, Tag::from_bytes("ATH ")},
    {{97, 112, 108, 0}, Tag::from_bytes("ATH ")},
    {{97, 112, 109, 0}, Tag::from_bytes("ATH ")},
    {{97, 112, 119, 0}, Tag::from_bytes("ATH ")},
    {{97, 114, 0, 0}, Tag::from_bytes("ARA ")},
    {{97, 114, 98, 0}, Tag::from_bytes("ARA ")},
    {{97, 114, 110, 0}, Tag::from_bytes("MAP ")},
    {{97, 114, 113, 0}, Tag::from_bytes("ARA ")},
    {{97, 114, 115, 0}, Tag::from_bytes("ARA ")},
    {{97, 114, 121, 0}, Tag::from_bytes("MOR ")},
    {{97, 114, 121, 0}, Tag::from_bytes("ARA ")},
    {{97, 114, 122, 0}, Tag::from_bytes("ARA ")},
    {{97, 115, 0, 0}, Tag::from_bytes("ASM ")},
    {{97, 115, 116, 0}, Tag::from_bytes("AST ")},
    {{97, 116, 104, 0}, Tag::from_bytes("ATH ")},
    {{97, 116, 106, 0}, Tag::from_bytes("RCR ")},
    {{97, 116, 115, 0}, Tag::from_bytes("ATS ")},
    {{97, 116, 118, 0}, Tag::from_bytes("ALT ")},
    {{97, 117, 106, 0}, Tag::from_bytes("BBR ")},
    {{97, 117, 122, 0}, Tag::from_bytes("ARA ")},
    {{97, 118, 0, 0}, Tag::from_bytes("AVR ")},
    {{97, 118, 108, 0}, Tag::from_bytes("ARA ")},
    {{97, 118, 110, 0}, Tag::from_bytes("AVN ")},
    {{97, 119, 97, 0}, Tag::from_bytes("AWA ")},
    {{97, 121, 0, 0}, Tag::from_bytes("AYM ")},
    {{97, 121, 99, 0}, Tag::from_bytes("AYM ")},
    {{97, 121, 104, 0}, Tag::from_bytes("ARA ")},
    {{97, 121, 108, 0}, Tag::from_bytes("ARA ")},
    {{97, 121, 110, 0}, Tag::from_bytes("ARA ")},
    {{97, 121, 112, 0}, Tag::from_bytes("ARA ")},
    {{97, 121, 114, 0}, Tag::from_bytes("AYM ")},
    {{97, 122, 0, 0}, Tag::from_bytes("AZE ")},
    {{97, 122, 98, 0}, Tag::from_bytes("AZB ")},
    {{97, 122, 98, 0}, Tag::from_bytes("AZE ")},
    {{97, 122, 100, 0}, Tag::from_bytes("NAH ")},
    {{97, 122, 106, 0}, Tag::from_bytes("AZE ")},
    {{97, 122, 110, 0}, Tag::from_bytes("NAH ")},
    {{97, 122, 122, 0}, Tag::from_bytes("NAH ")},
    {{98, 97, 0, 0}, Tag::from_bytes("BSH ")},
    {{98, 97, 100, 0}, Tag::from_bytes("BAD0")},
    {{98, 97, 104, 0}, Tag::from_bytes("CPP ")},
    {{98, 97, 105, 0}, Tag::from_bytes("BML ")},
    {{98, 97, 108, 0}, Tag::from_bytes("BLI ")},
    {{98, 97, 110, 0}, Tag::from_bytes("BAN ")},
    {{98, 97, 114, 0}, Tag::from_bytes("BAR ")},
    {{98, 98, 99, 0}, Tag::from_bytes("BBC ")},
    {{98, 98, 99, 0}, Tag::from_bytes("BTK ")},
    {{98, 98, 106, 0}, Tag::from_bytes("BML ")},
    {{98, 98, 112, 0}, Tag::from_bytes("BAD0")},
    {{98, 98, 122, 0}, Tag::from_bytes("ARA ")},
    {{98, 99, 99, 0}, Tag::from_bytes("BLI ")},
    {{98, 99, 105, 0}, Tag::from_bytes("BAU ")},
    {{98, 99, 108, 0}, Tag::from_bytes("BIK ")},
    {{98, 99, 113, 0}, Tag::from_bytes("BCH ")},
    {{98, 99, 114, 0}, Tag::from_bytes("ATH ")},
    {{98, 100, 99, 0}, Tag::from_bytes("BDC ")},
    {{98, 100, 121, 0}, Tag::from_bytes("BDY ")},
    {{98, 101, 0, 0}, Tag::from_bytes("BEL ")},
    {{98, 101, 97, 0}, Tag::from_bytes("ATH ")},
    {{98, 101, 98, 0}, Tag::from_bytes("BTI ")},
    {{98, 101, 109, 0}, Tag::from_bytes("BEM ")},
    {{98, 101, 114, 0}, Tag::from_bytes("BBR ")},
    {{98, 101, 119, 0}, Tag::from_bytes("CPP ")},
    {{98, 102, 108, 0}, Tag::from_bytes("BAD0")},
    {{98, 102, 113, 0}, Tag::from_bytes("BAD ")},
    {{98, 102, 116, 0}, Tag::from_bytes("BLT ")},
    {{98, 102, 117, 0}, Tag::from_bytes("LAH ")},
    {{98, 102, 121, 0}, Tag::from_bytes("BAG ")},
    {{98, 103, 0, 0}, Tag::from_bytes("BGR ")},
    {{98, 103, 99, 0}, Tag::from_bytes("BGC ")},
    {{98, 103, 110, 0}, Tag::from_bytes("BLI ")},
    {{98, 103, 112, 0}, Tag::from_bytes("BLI ")},
    {{98, 103, 113, 0}, Tag::from_bytes("BGQ ")},
    {{98, 103, 113, 0}, Tag::from_bytes("RAJ ")},
    {{98, 103, 114, 0}, Tag::from_bytes("QIN ")},
    {{98, 104, 98, 0}, Tag::from_bytes("BHI ")},
    {{98, 104, 105, 0}, Tag::from_bytes("BHI ")},
    {{98, 104, 107, 0}, Tag::from_bytes("BIK ")},
    {{98, 104, 111, 0}, Tag::from_bytes("BHO ")},
    {{98, 104, 114, 0}, Tag::from_bytes("MLG ")},
    {{98, 105, 0, 0}, Tag::from_bytes("BIS ")},
    {{98, 105, 0, 0}, Tag::from_bytes("CPP ")},
    {{98, 105, 107, 0}, Tag::from_bytes("BIK ")},
    {{98, 105, 110, 0}, Tag::from_bytes("EDO ")},
    {{98, 105, 117, 0}, Tag::from_bytes("QIN ")},
    {{98, 106, 106, 0}, Tag::from_bytes("BJJ ")},
    {{98, 106, 110, 0}, Tag::from_bytes("MLY ")},
    {{98, 106, 111, 0}, Tag::from_bytes("BAD0")},
    {{98, 106, 113, 0}, Tag::from_bytes("MLG ")},
    {{98, 106, 115, 0}, Tag::from_bytes("CPP ")},
    {{98, 106, 116, 0}, Tag::from_bytes("BLN ")},
    {{98, 107, 111, 0}, Tag::from_bytes("BML ")},
    {{98, 108, 97, 0}, Tag::from_bytes("BKF ")},
    {{98, 108, 101, 0}, Tag::from_bytes("BLN ")},
    {{98, 108, 103, 0}, Tag::from_bytes("IBA ")},
    {{98, 108, 107, 0}, Tag::from_bytes("BLK ")},
    {{98, 108, 107, 0}, Tag::from_bytes("KRN ")},
    {{98, 108, 110, 0}, Tag::from_bytes("BIK ")},
    {{98, 109, 0, 0}, Tag::from_bytes("BMB ")},
    {{98, 109, 109, 0}, Tag::from_bytes("MLG ")},
    {{98, 110, 0, 0}, Tag::from_bytes("BEN ")},
    {{98, 111, 0, 0}, Tag::from_bytes("TIB ")},
    {{98, 112, 100, 0}, Tag::from_bytes("BAD0")},
    {{98, 112, 108, 0}, Tag::from_bytes("CPP ")},
    {{98, 112, 113, 0}, Tag::from_bytes("CPP ")},
    {{98, 112, 121, 0}, Tag::from_bytes("BPY ")},
    {{98, 113, 105, 0}, Tag::from_bytes("LRC ")},
    {{98, 113, 107, 0}, Tag::from_bytes("BAD0")},
    {{98, 114, 0, 0}, Tag::from_bytes("BRE ")},
    {{98, 114, 97, 0}, Tag::from_bytes("BRI ")},
    {{98, 114, 99, 0}, Tag::from_bytes("CPP ")},
    {{98, 114, 104, 0}, Tag::from_bytes("BRH ")},
    {{98, 114, 120, 0}, Tag::from_bytes("BRX ")},
    {{98, 115, 0, 0}, Tag::from_bytes("BOS ")},
    {{98, 115, 107, 0}, Tag::from_bytes("BSK ")},
    {{98, 116, 98, 0}, Tag::from_bytes("BTI ")},
    {{98, 116, 100, 0}, Tag::from_bytes("BTD ")},
    {{98, 116, 100, 0}, Tag::from_bytes("BTK ")},
    {{98, 116, 106, 0}, Tag::from_bytes("MLY ")},
    {{98, 116, 107, 0}, Tag::from_bytes("BTK ")},
    {{98, 116, 109, 0}, Tag::from_bytes("BTM ")},
    {{98, 116, 109, 0}, Tag::from_bytes("BTK ")},
    {{98, 116, 111, 0}, Tag::from_bytes("BIK ")},
    {{98, 116, 115, 0}, Tag::from_bytes("BTS ")},
    {{98, 116, 115, 0}, Tag::from_bytes("BTK ")},
    {{98, 116, 120, 0}, Tag::from_bytes("BTX ")},
    {{98, 116, 120, 0}, Tag::from_bytes("BTK ")},
    {{98, 116, 122, 0}, Tag::from_bytes("BTZ ")},
    {{98, 116, 122, 0}, Tag::from_bytes("BTK ")},
    {{98, 117, 103, 0}, Tag::from_bytes("BUG ")},
    {{98, 117, 109, 0}, Tag::from_bytes("BTI ")},
    {{98, 118, 101, 0}, Tag::from_bytes("MLY ")},
    {{98, 118, 117, 0}, Tag::from_bytes("MLY ")},
    {{98, 119, 101, 0}, Tag::from_bytes("KRN ")},
    {{98, 120, 107, 0}, Tag::from_bytes("LUH ")},
    {{98, 120, 111, 0}, Tag::from_bytes("CPP ")},
    {{98, 120, 112, 0}, Tag::from_bytes("BTI ")},
    {{98, 120, 114, 0}, Tag::from_bytes("RBU ")},
    {{98, 121, 110, 0}, Tag::from_bytes("BIL ")},
    {{98, 121, 118, 0}, Tag::from_bytes("BYV ")},
    {{98, 121, 118, 0}, Tag::from_bytes("BML ")},
    {{98, 122, 99, 0}, Tag::from_bytes("MLG ")},
    {{98, 122, 106, 0}, Tag::from_bytes("CPP ")},
    {{98, 122, 107, 0}, Tag::from_bytes("CPP ")},
    {{99, 97, 0, 0}, Tag::from_bytes("CAT ")},
    {{99, 97, 97, 0}, Tag::from_bytes("MYN ")},
    {{99, 97, 99, 0}, Tag::from_bytes("MYN ")},
    {{99, 97, 102, 0}, Tag::from_bytes("CRR ")},
    {{99, 97, 102, 0}, Tag::from_bytes("ATH ")},
    {{99, 97, 107, 0}, Tag::from_bytes("CAK ")},
    {{99, 97, 107, 0}, Tag::from_bytes("MYN ")},
    {{99, 97, 121, 0}, Tag::from_bytes("CAY ")},
    {{99, 98, 103, 0}, Tag::from_bytes("CBG ")},
    {{99, 98, 107, 0}, Tag::from_bytes("CBK ")},
    {{99, 98, 107, 0}, Tag::from_bytes("CPP ")},
    {{99, 98, 108, 0}, Tag::from_bytes("QIN ")},
    {{99, 99, 108, 0}, Tag::from_bytes("CPP ")},
    {{99, 99, 109, 0}, Tag::from_bytes("CPP ")},
    {{99, 99, 111, 0}, Tag::from_bytes("CCHN")},
    {{99, 99, 113, 0}, Tag::from_bytes("ARK ")},
    {{99, 100, 111, 0}, Tag::from_bytes("ZHS ")},
    {{99, 101, 0, 0}, Tag::from_bytes("CHE ")},
    {{99, 101, 98, 0}, Tag::from_bytes("CEB ")},
    {{99, 101, 107, 0}, Tag::from_bytes("QIN ")},
    {{99, 101, 121, 0}, Tag::from_bytes("QIN ")},
    {{99, 102, 109, 0}, Tag::from_bytes("HAL ")},
    {{99, 102, 109, 0}, Tag::from_bytes("QIN ")},
    {{99, 103, 103, 0}, Tag::from_bytes("CGG ")},
    {{99, 104, 0, 0}, Tag::from_bytes("CHA ")},
    {{99, 104, 102, 0}, Tag::from_bytes("MYN ")},
    {{99, 104, 106, 0}, Tag::from_bytes("CCHN")},
    {{99, 104, 107, 0}, Tag::from_bytes("CHK0")},
    {{99, 104, 109, 0}, Tag::from_bytes("HMA ")},
    {{99, 104, 109, 0}, Tag::from_bytes("LMA ")},
    {{99, 104, 110, 0}, Tag::from_bytes("CPP ")},
    {{99, 104, 111, 0}, Tag::from_bytes("CHO ")},
    {{99, 104, 112, 0}, Tag::from_bytes("CHP ")},
    {{99, 104, 112, 0}, Tag::from_bytes("SAY ")},
    {{99, 104, 112, 0}, Tag::from_bytes("ATH ")},
    {{99, 104, 113, 0}, Tag::from_bytes("CCHN")},
    {{99, 104, 114, 0}, Tag::from_bytes("CHR ")},
    {{99, 104, 121, 0}, Tag::from_bytes("CHY ")},
    {{99, 104, 122, 0}, Tag::from_bytes("CCHN")},
    {{99, 105, 119, 0}, Tag::from_bytes("OJB ")},
    {{99, 106, 97, 0}, Tag::from_bytes("CJA ")},
    {{99, 106, 109, 0}, Tag::from_bytes("CJM ")},
    {{99, 106, 121, 0}, Tag::from_bytes("ZHS ")},
    {{99, 107, 97, 0}, Tag::from_bytes("QIN ")},
    {{99, 107, 98, 0}, Tag::from_bytes("KUR ")},
    {{99, 107, 110, 0}, Tag::from_bytes("QIN ")},
    {{99, 107, 115, 0}, Tag::from_bytes("CPP ")},
    {{99, 107, 116, 0}, Tag::from_bytes("CHK ")},
    {{99, 107, 122, 0}, Tag::from_bytes("MYN ")},
    {{99, 108, 99, 0}, Tag::from_bytes("ATH ")},
    {{99, 108, 100, 0}, Tag::from_bytes("SYR ")},
    {{99, 108, 101, 0}, Tag::from_bytes("CCHN")},
    {{99, 108, 106, 0}, Tag::from_bytes("QIN ")},
    {{99, 108, 115, 0}, Tag::from_bytes("SAN ")},
    {{99, 108, 116, 0}, Tag::from_bytes("QIN ")},
    {{99, 109, 105, 0}, Tag::from_bytes("CMI ")},
    {{99, 109, 110, 0}, Tag::from_bytes("ZHS ")},
    {{99, 109, 114, 0}, Tag::from_bytes("QIN ")},
    {{99, 110, 98, 0}, Tag::from_bytes("QIN ")},
    {{99, 110, 104, 0}, Tag::from_bytes("QIN ")},
    {{99, 110, 107, 0}, Tag::from_bytes("QIN ")},
    {{99, 110, 108, 0}, Tag::from_bytes("CCHN")},
    {{99, 110, 112, 0}, Tag::from_bytes("ZHS ")},
    {{99, 110, 114, 0}, Tag::from_bytes("SRB ")},
    {{99, 110, 116, 0}, Tag::from_bytes("CCHN")},
    {{99, 110, 117, 0}, Tag::from_bytes("BBR ")},
    {{99, 110, 119, 0}, Tag::from_bytes("QIN ")},
    {{99, 111, 0, 0}, Tag::from_bytes("COS ")},
    {{99, 111, 97, 0}, Tag::from_bytes("MLY ")},
    {{99, 111, 98, 0}, Tag::from_bytes("MYN ")},
    {{99, 111, 111, 0}, Tag::from_bytes("COO ")},
    {{99, 111, 112, 0}, Tag::from_bytes("COP ")},
    {{99, 111, 113, 0}, Tag::from_bytes("ATH ")},
    {{99, 112, 97, 0}, Tag::from_bytes("CCHN")},
    {{99, 112, 101, 0}, Tag::from_bytes("CPP ")},
    {{99, 112, 102, 0}, Tag::from_bytes("CPP ")},
    {{99, 112, 105, 0}, Tag::from_bytes("CPP ")},
    {{99, 112, 112, 0}, Tag::from_bytes("CPP ")},
    {{99, 112, 120, 0}, Tag::from_bytes("ZHS ")},
    {{99, 113, 100, 0}, Tag::from_bytes("HMN ")},
    {{99, 113, 117, 0}, Tag::from_bytes("QUH ")},
    {{99, 113, 117, 0}, Tag::from_bytes("QUZ ")},
    {{99, 114, 0, 0}, Tag::from_bytes("CRE ")},
    {{99, 114, 104, 0}, Tag::from_bytes("CRT ")},
    {{99, 114, 105, 0}, Tag::from_bytes("CPP ")},
    {{99, 114, 106, 0}, Tag::from_bytes("ECR ")},
    {{99, 114, 106, 0}, Tag::from_bytes("YCR ")},
    {{99, 114, 106, 0}, Tag::from_bytes("CRE ")},
    {{99, 114, 107, 0}, Tag::from_bytes("WCR ")},
    {{99, 114, 107, 0}, Tag::from_bytes("YCR ")},
    {{99, 114, 107, 0}, Tag::from_bytes("CRE ")},
    {{99, 114, 108, 0}, Tag::from_bytes("ECR ")},
    {{99, 114, 108, 0}, Tag::from_bytes("YCR ")},
    {{99, 114, 108, 0}, Tag::from_bytes("CRE ")},
    {{99, 114, 109, 0}, Tag::from_bytes("MCR ")},
    {{99, 114, 109, 0}, Tag::from_bytes("LCR ")},
    {{99, 114, 109, 0}, Tag::from_bytes("CRE ")},
    {{99, 114, 112, 0}, Tag::from_bytes("CPP ")},
    {{99, 114, 115, 0}, Tag::from_bytes("CPP ")},
    {{99, 114, 120, 0}, Tag::from_bytes("CRR ")},
    {{99, 114, 120, 0}, Tag::from_bytes("ATH ")},
    {{99, 115, 0, 0}, Tag::from_bytes("CSY ")},
    {{99, 115, 97, 0}, Tag::from_bytes("CCHN")},
    {{99, 115, 98, 0}, Tag::from_bytes("CSB ")},
    {{99, 115, 104, 0}, Tag::from_bytes("QIN ")},
    {{99, 115, 106, 0}, Tag::from_bytes("QIN ")},
    {{99, 115, 111, 0}, Tag::from_bytes("CCHN")},
    {{99, 115, 112, 0}, Tag::from_bytes("ZHS ")},
    {{99, 115, 118, 0}, Tag::from_bytes("QIN ")},
    {{99, 115, 119, 0}, Tag::from_bytes("NCR ")},
    {{99, 115, 119, 0}, Tag::from_bytes("NHC ")},
    {{99, 115, 119, 0}, Tag::from_bytes("CRE ")},
    {{99, 115, 121, 0}, Tag::from_bytes("QIN ")},
    {{99, 116, 99, 0}, Tag::from_bytes("ATH ")},
    {{99, 116, 100, 0}, Tag::from_bytes("QIN ")},
    {{99, 116, 101, 0}, Tag::from_bytes("CCHN")},
    {{99, 116, 103, 0}, Tag::from_bytes("CTG ")},
    {{99, 116, 104, 0}, Tag::from_bytes("QIN ")},
    {{99, 116, 108, 0}, Tag::from_bytes("CCHN")},
    {{99, 116, 111, 0}, Tag::from_bytes("CTO ")},
    {{99, 116, 115, 0}, Tag::from_bytes("BIK ")},
    {{99, 116, 116, 0}, Tag::from_bytes("CTT ")},
    {{99, 116, 117, 0}, Tag::from_bytes("MYN ")},
    {{99, 117, 0, 0}, Tag::from_bytes("CSL ")},
    {{99, 117, 99, 0}, Tag::from_bytes("CCHN")},
    {{99, 117, 107, 0}, Tag::from_bytes("CUK ")},
    {{99, 118, 0, 0}, Tag::from_bytes("CHU ")},
    {{99, 118, 110, 0}, Tag::from_bytes("CCHN")},
    {{99, 119, 100, 0}, Tag::from_bytes("DCR ")},
    {{99, 119, 100, 0}, Tag::from_bytes("TCR ")},
    {{99, 119, 100, 0}, Tag::from_bytes("CRE ")},
    {{99, 121, 0, 0}, Tag::from_bytes("WEL ")},
    {{99, 122, 104, 0}, Tag::from_bytes("ZHS ")},
    {{99, 122, 111, 0}, Tag::from_bytes("ZHS ")},
    {{99, 122, 116, 0}, Tag::from_bytes("QIN ")},
    {{100, 97, 0, 0}, Tag::from_bytes("DAN ")},
    {{100, 97, 103, 0}, Tag::from_bytes("DAG ")},
    {{100, 97, 111, 0}, Tag::from_bytes("QIN ")},
    {{100, 97, 112, 0}, Tag::from_bytes("NIS ")},
    {{100, 97, 114, 0}, Tag::from_bytes("DAR ")},
    {{100, 97, 120, 0}, Tag::from_bytes("DAX ")},
    {{100, 99, 114, 0}, Tag::from_bytes("CPP ")},
    {{100, 101, 0, 0}, Tag::from_bytes("DEU ")},
    {{100, 101, 110, 0}, Tag::from_bytes("SLA ")},
    {{100, 101, 110, 0}, Tag::from_bytes("ATH ")},
    {{100, 101, 112, 0}, Tag::from_bytes("CPP ")},
    {{100, 103, 111, 0}, Tag::from_bytes("DGO ")},
    {{100, 103, 111, 0}, Tag::from_bytes("DGR ")},
    {{100, 103, 114, 0}, Tag::from_bytes("ATH ")},
    {{100, 104, 100, 0}, Tag::from_bytes("MAW ")},
    {{100, 104, 103, 0}, Tag::from_bytes("DHG ")},
    {{100, 105, 98, 0}, Tag::from_bytes("DNK ")},
    {{100, 105, 107, 0}, Tag::from_bytes("DNK ")},
    {{100, 105, 110, 0}, Tag::from_bytes("DNK ")},
    {{100, 105, 112, 0}, Tag::from_bytes("DNK ")},
    {{100, 105, 113, 0}, Tag::from_bytes("DIQ ")},
    {{100, 105, 113, 0}, Tag::from_bytes("ZZA ")},
    {{100, 105, 119, 0}, Tag::from_bytes("DNK ")},
    {{100, 106, 101, 0}, Tag::from_bytes("DJR ")},
    {{100, 106, 107, 0}, Tag::from_bytes("CPP ")},
    {{100, 106, 114, 0}, Tag::from_bytes("DJR0")},
    {{100, 107, 115, 0}, Tag::from_bytes("DNK ")},
    {{100, 110, 103, 0}, Tag::from_bytes("DUN ")},
    {{100, 110, 106, 0}, Tag::from_bytes("DNJ ")},
    {{100, 111, 105, 0}, Tag::from_bytes("DGR ")},
    {{100, 114, 104, 0}, Tag::from_bytes("MNG ")},
    {{100, 114, 119, 0}, Tag::from_bytes("DRI ")},
    {{100, 114, 119, 0}, Tag::from_bytes("FAR ")},
    {{100, 115, 98, 0}, Tag::from_bytes("LSB ")},
    {{100, 116, 121, 0}, Tag::from_bytes("NEP ")},
    {{100, 117, 106, 0}, Tag::from_bytes("DUJ ")},
    {{100, 117, 112, 0}, Tag::from_bytes("MLY ")},
    {{100, 118, 0, 0}, Tag::from_bytes("DIV ")},
    {{100, 118, 0, 0}, Tag::from_bytes("DHV ")},
    {{100, 119, 107, 0}, Tag::from_bytes("KUI ")},
    {{100, 119, 117, 0}, Tag::from_bytes("DUJ ")},
    {{100, 119, 121, 0}, Tag::from_bytes("DUJ ")},
    {{100, 121, 117, 0}, Tag::from_bytes("JUL ")},
    {{100, 122, 0, 0}, Tag::from_bytes("DZN ")},
    {{101, 101, 0, 0}, Tag::from_bytes("EWE ")},
    {{101, 102, 105, 0}, Tag::from_bytes("EFI ")},
    {{101, 107, 107, 0}, Tag::from_bytes("ETI ")},
    {{101, 107, 121, 0}, Tag::from_bytes("KRN ")},
    {{101, 108, 0, 0}, Tag::from_bytes("ELL ")},
    {{101, 109, 107, 0}, Tag::from_bytes("EMK ")},
    {{101, 109, 107, 0}, Tag::from_bytes("MNK ")},
    {{101, 109, 112, 0}, Tag::from_bytes("EMP ")},
    {{101, 109, 121, 0}, Tag::from_bytes("MYN ")},
    {{101, 110, 0, 0}, Tag::from_bytes("ENG ")},
    {{101, 110, 98, 0}, Tag::from_bytes("KAL ")},
    {{101, 110, 102, 0}, Tag::from_bytes("FNE ")},
    {{101, 110, 104, 0}, Tag::from_bytes("TNE ")},
    {{101, 111, 0, 0}, Tag::from_bytes("NTO ")},
    {{101, 115, 0, 0}, Tag::from_bytes("ESP ")},
    {{101, 115, 103, 0}, Tag::from_bytes("GON ")},
    {{101, 115, 105, 0}, Tag::from_bytes("IPK ")},
    {{101, 115, 107, 0}, Tag::from_bytes("IPK ")},
    {{101, 115, 117, 0}, Tag::from_bytes("ESU ")},
    {{101, 116, 0, 0}, Tag::from_bytes("ETI ")},
    {{101, 116, 111, 0}, Tag::from_bytes("BTI ")},
    {{101, 117, 0, 0}, Tag::from_bytes("EUQ ")},
    {{101, 118, 101, 0}, Tag::from_bytes("EVN ")},
    {{101, 118, 110, 0}, Tag::from_bytes("EVK ")},
    {{101, 119, 111, 0}, Tag::from_bytes("BTI ")},
    {{101, 121, 111, 0}, Tag::from_bytes("KAL ")},
    {{102, 97, 0, 0}, Tag::from_bytes("FAR ")},
    {{102, 97, 98, 0}, Tag::from_bytes("CPP ")},
    {{102, 97, 110, 0}, Tag::from_bytes("FAN0")},
    {{102, 97, 110, 0}, Tag::from_bytes("BTI ")},
    {{102, 97, 116, 0}, Tag::from_bytes("FAT ")},
    {{102, 97, 116, 0}, Tag::from_bytes("AKA ")},
    {{102, 98, 108, 0}, Tag::from_bytes("BIK ")},
    {{102, 102, 0, 0}, Tag::from_bytes("FUL ")},
    {{102, 102, 109, 0}, Tag::from_bytes("FUL ")},
    {{102, 105, 0, 0}, Tag::from_bytes("FIN ")},
    {{102, 105, 108, 0}, Tag::from_bytes("PIL ")},
    {{102, 106, 0, 0}, Tag::from_bytes("FJI ")},
    {{102, 108, 109, 0}, Tag::from_bytes("HAL ")},
    {{102, 108, 109, 0}, Tag::from_bytes("QIN ")},
    {{102, 109, 112, 0}, Tag::from_bytes("FMP ")},
    {{102, 109, 112, 0}, Tag::from_bytes("BML ")},
    {{102, 110, 103, 0}, Tag::from_bytes("CPP ")},
    {{102, 111, 0, 0}, Tag::from_bytes("FOS ")},
    {{102, 111, 110, 0}, Tag::from_bytes("FON ")},
    {{102, 112, 101, 0}, Tag::from_bytes("CPP ")},
    {{102, 114, 0, 0}, Tag::from_bytes("FRA ")},
    {{102, 114, 99, 0}, Tag::from_bytes("FRC ")},
    {{102, 114, 112, 0}, Tag::from_bytes("FRP ")},
    {{102, 117, 98, 0}, Tag::from_bytes("FUL ")},
    {{102, 117, 99, 0}, Tag::from_bytes("FUL ")},
    {{102, 117, 101, 0}, Tag::from_bytes("FUL ")},
    {{102, 117, 102, 0}, Tag::from_bytes("FTA ")},
    {{102, 117, 102, 0}, Tag::from_bytes("FUL ")},
    {{102, 117, 104, 0}, Tag::from_bytes("FUL ")},
    {{102, 117, 105, 0}, Tag::from_bytes("FUL ")},
    {{102, 117, 113, 0}, Tag::from_bytes("FUL ")},
    {{102, 117, 114, 0}, Tag::from_bytes("FRL ")},
    {{102, 117, 118, 0}, Tag::from_bytes("FUV ")},
    {{102, 117, 118, 0}, Tag::from_bytes("FUL ")},
    {{102, 121, 0, 0}, Tag::from_bytes("FRI ")},
    {{103, 97, 0, 0}, Tag::from_bytes("IRI ")},
    {{103, 97, 0, 0}, Tag::from_bytes("IRT ")},
    {{103, 97, 97, 0}, Tag::from_bytes("GAD ")},
    {{103, 97, 99, 0}, Tag::from_bytes("CPP ")},
    {{103, 97, 103, 0}, Tag::from_bytes("GAG ")},
    {{103, 97, 110, 0}, Tag::from_bytes("ZHS ")},
    {{103, 97, 120, 0}, Tag::from_bytes("ORO ")},
    {{103, 97, 122, 0}, Tag::from_bytes("ORO ")},
    {{103, 98, 109, 0}, Tag::from_bytes("GAW ")},
    {{103, 99, 101, 0}, Tag::from_bytes("ATH ")},
    {{103, 99, 102, 0}, Tag::from_bytes("CPP ")},
    {{103, 99, 108, 0}, Tag::from_bytes("CPP ")},
    {{103, 99, 114, 0}, Tag::from_bytes("CPP ")},
    {{103, 100, 0, 0}, Tag::from_bytes("GAE ")},
    {{103, 100, 97, 0}, Tag::from_bytes("RAJ ")},
    {{103, 101, 122, 0}, Tag::from_bytes("GEZ ")},
    {{103, 103, 111, 0}, Tag::from_bytes("GON ")},
    {{103, 104, 97, 0}, Tag::from_bytes("BBR ")},
    {{103, 104, 99, 0}, Tag::from_bytes("IRT ")},
    {{103, 104, 107, 0}, Tag::from_bytes("KRN ")},
    {{103, 104, 111, 0}, Tag::from_bytes("BBR ")},
    {{103, 105, 98, 0}, Tag::from_bytes("CPP ")},
    {{103, 105, 104, 0}, Tag::from_bytes("GIH ")},
    {{103, 105, 108, 0}, Tag::from_bytes("GIL0")},
    {{103, 106, 117, 0}, Tag::from_bytes("RAJ ")},
    {{103, 107, 112, 0}, Tag::from_bytes("GKP ")},
    {{103, 107, 112, 0}, Tag::from_bytes("KPL ")},
    {{103, 108, 0, 0}, Tag::from_bytes("GAL ")},
    {{103, 108, 100, 0}, Tag::from_bytes("NAN ")},
    {{103, 108, 107, 0}, Tag::from_bytes("GLK ")},
    {{103, 110, 0, 0}, Tag::from_bytes("GUA ")},
    {{103, 110, 98, 0}, Tag::from_bytes("QIN ")},
    {{103, 110, 110, 0}, Tag::from_bytes("GNN ")},
    {{103, 110, 111, 0}, Tag::from_bytes("GON ")},
    {{103, 110, 119, 0}, Tag::from_bytes("GUA ")},
    {{103, 111, 103, 0}, Tag::from_bytes("GOG ")},
    {{103, 111, 109, 0}, Tag::from_bytes("KOK ")},
    {{103, 111, 110, 0}, Tag::from_bytes("GON ")},
    {{103, 111, 113, 0}, Tag::from_bytes("CPP ")},
    {{103, 111, 120, 0}, Tag::from_bytes("BAD0")},
    {{103, 112, 101, 0}, Tag::from_bytes("CPP ")},
    {{103, 114, 114, 0}, Tag::from_bytes("BBR ")},
    {{103, 114, 116, 0}, Tag::from_bytes("GRO ")},
    {{103, 114, 117, 0}, Tag::from_bytes("SOG ")},
    {{103, 115, 119, 0}, Tag::from_bytes("ALS ")},
    {{103, 117, 0, 0}, Tag::from_bytes("GUJ ")},
    {{103, 117, 99, 0}, Tag::from_bytes("GUC ")},
    {{103, 117, 102, 0}, Tag::from_bytes("GUF ")},
    {{103, 117, 103, 0}, Tag::from_bytes("GUA ")},
    {{103, 117, 105, 0}, Tag::from_bytes("GUA ")},
    {{103, 117, 107, 0}, Tag::from_bytes("GMZ ")},
    {{103, 117, 108, 0}, Tag::from_bytes("CPP ")},
    {{103, 117, 110, 0}, Tag::from_bytes("GUA ")},
    {{103, 117, 122, 0}, Tag::from_bytes("GUZ ")},
    {{103, 118, 0, 0}, Tag::from_bytes("MNX ")},
    {{103, 119, 105, 0}, Tag::from_bytes("ATH ")},
    {{103, 121, 110, 0}, Tag::from_bytes("CPP ")},
    {{104, 97, 0, 0}, Tag::from_bytes("HAU ")},
    {{104, 97, 97, 0}, Tag::from_bytes("ATH ")},
    {{104, 97, 101, 0}, Tag::from_bytes("ORO ")},
    {{104, 97, 105, 0}, Tag::from_bytes("HAI0")},
    {{104, 97, 107, 0}, Tag::from_bytes("ZHS ")},
    {{104, 97, 114, 0}, Tag::from_bytes("HRI ")},
    {{104, 97, 119, 0}, Tag::from_bytes("HAW ")},
    {{104, 97, 120, 0}, Tag::from_bytes("HAI0")},
    {{104, 97, 121, 0}, Tag::from_bytes("HAY ")},
    {{104, 97, 122, 0}, Tag::from_bytes("HAZ ")},
    {{104, 99, 97, 0}, Tag::from_bytes("CPP ")},
    {{104, 100, 110, 0}, Tag::from_bytes("HAI0")},
    {{104, 101, 0, 0}, Tag::from_bytes("IWR ")},
    {{104, 101, 97, 0}, Tag::from_bytes("HMN ")},
    {{104, 101, 105, 0}, Tag::from_bytes("HEI ")},
    {{104, 105, 0, 0}, Tag::from_bytes("HIN ")},
    {{104, 105, 108, 0}, Tag::from_bytes("HIL ")},
    {{104, 106, 105, 0}, Tag::from_bytes("MLY ")},
    {{104, 108, 116, 0}, Tag::from_bytes("QIN ")},
    {{104, 109, 97, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 99, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 100, 0}, Tag::from_bytes("HMD ")},
    {{104, 109, 100, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 101, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 103, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 104, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 105, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 106, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 108, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 109, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 110, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 112, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 113, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 114, 0}, Tag::from_bytes("QIN ")},
    {{104, 109, 115, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 119, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 121, 0}, Tag::from_bytes("HMN ")},
    {{104, 109, 122, 0}, Tag::from_bytes("HMZ ")},
    {{104, 109, 122, 0}, Tag::from_bytes("HMN ")},
    {{104, 110, 100, 0}, Tag::from_bytes("HND ")},
    {{104, 110, 101, 0}, Tag::from_bytes("CHH ")},
    {{104, 110, 106, 0}, Tag::from_bytes("HMN ")},
    {{104, 110, 109, 0}, Tag::from_bytes("ZHS ")},
    {{104, 110, 111, 0}, Tag::from_bytes("HND ")},
    {{104, 111, 0, 0}, Tag::from_bytes("HMO ")},
    {{104, 111, 0, 0}, Tag::from_bytes("CPP ")},
    {{104, 111, 99, 0}, Tag::from_bytes("HO  ")},
    {{104, 111, 105, 0}, Tag::from_bytes("ATH ")},
    {{104, 111, 106, 0}, Tag::from_bytes("HAR ")},
    {{104, 111, 106, 0}, Tag::from_bytes("RAJ ")},
    {{104, 114, 0, 0}, Tag::from_bytes("HRV ")},
    {{104, 114, 97, 0}, Tag::from_bytes("QIN ")},
    {{104, 114, 109, 0}, Tag::from_bytes("HMN ")},
    {{104, 115, 98, 0}, Tag::from_bytes("USB ")},
    {{104, 115, 110, 0}, Tag::from_bytes("ZHS ")},
    {{104, 116, 0, 0}, Tag::from_bytes("HAI ")},
    {{104, 116, 0, 0}, Tag::from_bytes("CPP ")},
    {{104, 117, 0, 0}, Tag::from_bytes("HUN ")},
    {{104, 117, 106, 0}, Tag::from_bytes("HMN ")},
    {{104, 117, 112, 0}, Tag::from_bytes("ATH ")},
    {{104, 117, 114, 0}, Tag::from_bytes("HUR ")},
    {{104, 117, 115, 0}, Tag::from_bytes("MYN ")},
    {{104, 119, 99, 0}, Tag::from_bytes("CPP ")},
    {{104, 121, 0, 0}, Tag::from_bytes("HYE0")},
    {{104, 121, 0, 0}, Tag::from_bytes("HYE ")},
    {{104, 121, 119, 0}, Tag::from_bytes("HYE ")},
    {{104, 122, 0, 0}, Tag::from_bytes("HER ")},
    {{105, 97, 0, 0}, Tag::from_bytes("INA ")},
    {{105, 98, 97, 0}, Tag::from_bytes("IBA ")},
    {{105, 98, 98, 0}, Tag::from_bytes("IBB ")},
    {{105, 98, 121, 0}, Tag::from_bytes("IJO ")},
    {{105, 99, 114, 0}, Tag::from_bytes("CPP ")},
    {{105, 100, 0, 0}, Tag::from_bytes("IND ")},
    {{105, 100, 0, 0}, Tag::from_bytes("MLY ")},
    {{105, 100, 97, 0}, Tag::from_bytes("LUH ")},
    {{105, 100, 98, 0}, Tag::from_bytes("CPP ")},
    {{105, 101, 0, 0}, Tag::from_bytes("ILE ")},
    {{105, 103, 0, 0}, Tag::from_bytes("IBO ")},
    {{105, 103, 98, 0}, Tag::from_bytes("EBI ")},
    {{105, 104, 98, 0}, Tag::from_bytes("CPP ")},
    {{105, 105, 0, 0}, Tag::from_bytes("YIM ")},
    {{105, 106, 99, 0}, Tag::from_bytes("IJO ")},
    {{105, 106, 101, 0}, Tag::from_bytes("IJO ")},
    {{105, 106, 110, 0}, Tag::from_bytes("IJO ")},
    {{105, 106, 111, 0}, Tag::from_bytes("IJO ")},
    {{105, 106, 115, 0}, Tag::from_bytes("IJO ")},
    {{105, 107, 0, 0}, Tag::from_bytes("IPK ")},
    {{105, 107, 101, 0}, Tag::from_bytes("INU ")},
    {{105, 107, 101, 0}, Tag::from_bytes("INUK")},
    {{105, 107, 116, 0}, Tag::from_bytes("INU ")},
    {{105, 108, 111, 0}, Tag::from_bytes("ILO ")},
    {{105, 110, 0, 0}, Tag::from_bytes("IND ")},
    {{105, 110, 0, 0}, Tag::from_bytes("MLY ")},
    {{105, 110, 103, 0}, Tag::from_bytes("ATH ")},
    {{105, 110, 104, 0}, Tag::from_bytes("ING ")},
    {{105, 111, 0, 0}, Tag::from_bytes("IDO ")},
    {{105, 114, 117, 0}, Tag::from_bytes("IRU ")},
    {{105, 115, 0, 0}, Tag::from_bytes("ISL ")},
    {{105, 116, 0, 0}, Tag::from_bytes("ITA ")},
    {{105, 116, 122, 0}, Tag::from_bytes("MYN ")},
    {{105, 117, 0, 0}, Tag::from_bytes("INU ")},
    {{105, 117, 0, 0}, Tag::from_bytes("INUK")},
    {{105, 119, 0, 0}, Tag::from_bytes("IWR ")},
    {{105, 120, 108, 0}, Tag::from_bytes("MYN ")},
    {{106, 97, 0, 0}, Tag::from_bytes("JAN ")},
    {{106, 97, 99, 0}, Tag::from_bytes("MYN ")},
    {{106, 97, 107, 0}, Tag::from_bytes("MLY ")},
    {{106, 97, 109, 0}, Tag::from_bytes("JAM ")},
    {{106, 97, 109, 0}, Tag::from_bytes("CPP ")},
    {{106, 97, 120, 0}, Tag::from_bytes("MLY ")},
    {{106, 98, 101, 0}, Tag::from_bytes("BBR ")},
    {{106, 98, 110, 0}, Tag::from_bytes("BBR ")},
    {{106, 98, 111, 0}, Tag::from_bytes("JBO ")},
    {{106, 99, 116, 0}, Tag::from_bytes("JCT ")},
    {{106, 100, 116, 0}, Tag::from_bytes("JDT ")},
    {{106, 103, 111, 0}, Tag::from_bytes("BML ")},
    {{106, 105, 0, 0}, Tag::from_bytes("JII ")},
    {{106, 107, 109, 0}, Tag::from_bytes("KRN ")},
    {{106, 107, 112, 0}, Tag::from_bytes("KRN ")},
    {{106, 118, 0, 0}, Tag::from_bytes("JAV ")},
    {{106, 118, 100, 0}, Tag::from_bytes("CPP ")},
    {{106, 119, 0, 0}, Tag::from_bytes("JAV ")},
    {{107, 97, 0, 0}, Tag::from_bytes("KAT ")},
    {{107, 97, 97, 0}, Tag::from_bytes("KRK ")},
    {{107, 97, 98, 0}, Tag::from_bytes("KAB0")},
    {{107, 97, 98, 0}, Tag::from_bytes("BBR ")},
    {{107, 97, 109, 0}, Tag::from_bytes("KMB ")},
    {{107, 97, 114, 0}, Tag::from_bytes("KRN ")},
    {{107, 97, 119, 0}, Tag::from_bytes("KAW ")},
    {{107, 98, 99, 0}, Tag::from_bytes("KBC ")},
    {{107, 98, 100, 0}, Tag::from_bytes("KAB ")},
    {{107, 98, 121, 0}, Tag::from_bytes("KNR ")},
    {{107, 99, 97, 0}, Tag::from_bytes("KHK ")},
    {{107, 99, 97, 0}, Tag::from_bytes("KHS ")},
    {{107, 99, 97, 0}, Tag::from_bytes("KHV ")},
    {{107, 99, 110, 0}, Tag::from_bytes("CPP ")},
    {{107, 100, 101, 0}, Tag::from_bytes("KDE ")},
    {{107, 100, 114, 0}, Tag::from_bytes("KRM ")},
    {{107, 100, 116, 0}, Tag::from_bytes("KUY ")},
    {{107, 101, 97, 0}, Tag::from_bytes("KEA ")},
    {{107, 101, 97, 0}, Tag::from_bytes("CPP ")},
    {{107, 101, 107, 0}, Tag::from_bytes("KEK ")},
    {{107, 101, 107, 0}, Tag::from_bytes("MYN ")},
    {{107, 101, 120, 0}, Tag::from_bytes("KKN ")},
    {{107, 102, 97, 0}, Tag::from_bytes("KOD ")},
    {{107, 102, 114, 0}, Tag::from_bytes("KAC ")},
    {{107, 102, 120, 0}, Tag::from_bytes("KUL ")},
    {{107, 102, 121, 0}, Tag::from_bytes("KMN ")},
    {{107, 103, 0, 0}, Tag::from_bytes("KON0")},
    {{107, 103, 102, 0}, Tag::from_bytes("KGF ")},
    {{107, 104, 97, 0}, Tag::from_bytes("KSI ")},
    {{107, 104, 98, 0}, Tag::from_bytes("XBD ")},
    {{107, 104, 107, 0}, Tag::from_bytes("MNG ")},
    {{107, 104, 116, 0}, Tag::from_bytes("KHT ")},
    {{107, 104, 116, 0}, Tag::from_bytes("KHN ")},
    {{107, 104, 119, 0}, Tag::from_bytes("KHW ")},
    {{107, 105, 0, 0}, Tag::from_bytes("KIK ")},
    {{107, 105, 117, 0}, Tag::from_bytes("KIU ")},
    {{107, 105, 117, 0}, Tag::from_bytes("ZZA ")},
    {{107, 106, 0, 0}, Tag::from_bytes("KUA ")},
    {{107, 106, 98, 0}, Tag::from_bytes("MYN ")},
    {{107, 106, 100, 0}, Tag::from_bytes("KJD ")},
    {{107, 106, 104, 0}, Tag::from_bytes("KHA ")},
    {{107, 106, 106, 0}, Tag::from_bytes("KJJ ")},
    {{107, 106, 112, 0}, Tag::from_bytes("KJP ")},
    {{107, 106, 112, 0}, Tag::from_bytes("KRN ")},
    {{107, 106, 116, 0}, Tag::from_bytes("KRN ")},
    {{107, 106, 122, 0}, Tag::from_bytes("KJZ ")},
    {{107, 107, 0, 0}, Tag::from_bytes("KAZ ")},
    {{107, 107, 122, 0}, Tag::from_bytes("ATH ")},
    {{107, 108, 0, 0}, Tag::from_bytes("GRN ")},
    {{107, 108, 110, 0}, Tag::from_bytes("KAL ")},
    {{107, 109, 0, 0}, Tag::from_bytes("KHM ")},
    {{107, 109, 98, 0}, Tag::from_bytes("MBN ")},
    {{107, 109, 103, 0}, Tag::from_bytes("KMG ")},
    {{107, 109, 114, 0}, Tag::from_bytes("KUR ")},
    {{107, 109, 118, 0}, Tag::from_bytes("CPP ")},
    {{107, 109, 119, 0}, Tag::from_bytes("KMO ")},
    {{107, 109, 122, 0}, Tag::from_bytes("KMZ ")},
    {{107, 110, 0, 0}, Tag::from_bytes("KAN ")},
    {{107, 110, 99, 0}, Tag::from_bytes("KNR ")},
    {{107, 110, 103, 0}, Tag::from_bytes("KON0")},
    {{107, 110, 106, 0}, Tag::from_bytes("MYN ")},
    {{107, 110, 110, 0}, Tag::from_bytes("KOK ")},
    {{107, 111, 0, 0}, Tag::from_bytes("KOR ")},
    {{107, 111, 0, 0}, Tag::from_bytes("KOH ")},
    {{107, 111, 105, 0}, Tag::from_bytes("KOP ")},
    {{107, 111, 105, 0}, Tag::from_bytes("KOM ")},
    {{107, 111, 107, 0}, Tag::from_bytes("KOK ")},
    {{107, 111, 115, 0}, Tag::from_bytes("KOS ")},
    {{107, 111, 121, 0}, Tag::from_bytes("ATH ")},
    {{107, 112, 101, 0}, Tag::from_bytes("KPL ")},
    {{107, 112, 112, 0}, Tag::from_bytes("KRN ")},
    {{107, 112, 118, 0}, Tag::from_bytes("KOZ ")},
    {{107, 112, 118, 0}, Tag::from_bytes("KOM ")},
    {{107, 112, 121, 0}, Tag::from_bytes("KYK ")},
    {{107, 113, 115, 0}, Tag::from_bytes("KIS ")},
    {{107, 113, 121, 0}, Tag::from_bytes("KRT ")},
    {{107, 114, 0, 0}, Tag::from_bytes("KNR ")},
    {{107, 114, 99, 0}, Tag::from_bytes("KAR ")},
    {{107, 114, 99, 0}, Tag::from_bytes("BAL ")},
    {{107, 114, 105, 0}, Tag::from_bytes("KRI ")},
    {{107, 114, 105, 0}, Tag::from_bytes("CPP ")},
    {{107, 114, 108, 0}, Tag::from_bytes("KRL ")},
    {{107, 114, 116, 0}, Tag::from_bytes("KNR ")},
    {{107, 114, 117, 0}, Tag::from_bytes("KUU ")},
    {{107, 115, 0, 0}, Tag::from_bytes("KSH ")},
    {{107, 115, 104, 0}, Tag::from_bytes("KSH0")},
    {{107, 115, 115, 0}, Tag::from_bytes("KIS ")},
    {{107, 115, 117, 0}, Tag::from_bytes("KSU ")},
    {{107, 115, 119, 0}, Tag::from_bytes("KSW ")},
    {{107, 115, 119, 0}, Tag::from_bytes("KRN ")},
    {{107, 116, 98, 0}, Tag::from_bytes("KEB ")},
    {{107, 116, 117, 0}, Tag::from_bytes("KON ")},
    {{107, 116, 119, 0}, Tag::from_bytes("ATH ")},
    {{107, 117, 0, 0}, Tag::from_bytes("KUR ")},
    {{107, 117, 109, 0}, Tag::from_bytes("KUM ")},
    {{107, 117, 117, 0}, Tag::from_bytes("ATH ")},
    {{107, 117, 119, 0}, Tag::from_bytes("BAD0")},
    {{107, 118, 0, 0}, Tag::from_bytes("KOM ")},
    {{107, 118, 98, 0}, Tag::from_bytes("MLY ")},
    {{107, 118, 108, 0}, Tag::from_bytes("KRN ")},
    {{107, 118, 113, 0}, Tag::from_bytes("KVQ ")},
    {{107, 118, 113, 0}, Tag::from_bytes("KRN ")},
    {{107, 118, 114, 0}, Tag::from_bytes("MLY ")},
    {{107, 118, 116, 0}, Tag::from_bytes("KRN ")},
    {{107, 118, 117, 0}, Tag::from_bytes("KRN ")},
    {{107, 118, 121, 0}, Tag::from_bytes("KRN ")},
    {{107, 119, 0, 0}, Tag::from_bytes("COR ")},
    {{107, 119, 107, 0}, Tag::from_bytes("KWK ")},
    {{107, 119, 119, 0}, Tag::from_bytes("CPP ")},
    {{107, 119, 121, 0}, Tag::from_bytes("KON0")},
    {{107, 120, 99, 0}, Tag::from_bytes("KMS ")},
    {{107, 120, 100, 0}, Tag::from_bytes("MLY ")},
    {{107, 120, 102, 0}, Tag::from_bytes("KRN ")},
    {{107, 120, 107, 0}, Tag::from_bytes("KRN ")},
    {{107, 120, 108, 0}, Tag::from_bytes("KUU ")},
    {{107, 120, 117, 0}, Tag::from_bytes("KUI ")},
    {{107, 121, 0, 0}, Tag::from_bytes("KIR ")},
    {{107, 121, 117, 0}, Tag::from_bytes("KYU ")},
    {{107, 121, 117, 0}, Tag::from_bytes("KRN ")},
    {{108, 97, 0, 0}, Tag::from_bytes("LAT ")},
    {{108, 97, 99, 0}, Tag::from_bytes("MYN ")},
    {{108, 97, 100, 0}, Tag::from_bytes("JUD ")},
    {{108, 98, 0, 0}, Tag::from_bytes("LTZ ")},
    {{108, 98, 101, 0}, Tag::from_bytes("LAK ")},
    {{108, 98, 106, 0}, Tag::from_bytes("LDK ")},
    {{108, 98, 108, 0}, Tag::from_bytes("BIK ")},
    {{108, 99, 101, 0}, Tag::from_bytes("MLY ")},
    {{108, 99, 102, 0}, Tag::from_bytes("MLY ")},
    {{108, 100, 105, 0}, Tag::from_bytes("KON0")},
    {{108, 101, 102, 0}, Tag::from_bytes("LEF ")},
    {{108, 101, 122, 0}, Tag::from_bytes("LEZ ")},
    {{108, 103, 0, 0}, Tag::from_bytes("LUG ")},
    {{108, 105, 0, 0}, Tag::from_bytes("LIM ")},
    {{108, 105, 102, 0}, Tag::from_bytes("LMB ")},
    {{108, 105, 106, 0}, Tag::from_bytes("LIJ ")},
    {{108, 105, 114, 0}, Tag::from_bytes("CPP ")},
    {{108, 105, 115, 0}, Tag::from_bytes("LIS ")},
    {{108, 105, 118, 0}, Tag::from_bytes("LIV ")},
    {{108, 105, 119, 0}, Tag::from_bytes("MLY ")},
    {{108, 105, 121, 0}, Tag::from_bytes("BAD0")},
    {{108, 106, 112, 0}, Tag::from_bytes("LJP ")},
    {{108, 107, 98, 0}, Tag::from_bytes("LUH ")},
    {{108, 107, 105, 0}, Tag::from_bytes("LKI ")},
    {{108, 107, 111, 0}, Tag::from_bytes("LUH ")},
    {{108, 107, 115, 0}, Tag::from_bytes("LUH ")},
    {{108, 108, 100, 0}, Tag::from_bytes("LAD ")},
    {{108, 109, 110, 0}, Tag::from_bytes("LAM ")},
    {{108, 109, 111, 0}, Tag::from_bytes("LMO ")},
    {{108, 110, 0, 0}, Tag::from_bytes("LIN ")},
    {{108, 110, 97, 0}, Tag::from_bytes("BAD0")},
    {{108, 110, 108, 0}, Tag::from_bytes("BAD0")},
    {{108, 111, 0, 0}, Tag::from_bytes("LAO ")},
    {{108, 111, 109, 0}, Tag::from_bytes("LOM ")},
    {{108, 111, 117, 0}, Tag::from_bytes("CPP ")},
    {{108, 112, 111, 0}, Tag::from_bytes("LPO ")},
    {{108, 114, 99, 0}, Tag::from_bytes("LRC ")},
    {{108, 114, 105, 0}, Tag::from_bytes("LUH ")},
    {{108, 114, 109, 0}, Tag::from_bytes("LUH ")},
    {{108, 114, 116, 0}, Tag::from_bytes("CPP ")},
    {{108, 115, 109, 0}, Tag::from_bytes("LUH ")},
    {{108, 116, 0, 0}, Tag::from_bytes("LTH ")},
    {{108, 116, 103, 0}, Tag::from_bytes("LVI ")},
    {{108, 116, 111, 0}, Tag::from_bytes("LUH ")},
    {{108, 116, 115, 0}, Tag::from_bytes("LUH ")},
    {{108, 117, 0, 0}, Tag::from_bytes("LUB ")},
    {{108, 117, 97, 0}, Tag::from_bytes("LUA ")},
    {{108, 117, 104, 0}, Tag::from_bytes("ZHS ")},
    {{108, 117, 111, 0}, Tag::from_bytes("LUO ")},
    {{108, 117, 115, 0}, Tag::from_bytes("MIZ ")},
    {{108, 117, 115, 0}, Tag::from_bytes("QIN ")},
    {{108, 117, 116, 0}, Tag::from_bytes("LUT ")},
    {{108, 117, 121, 0}, Tag::from_bytes("LUH ")},
    {{108, 117, 122, 0}, Tag::from_bytes("LRC ")},
    {{108, 118, 0, 0}, Tag::from_bytes("LVI ")},
    {{108, 118, 115, 0}, Tag::from_bytes("LVI ")},
    {{108, 119, 103, 0}, Tag::from_bytes("LUH ")},
    {{108, 122, 104, 0}, Tag::from_bytes("ZHT ")},
    {{108, 122, 122, 0}, Tag::from_bytes("LAZ ")},
    {{109, 97, 100, 0}, Tag::from_bytes("MAD ")},
    {{109, 97, 103, 0}, Tag::from_bytes("MAG ")},
    {{109, 97, 105, 0}, Tag::from_bytes("MTH ")},
    {{109, 97, 107, 0}, Tag::from_bytes("MKR ")},
    {{109, 97, 109, 0}, Tag::from_bytes("MAM ")},
    {{109, 97, 109, 0}, Tag::from_bytes("MYN ")},
    {{109, 97, 110, 0}, Tag::from_bytes("MNK ")},
    {{109, 97, 120, 0}, Tag::from_bytes("MLY ")},
    {{109, 97, 120, 0}, Tag::from_bytes("CPP ")},
    {{109, 98, 102, 0}, Tag::from_bytes("CPP ")},
    {{109, 98, 111, 0}, Tag::from_bytes("MBO ")},
    {{109, 99, 109, 0}, Tag::from_bytes("CPP ")},
    {{109, 99, 116, 0}, Tag::from_bytes("BTI ")},
    {{109, 100, 102, 0}, Tag::from_bytes("MOK ")},
    {{109, 100, 114, 0}, Tag::from_bytes("MDR ")},
    {{109, 100, 121, 0}, Tag::from_bytes("MLE ")},
    {{109, 101, 110, 0}, Tag::from_bytes("MDE ")},
    {{109, 101, 111, 0}, Tag::from_bytes("MLY ")},
    {{109, 101, 114, 0}, Tag::from_bytes("MER ")},
    {{109, 101, 118, 0}, Tag::from_bytes("MEV ")},
    {{109, 102, 97, 0}, Tag::from_bytes("MFA ")},
    {{109, 102, 97, 0}, Tag::from_bytes("MLY ")},
    {{109, 102, 98, 0}, Tag::from_bytes("MLY ")},
    {{109, 102, 101, 0}, Tag::from_bytes("MFE ")},
    {{109, 102, 101, 0}, Tag::from_bytes("CPP ")},
    {{109, 102, 112, 0}, Tag::from_bytes("CPP ")},
    {{109, 103, 0, 0}, Tag::from_bytes("MLG ")},
    {{109, 103, 97, 0}, Tag::from_bytes("SGA ")},
    {{109, 104, 0, 0}, Tag::from_bytes("MAH ")},
    {{109, 104, 99, 0}, Tag::from_bytes("MYN ")},
    {{109, 104, 114, 0}, Tag::from_bytes("LMA ")},
    {{109, 104, 118, 0}, Tag::from_bytes("ARK ")},
    {{109, 105, 0, 0}, Tag::from_bytes("MRI ")},
    {{109, 105, 110, 0}, Tag::from_bytes("MIN ")},
    {{109, 105, 110, 0}, Tag::from_bytes("MLY ")},
    {{109, 107, 0, 0}, Tag::from_bytes("MKD ")},
    {{109, 107, 110, 0}, Tag::from_bytes("CPP ")},
    {{109, 107, 117, 0}, Tag::from_bytes("MNK ")},
    {{109, 107, 119, 0}, Tag::from_bytes("MKW ")},
    {{109, 108, 0, 0}, Tag::from_bytes("MAL ")},
    {{109, 108, 0, 0}, Tag::from_bytes("MLR ")},
    {{109, 108, 113, 0}, Tag::from_bytes("MLN ")},
    {{109, 108, 113, 0}, Tag::from_bytes("MNK ")},
    {{109, 109, 114, 0}, Tag::from_bytes("HMN ")},
    {{109, 110, 0, 0}, Tag::from_bytes("MNG ")},
    {{109, 110, 99, 0}, Tag::from_bytes("MCH ")},
    {{109, 110, 104, 0}, Tag::from_bytes("BAD0")},
    {{109, 110, 105, 0}, Tag::from_bytes("MNI ")},
    {{109, 110, 107, 0}, Tag::from_bytes("MND ")},
    {{109, 110, 107, 0}, Tag::from_bytes("MNK ")},
    {{109, 110, 112, 0}, Tag::from_bytes("ZHS ")},
    {{109, 110, 115, 0}, Tag::from_bytes("MAN ")},
    {{109, 110, 119, 0}, Tag::from_bytes("MON ")},
    {{109, 110, 119, 0}, Tag::from_bytes("MONT")},
    {{109, 111, 0, 0}, Tag::from_bytes("MOL ")},
    {{109, 111, 0, 0}, Tag::from_bytes("ROM ")},
    {{109, 111, 100, 0}, Tag::from_bytes("CPP ")},
    {{109, 111, 104, 0}, Tag::from_bytes("MOH ")},
    {{109, 111, 112, 0}, Tag::from_bytes("MYN ")},
    {{109, 111, 115, 0}, Tag::from_bytes("MOS ")},
    {{109, 112, 101, 0}, Tag::from_bytes("MAJ ")},
    {{109, 113, 103, 0}, Tag::from_bytes("MLY ")},
    {{109, 114, 0, 0}, Tag::from_bytes("MAR ")},
    {{109, 114, 104, 0}, Tag::from_bytes("QIN ")},
    {{109, 114, 106, 0}, Tag::from_bytes("HMA ")},
    {{109, 115, 0, 0}, Tag::from_bytes("MLY ")},
    {{109, 115, 99, 0}, Tag::from_bytes("MNK ")},
    {{109, 115, 104, 0}, Tag::from_bytes("MLG ")},
    {{109, 115, 105, 0}, Tag::from_bytes("MLY ")},
    {{109, 115, 105, 0}, Tag::from_bytes("CPP ")},
    {{109, 116, 0, 0}, Tag::from_bytes("MTS ")},
    {{109, 116, 114, 0}, Tag::from_bytes("MAW ")},
    {{109, 117, 100, 0}, Tag::from_bytes("CPP ")},
    {{109, 117, 105, 0}, Tag::from_bytes("MLY ")},
    {{109, 117, 112, 0}, Tag::from_bytes("RAJ ")},
    {{109, 117, 113, 0}, Tag::from_bytes("HMN ")},
    {{109, 117, 115, 0}, Tag::from_bytes("MUS ")},
    {{109, 118, 98, 0}, Tag::from_bytes("ATH ")},
    {{109, 118, 101, 0}, Tag::from_bytes("MAW ")},
    {{109, 118, 102, 0}, Tag::from_bytes("MNG ")},
    {{109, 119, 107, 0}, Tag::from_bytes("MNK ")},
    {{109, 119, 108, 0}, Tag::from_bytes("MWL ")},
    {{109, 119, 113, 0}, Tag::from_bytes("QIN ")},
    {{109, 119, 114, 0}, Tag::from_bytes("MAW ")},
    {{109, 119, 119, 0}, Tag::from_bytes("MWW ")},
    {{109, 119, 119, 0}, Tag::from_bytes("HMN ")},
    {{109, 121, 0, 0}, Tag::from_bytes("BRM ")},
    {{109, 121, 109, 0}, Tag::from_bytes("MEN ")},
    {{109, 121, 110, 0}, Tag::from_bytes("MYN ")},
    {{109, 121, 113, 0}, Tag::from_bytes("MNK ")},
    {{109, 121, 118, 0}, Tag::from_bytes("ERZ ")},
    {{109, 122, 98, 0}, Tag::from_bytes("BBR ")},
    {{109, 122, 110, 0}, Tag::from_bytes("MZN ")},
    {{109, 122, 115, 0}, Tag::from_bytes("CPP ")},
    {{110, 97, 0, 0}, Tag::from_bytes("NAU ")},
    {{110, 97, 103, 0}, Tag::from_bytes("NAG ")},
    {{110, 97, 103, 0}, Tag::from_bytes("CPP ")},
    {{110, 97, 104, 0}, Tag::from_bytes("NAH ")},
    {{110, 97, 110, 0}, Tag::from_bytes("ZHS ")},
    {{110, 97, 112, 0}, Tag::from_bytes("NAP ")},
    {{110, 97, 122, 0}, Tag::from_bytes("NAH ")},
    {{110, 98, 0, 0}, Tag::from_bytes("NOR ")},
    {{110, 99, 104, 0}, Tag::from_bytes("NAH ")},
    {{110, 99, 105, 0}, Tag::from_bytes("NAH ")},
    {{110, 99, 106, 0}, Tag::from_bytes("NAH ")},
    {{110, 99, 108, 0}, Tag::from_bytes("NAH ")},
    {{110, 99, 120, 0}, Tag::from_bytes("NAH ")},
    {{110, 100, 0, 0}, Tag::from_bytes("NDB ")},
    {{110, 100, 99, 0}, Tag::from_bytes("NDC ")},
    {{110, 100, 115, 0}, Tag::from_bytes("NDS ")},
    {{110, 101, 0, 0}, Tag::from_bytes("NEP ")},
    {{110, 101, 102, 0}, Tag::from_bytes("CPP ")},
    {{110, 101, 119, 0}, Tag::from_bytes("NEW ")},
    {{110, 103, 0, 0}, Tag::from_bytes("NDG ")},
    {{110, 103, 97, 0}, Tag::from_bytes("NGA ")},
    {{110, 103, 108, 0}, Tag::from_bytes("LMW ")},
    {{110, 103, 109, 0}, Tag::from_bytes("CPP ")},
    {{110, 103, 111, 0}, Tag::from_bytes("SXT ")},
    {{110, 103, 117, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 99, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 100, 0}, Tag::from_bytes("GUA ")},
    {{110, 104, 101, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 103, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 105, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 107, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 109, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 110, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 112, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 113, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 116, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 118, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 119, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 120, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 121, 0}, Tag::from_bytes("NAH ")},
    {{110, 104, 122, 0}, Tag::from_bytes("NAH ")},
    {{110, 105, 113, 0}, Tag::from_bytes("KAL ")},
    {{110, 105, 117, 0}, Tag::from_bytes("NIU ")},
    {{110, 105, 118, 0}, Tag::from_bytes("GIL ")},
    {{110, 106, 116, 0}, Tag::from_bytes("CPP ")},
    {{110, 106, 122, 0}, Tag::from_bytes("NIS ")},
    {{110, 107, 120, 0}, Tag::from_bytes("IJO ")},
    {{110, 108, 0, 0}, Tag::from_bytes("NLD ")},
    {{110, 108, 97, 0}, Tag::from_bytes("BML ")},
    {{110, 108, 101, 0}, Tag::from_bytes("LUH ")},
    {{110, 108, 110, 0}, Tag::from_bytes("NAH ")},
    {{110, 108, 118, 0}, Tag::from_bytes("NAH ")},
    {{110, 110, 0, 0}, Tag::from_bytes("NYN ")},
    {{110, 110, 104, 0}, Tag::from_bytes("BML ")},
    {{110, 110, 122, 0}, Tag::from_bytes("BML ")},
    {{110, 111, 0, 0}, Tag::from_bytes("NOR ")},
    {{110, 111, 100, 0}, Tag::from_bytes("NTA ")},
    {{110, 111, 101, 0}, Tag::from_bytes("NOE ")},
    {{110, 111, 103, 0}, Tag::from_bytes("NOG ")},
    {{110, 111, 112, 0}, Tag::from_bytes("NOP ")},
    {{110, 111, 118, 0}, Tag::from_bytes("NOV ")},
    {{110, 112, 105, 0}, Tag::from_bytes("NEP ")},
    {{110, 112, 108, 0}, Tag::from_bytes("NAH ")},
    {{110, 113, 111, 0}, Tag::from_bytes("NKO ")},
    {{110, 114, 0, 0}, Tag::from_bytes("NDB ")},
    {{110, 115, 107, 0}, Tag::from_bytes("NAS ")},
    {{110, 115, 111, 0}, Tag::from_bytes("NSO ")},
    {{110, 115, 117, 0}, Tag::from_bytes("NAH ")},
    {{110, 117, 101, 0}, Tag::from_bytes("BAD0")},
    {{110, 117, 107, 0}, Tag::from_bytes("NUK ")},
    {{110, 117, 117, 0}, Tag::from_bytes("BAD0")},
    {{110, 117, 122, 0}, Tag::from_bytes("NAH ")},
    {{110, 118, 0, 0}, Tag::from_bytes("NAV ")},
    {{110, 118, 0, 0}, Tag::from_bytes("ATH ")},
    {{110, 119, 101, 0}, Tag::from_bytes("BML ")},
    {{110, 121, 0, 0}, Tag::from_bytes("CHI ")},
    {{110, 121, 100, 0}, Tag::from_bytes("LUH ")},
    {{110, 121, 109, 0}, Tag::from_bytes("NYM ")},
    {{110, 121, 110, 0}, Tag::from_bytes("NKL ")},
    {{110, 122, 97, 0}, Tag::from_bytes("NZA ")},
    {{111, 99, 0, 0}, Tag::from_bytes("OCI ")},
    {{111, 106, 0, 0}, Tag::from_bytes("OJB ")},
    {{111, 106, 98, 0}, Tag::from_bytes("OJB ")},
    {{111, 106, 99, 0}, Tag::from_bytes("OJB ")},
    {{111, 106, 103, 0}, Tag::from_bytes("OJB ")},
    {{111, 106, 115, 0}, Tag::from_bytes("OCR ")},
    {{111, 106, 115, 0}, Tag::from_bytes("OJB ")},
    {{111, 106, 119, 0}, Tag::from_bytes("OJB ")},
    {{111, 107, 100, 0}, Tag::from_bytes("IJO ")},
    {{111, 107, 105, 0}, Tag::from_bytes("KAL ")},
    {{111, 107, 109, 0}, Tag::from_bytes("KOH ")},
    {{111, 107, 114, 0}, Tag::from_bytes("IJO ")},
    {{111, 109, 0, 0}, Tag::from_bytes("ORO ")},
    {{111, 110, 101, 0}, Tag::from_bytes("ONE ")},
    {{111, 110, 111, 0}, Tag::from_bytes("ONO ")},
    {{111, 110, 120, 0}, Tag::from_bytes("CPP ")},
    {{111, 111, 114, 0}, Tag::from_bytes("CPP ")},
    {{111, 114, 0, 0}, Tag::from_bytes("ORI ")},
    {{111, 114, 99, 0}, Tag::from_bytes("ORO ")},
    {{111, 114, 110, 0}, Tag::from_bytes("MLY ")},
    {{111, 114, 114, 0}, Tag::from_bytes("IJO ")},
    {{111, 114, 115, 0}, Tag::from_bytes("MLY ")},
    {{111, 114, 121, 0}, Tag::from_bytes("ORI ")},
    {{111, 115, 0, 0}, Tag::from_bytes("OSS ")},
    {{111, 116, 119, 0}, Tag::from_bytes("OJB ")},
    {{111, 117, 97, 0}, Tag::from_bytes("BBR ")},
    {{112, 97, 0, 0}, Tag::from_bytes("PAN ")},
    {{112, 97, 103, 0}, Tag::from_bytes("PAG ")},
    {{112, 97, 109, 0}, Tag::from_bytes("PAM ")},
    {{112, 97, 112, 0}, Tag::from_bytes("PAP0")},
    {{112, 97, 112, 0}, Tag::from_bytes("CPP ")},
    {{112, 97, 117, 0}, Tag::from_bytes("PAU ")},
    {{112, 98, 116, 0}, Tag::from_bytes("PAS ")},
    {{112, 98, 117, 0}, Tag::from_bytes("PAS ")},
    {{112, 99, 99, 0}, Tag::from_bytes("PCC ")},
    {{112, 99, 100, 0}, Tag::from_bytes("PCD ")},
    {{112, 99, 101, 0}, Tag::from_bytes("PLG ")},
    {{112, 99, 107, 0}, Tag::from_bytes("QIN ")},
    {{112, 99, 109, 0}, Tag::from_bytes("CPP ")},
    {{112, 100, 99, 0}, Tag::from_bytes("PDC ")},
    {{112, 100, 117, 0}, Tag::from_bytes("KRN ")},
    {{112, 101, 97, 0}, Tag::from_bytes("CPP ")},
    {{112, 101, 108, 0}, Tag::from_bytes("MLY ")},
    {{112, 101, 115, 0}, Tag::from_bytes("FAR ")},
    {{112, 101, 121, 0}, Tag::from_bytes("CPP ")},
    {{112, 103, 97, 0}, Tag::from_bytes("ARA ")},
    {{112, 103, 97, 0}, Tag::from_bytes("CPP ")},
    {{112, 104, 107, 0}, Tag::from_bytes("PHK ")},
    {{112, 105, 0, 0}, Tag::from_bytes("PAL ")},
    {{112, 105, 104, 0}, Tag::from_bytes("PIH ")},
    {{112, 105, 104, 0}, Tag::from_bytes("CPP ")},
    {{112, 105, 115, 0}, Tag::from_bytes("CPP ")},
    {{112, 107, 104, 0}, Tag::from_bytes("QIN ")},
    {{112, 107, 111, 0}, Tag::from_bytes("KAL ")},
    {{112, 108, 0, 0}, Tag::from_bytes("PLK ")},
    {{112, 108, 103, 0}, Tag::from_bytes("PLG0")},
    {{112, 108, 108, 0}, Tag::from_bytes("PLG ")},
    {{112, 108, 110, 0}, Tag::from_bytes("CPP ")},
    {{112, 108, 112, 0}, Tag::from_bytes("PAP ")},
    {{112, 108, 116, 0}, Tag::from_bytes("MLG ")},
    {{112, 109, 108, 0}, Tag::from_bytes("CPP ")},
    {{112, 109, 115, 0}, Tag::from_bytes("PMS ")},
    {{112, 109, 121, 0}, Tag::from_bytes("CPP ")},
    {{112, 110, 98, 0}, Tag::from_bytes("PNB ")},
    {{112, 111, 99, 0}, Tag::from_bytes("MYN ")},
    {{112, 111, 104, 0}, Tag::from_bytes("POH ")},
    {{112, 111, 104, 0}, Tag::from_bytes("MYN ")},
    {{112, 111, 110, 0}, Tag::from_bytes("PON ")},
    {{112, 111, 118, 0}, Tag::from_bytes("CPP ")},
    {{112, 112, 97, 0}, Tag::from_bytes("BAG ")},
    {{112, 114, 101, 0}, Tag::from_bytes("CPP ")},
    {{112, 114, 111, 0}, Tag::from_bytes("PRO ")},
    {{112, 114, 112, 0}, Tag::from_bytes("GUJ ")},
    {{112, 114, 115, 0}, Tag::from_bytes("DRI ")},
    {{112, 114, 115, 0}, Tag::from_bytes("FAR ")},
    {{112, 115, 0, 0}, Tag::from_bytes("PAS ")},
    {{112, 115, 101, 0}, Tag::from_bytes("MLY ")},
    {{112, 115, 116, 0}, Tag::from_bytes("PAS ")},
    {{112, 116, 0, 0}, Tag::from_bytes("PTG ")},
    {{112, 117, 98, 0}, Tag::from_bytes("QIN ")},
    {{112, 117, 122, 0}, Tag::from_bytes("QIN ")},
    {{112, 119, 111, 0}, Tag::from_bytes("PWO ")},
    {{112, 119, 111, 0}, Tag::from_bytes("KRN ")},
    {{112, 119, 119, 0}, Tag::from_bytes("KRN ")},
    {{113, 117, 0, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 98, 0}, Tag::from_bytes("QWH ")},
    {{113, 117, 98, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 99, 0}, Tag::from_bytes("QUC ")},
    {{113, 117, 99, 0}, Tag::from_bytes("MYN ")},
    {{113, 117, 100, 0}, Tag::from_bytes("QVI ")},
    {{113, 117, 100, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 102, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 103, 0}, Tag::from_bytes("QVI ")},
    {{113, 117, 103, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 104, 0}, Tag::from_bytes("QUH ")},
    {{113, 117, 104, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 107, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 108, 0}, Tag::from_bytes("QUH ")},
    {{113, 117, 108, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 109, 0}, Tag::from_bytes("MYN ")},
    {{113, 117, 112, 0}, Tag::from_bytes("QVI ")},
    {{113, 117, 112, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 114, 0}, Tag::from_bytes("QWH ")},
    {{113, 117, 114, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 115, 0}, Tag::from_bytes("QUH ")},
    {{113, 117, 115, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 118, 0}, Tag::from_bytes("MYN ")},
    {{113, 117, 119, 0}, Tag::from_bytes("QVI ")},
    {{113, 117, 119, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 120, 0}, Tag::from_bytes("QWH ")},
    {{113, 117, 120, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 121, 0}, Tag::from_bytes("QUZ ")},
    {{113, 117, 122, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 97, 0}, Tag::from_bytes("QWH ")},
    {{113, 118, 97, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 99, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 101, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 104, 0}, Tag::from_bytes("QWH ")},
    {{113, 118, 104, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 105, 0}, Tag::from_bytes("QVI ")},
    {{113, 118, 105, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 106, 0}, Tag::from_bytes("QVI ")},
    {{113, 118, 106, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 108, 0}, Tag::from_bytes("QWH ")},
    {{113, 118, 108, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 109, 0}, Tag::from_bytes("QWH ")},
    {{113, 118, 109, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 110, 0}, Tag::from_bytes("QWH ")},
    {{113, 118, 110, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 111, 0}, Tag::from_bytes("QVI ")},
    {{113, 118, 111, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 112, 0}, Tag::from_bytes("QWH ")},
    {{113, 118, 112, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 115, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 119, 0}, Tag::from_bytes("QWH ")},
    {{113, 118, 119, 0}, Tag::from_bytes("QUZ ")},
    {{113, 118, 122, 0}, Tag::from_bytes("QVI ")},
    {{113, 118, 122, 0}, Tag::from_bytes("QUZ ")},
    {{113, 119, 97, 0}, Tag::from_bytes("QWH ")},
    {{113, 119, 97, 0}, Tag::from_bytes("QUZ ")},
    {{113, 119, 99, 0}, Tag::from_bytes("QUZ ")},
    {{113, 119, 104, 0}, Tag::from_bytes("QWH ")},
    {{113, 119, 104, 0}, Tag::from_bytes("QUZ ")},
    {{113, 119, 115, 0}, Tag::from_bytes("QWH ")},
    {{113, 119, 115, 0}, Tag::from_bytes("QUZ ")},
    {{113, 119, 116, 0}, Tag::from_bytes("ATH ")},
    {{113, 120, 97, 0}, Tag::from_bytes("QWH ")},
    {{113, 120, 97, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 99, 0}, Tag::from_bytes("QWH ")},
    {{113, 120, 99, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 104, 0}, Tag::from_bytes("QWH ")},
    {{113, 120, 104, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 108, 0}, Tag::from_bytes("QVI ")},
    {{113, 120, 108, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 110, 0}, Tag::from_bytes("QWH ")},
    {{113, 120, 110, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 111, 0}, Tag::from_bytes("QWH ")},
    {{113, 120, 111, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 112, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 114, 0}, Tag::from_bytes("QVI ")},
    {{113, 120, 114, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 116, 0}, Tag::from_bytes("QWH ")},
    {{113, 120, 116, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 117, 0}, Tag::from_bytes("QUZ ")},
    {{113, 120, 119, 0}, Tag::from_bytes("QWH ")},
    {{113, 120, 119, 0}, Tag::from_bytes("QUZ ")},
    {{114, 97, 103, 0}, Tag::from_bytes("LUH ")},
    {{114, 97, 106, 0}, Tag::from_bytes("RAJ ")},
    {{114, 97, 108, 0}, Tag::from_bytes("QIN ")},
    {{114, 97, 114, 0}, Tag::from_bytes("RAR ")},
    {{114, 98, 98, 0}, Tag::from_bytes("PLG ")},
    {{114, 98, 108, 0}, Tag::from_bytes("BIK ")},
    {{114, 99, 102, 0}, Tag::from_bytes("CPP ")},
    {{114, 101, 106, 0}, Tag::from_bytes("REJ ")},
    {{114, 104, 103, 0}, Tag::from_bytes("RHG ")},
    {{114, 105, 97, 0}, Tag::from_bytes("RIA ")},
    {{114, 105, 102, 0}, Tag::from_bytes("RIF ")},
    {{114, 105, 102, 0}, Tag::from_bytes("BBR ")},
    {{114, 105, 116, 0}, Tag::from_bytes("RIT ")},
    {{114, 107, 105, 0}, Tag::from_bytes("ARK ")},
    {{114, 107, 119, 0}, Tag::from_bytes("RKW ")},
    {{114, 109, 0, 0}, Tag::from_bytes("RMS ")},
    {{114, 109, 99, 0}, Tag::from_bytes("ROY ")},
    {{114, 109, 102, 0}, Tag::from_bytes("ROY ")},
    {{114, 109, 108, 0}, Tag::from_bytes("ROY ")},
    {{114, 109, 110, 0}, Tag::from_bytes("ROY ")},
    {{114, 109, 111, 0}, Tag::from_bytes("ROY ")},
    {{114, 109, 119, 0}, Tag::from_bytes("ROY ")},
    {{114, 109, 121, 0}, Tag::from_bytes("RMY ")},
    {{114, 109, 121, 0}, Tag::from_bytes("ROY ")},
    {{114, 109, 122, 0}, Tag::from_bytes("ARK ")},
    {{114, 110, 0, 0}, Tag::from_bytes("RUN ")},
    {{114, 111, 0, 0}, Tag::from_bytes("ROM ")},
    {{114, 111, 109, 0}, Tag::from_bytes("ROY ")},
    {{114, 111, 112, 0}, Tag::from_bytes("CPP ")},
    {{114, 116, 99, 0}, Tag::from_bytes("QIN ")},
    {{114, 116, 109, 0}, Tag::from_bytes("RTM ")},
    {{114, 117, 0, 0}, Tag::from_bytes("RUS ")},
    {{114, 117, 101, 0}, Tag::from_bytes("RSY ")},
    {{114, 117, 112, 0}, Tag::from_bytes("RUP ")},
    {{114, 119, 0, 0}, Tag::from_bytes("RUA ")},
    {{114, 119, 114, 0}, Tag::from_bytes("MAW ")},
    {{115, 97, 0, 0}, Tag::from_bytes("SAN ")},
    {{115, 97, 104, 0}, Tag::from_bytes("YAK ")},
    {{115, 97, 109, 0}, Tag::from_bytes("PAA ")},
    {{115, 97, 115, 0}, Tag::from_bytes("SAS ")},
    {{115, 97, 116, 0}, Tag::from_bytes("SAT ")},
    {{115, 99, 0, 0}, Tag::from_bytes("SRD ")},
    {{115, 99, 102, 0}, Tag::from_bytes("CPP ")},
    {{115, 99, 104, 0}, Tag::from_bytes("QIN ")},
    {{115, 99, 105, 0}, Tag::from_bytes("CPP ")},
    {{115, 99, 107, 0}, Tag::from_bytes("SAD ")},
    {{115, 99, 110, 0}, Tag::from_bytes("SCN ")},
    {{115, 99, 111, 0}, Tag::from_bytes("SCO ")},
    {{115, 99, 115, 0}, Tag::from_bytes("SCS ")},
    {{115, 99, 115, 0}, Tag::from_bytes("SLA ")},
    {{115, 99, 115, 0}, Tag::from_bytes("ATH ")},
    {{115, 100, 0, 0}, Tag::from_bytes("SND ")},
    {{115, 100, 99, 0}, Tag::from_bytes("SRD ")},
    {{115, 100, 104, 0}, Tag::from_bytes("KUR ")},
    {{115, 100, 110, 0}, Tag::from_bytes("SRD ")},
    {{115, 100, 115, 0}, Tag::from_bytes("BBR ")},
    {{115, 101, 0, 0}, Tag::from_bytes("NSM ")},
    {{115, 101, 101, 0}, Tag::from_bytes("SEE ")},
    {{115, 101, 104, 0}, Tag::from_bytes("SNA ")},
    {{115, 101, 107, 0}, Tag::from_bytes("ATH ")},
    {{115, 101, 108, 0}, Tag::from_bytes("SEL ")},
    {{115, 101, 122, 0}, Tag::from_bytes("QIN ")},
    {{115, 102, 109, 0}, Tag::from_bytes("SFM ")},
    {{115, 102, 109, 0}, Tag::from_bytes("HMN ")},
    {{115, 103, 0, 0}, Tag::from_bytes("SGO ")},
    {{115, 103, 97, 0}, Tag::from_bytes("SGA ")},
    {{115, 103, 99, 0}, Tag::from_bytes("KAL ")},
    {{115, 103, 115, 0}, Tag::from_bytes("SGS ")},
    {{115, 103, 119, 0}, Tag::from_bytes("CHG ")},
    {{115, 104, 0, 0}, Tag::from_bytes("BOS ")},
    {{115, 104, 0, 0}, Tag::from_bytes("HRV ")},
    {{115, 104, 0, 0}, Tag::from_bytes("SRB ")},
    {{115, 104, 105, 0}, Tag::from_bytes("SHI ")},
    {{115, 104, 105, 0}, Tag::from_bytes("BBR ")},
    {{115, 104, 108, 0}, Tag::from_bytes("QIN ")},
    {{115, 104, 110, 0}, Tag::from_bytes("SHN ")},
    {{115, 104, 117, 0}, Tag::from_bytes("ARA ")},
    {{115, 104, 121, 0}, Tag::from_bytes("BBR ")},
    {{115, 105, 0, 0}, Tag::from_bytes("SNH ")},
    {{115, 105, 100, 0}, Tag::from_bytes("SID ")},
    {{115, 105, 122, 0}, Tag::from_bytes("BBR ")},
    {{115, 106, 97, 0}, Tag::from_bytes("SJA ")},
    {{115, 106, 99, 0}, Tag::from_bytes("ZHS ")},
    {{115, 106, 100, 0}, Tag::from_bytes("KSM ")},
    {{115, 106, 101, 0}, Tag::from_bytes("SJE ")},
    {{115, 106, 111, 0}, Tag::from_bytes("SIB ")},
    {{115, 106, 115, 0}, Tag::from_bytes("BBR ")},
    {{115, 106, 117, 0}, Tag::from_bytes("SJU ")},
    {{115, 107, 0, 0}, Tag::from_bytes("SKY ")},
    {{115, 107, 103, 0}, Tag::from_bytes("MLG ")},
    {{115, 107, 114, 0}, Tag::from_bytes("SRK ")},
    {{115, 107, 119, 0}, Tag::from_bytes("CPP ")},
    {{115, 108, 0, 0}, Tag::from_bytes("SLV ")},
    {{115, 109, 0, 0}, Tag::from_bytes("SMO ")},
    {{115, 109, 97, 0}, Tag::from_bytes("SSM ")},
    {{115, 109, 100, 0}, Tag::from_bytes("MBN ")},
    {{115, 109, 106, 0}, Tag::from_bytes("LSM ")},
    {{115, 109, 110, 0}, Tag::from_bytes("ISM ")},
    {{115, 109, 115, 0}, Tag::from_bytes("SKS ")},
    {{115, 109, 116, 0}, Tag::from_bytes("QIN ")},
    {{115, 110, 0, 0}, Tag::from_bytes("SNA0")},
    {{115, 110, 98, 0}, Tag::from_bytes("IBA ")},
    {{115, 110, 107, 0}, Tag::from_bytes("SNK ")},
    {{115, 111, 0, 0}, Tag::from_bytes("SML ")},
    {{115, 111, 112, 0}, Tag::from_bytes("SOP ")},
    {{115, 112, 118, 0}, Tag::from_bytes("ORI ")},
    {{115, 112, 121, 0}, Tag::from_bytes("KAL ")},
    {{115, 113, 0, 0}, Tag::from_bytes("SQI ")},
    {{115, 114, 0, 0}, Tag::from_bytes("SRB ")},
    {{115, 114, 99, 0}, Tag::from_bytes("SRD ")},
    {{115, 114, 109, 0}, Tag::from_bytes("CPP ")},
    {{115, 114, 110, 0}, Tag::from_bytes("CPP ")},
    {{115, 114, 111, 0}, Tag::from_bytes("SRD ")},
    {{115, 114, 114, 0}, Tag::from_bytes("SRR ")},
    {{115, 114, 115, 0}, Tag::from_bytes("ATH ")},
    {{115, 115, 0, 0}, Tag::from_bytes("SWZ ")},
    {{115, 115, 104, 0}, Tag::from_bytes("ARA ")},
    {{115, 116, 0, 0}, Tag::from_bytes("SOT ")},
    {{115, 116, 97, 0}, Tag::from_bytes("CPP ")},
    {{115, 116, 113, 0}, Tag::from_bytes("STQ ")},
    {{115, 116, 114, 0}, Tag::from_bytes("STR ")},
    {{115, 116, 118, 0}, Tag::from_bytes("SIG ")},
    {{115, 117, 0, 0}, Tag::from_bytes("SUN ")},
    {{115, 117, 107, 0}, Tag::from_bytes("SUK ")},
    {{115, 117, 113, 0}, Tag::from_bytes("SUR ")},
    {{115, 118, 0, 0}, Tag::from_bytes("SVE ")},
    {{115, 118, 97, 0}, Tag::from_bytes("SVA ")},
    {{115, 118, 99, 0}, Tag::from_bytes("CPP ")},
    {{115, 119, 0, 0}, Tag::from_bytes("SWK ")},
    {{115, 119, 98, 0}, Tag::from_bytes("CMR ")},
    {{115, 119, 99, 0}, Tag::from_bytes("SWK ")},
    {{115, 119, 104, 0}, Tag::from_bytes("SWK ")},
    {{115, 119, 110, 0}, Tag::from_bytes("BBR ")},
    {{115, 119, 118, 0}, Tag::from_bytes("MAW ")},
    {{115, 120, 117, 0}, Tag::from_bytes("SXU ")},
    {{115, 121, 99, 0}, Tag::from_bytes("SYR ")},
    {{115, 121, 108, 0}, Tag::from_bytes("SYL ")},
    {{115, 121, 114, 0}, Tag::from_bytes("SYR ")},
    {{115, 122, 108, 0}, Tag::from_bytes("SZL ")},
    {{116, 97, 0, 0}, Tag::from_bytes("TAM ")},
    {{116, 97, 97, 0}, Tag::from_bytes("ATH ")},
    {{116, 97, 98, 0}, Tag::from_bytes("TAB ")},
    {{116, 97, 113, 0}, Tag::from_bytes("TAQ ")},
    {{116, 97, 113, 0}, Tag::from_bytes("TMH ")},
    {{116, 97, 113, 0}, Tag::from_bytes("BBR ")},
    {{116, 97, 115, 0}, Tag::from_bytes("CPP ")},
    {{116, 97, 117, 0}, Tag::from_bytes("ATH ")},
    {{116, 98, 118, 0}, Tag::from_bytes("TBV ")},
    {{116, 99, 98, 0}, Tag::from_bytes("ATH ")},
    {{116, 99, 101, 0}, Tag::from_bytes("ATH ")},
    {{116, 99, 104, 0}, Tag::from_bytes("CPP ")},
    {{116, 99, 112, 0}, Tag::from_bytes("QIN ")},
    {{116, 99, 115, 0}, Tag::from_bytes("CPP ")},
    {{116, 99, 121, 0}, Tag::from_bytes("TUL ")},
    {{116, 99, 122, 0}, Tag::from_bytes("QIN ")},
    {{116, 100, 99, 0}, Tag::from_bytes("TDC ")},
    {{116, 100, 100, 0}, Tag::from_bytes("TDD ")},
    {{116, 100, 120, 0}, Tag::from_bytes("MLG ")},
    {{116, 101, 0, 0}, Tag::from_bytes("TEL ")},
    {{116, 101, 99, 0}, Tag::from_bytes("KAL ")},
    {{116, 101, 109, 0}, Tag::from_bytes("TMN ")},
    {{116, 101, 116, 0}, Tag::from_bytes("TET ")},
    {{116, 101, 122, 0}, Tag::from_bytes("BBR ")},
    {{116, 102, 110, 0}, Tag::from_bytes("ATH ")},
    {{116, 103, 0, 0}, Tag::from_bytes("TAJ ")},
    {{116, 103, 104, 0}, Tag::from_bytes("CPP ")},
    {{116, 103, 106, 0}, Tag::from_bytes("NIS ")},
    {{116, 103, 120, 0}, Tag::from_bytes("ATH ")},
    {{116, 104, 0, 0}, Tag::from_bytes("THA ")},
    {{116, 104, 112, 0}, Tag::from_bytes("THP ")},
    {{116, 104, 116, 0}, Tag::from_bytes("ATH ")},
    {{116, 104, 118, 0}, Tag::from_bytes("THV ")},
    {{116, 104, 118, 0}, Tag::from_bytes("TMH ")},
    {{116, 104, 118, 0}, Tag::from_bytes("BBR ")},
    {{116, 104, 122, 0}, Tag::from_bytes("THZ ")},
    {{116, 104, 122, 0}, Tag::from_bytes("TMH ")},
    {{116, 104, 122, 0}, Tag::from_bytes("BBR ")},
    {{116, 105, 0, 0}, Tag::from_bytes("TGY ")},
    {{116, 105, 97, 0}, Tag::from_bytes("BBR ")},
    {{116, 105, 103, 0}, Tag::from_bytes("TGR ")},
    {{116, 105, 118, 0}, Tag::from_bytes("TIV ")},
    {{116, 106, 108, 0}, Tag::from_bytes("TJL ")},
    {{116, 106, 111, 0}, Tag::from_bytes("BBR ")},
    {{116, 107, 0, 0}, Tag::from_bytes("TKM ")},
    {{116, 107, 103, 0}, Tag::from_bytes("MLG ")},
    {{116, 108, 0, 0}, Tag::from_bytes("TGL ")},
    {{116, 108, 105, 0}, Tag::from_bytes("TLI ")},
    {{116, 108, 121, 0}, Tag::from_bytes("TLY ")},
    {{116, 109, 103, 0}, Tag::from_bytes("CPP ")},
    {{116, 109, 104, 0}, Tag::from_bytes("TMH ")},
    {{116, 109, 104, 0}, Tag::from_bytes("BBR ")},
    {{116, 109, 119, 0}, Tag::from_bytes("MLY ")},
    {{116, 110, 0, 0}, Tag::from_bytes("TNA ")},
    {{116, 110, 102, 0}, Tag::from_bytes("DRI ")},
    {{116, 110, 102, 0}, Tag::from_bytes("FAR ")},
    {{116, 111, 0, 0}, Tag::from_bytes("TGN ")},
    {{116, 111, 100, 0}, Tag::from_bytes("TOD0")},
    {{116, 111, 105, 0}, Tag::from_bytes("TNG ")},
    {{116, 111, 106, 0}, Tag::from_bytes("MYN ")},
    {{116, 111, 108, 0}, Tag::from_bytes("ATH ")},
    {{116, 111, 114, 0}, Tag::from_bytes("BAD0")},
    {{116, 112, 105, 0}, Tag::from_bytes("TPI ")},
    {{116, 112, 105, 0}, Tag::from_bytes("CPP ")},
    {{116, 114, 0, 0}, Tag::from_bytes("TRK ")},
    {{116, 114, 102, 0}, Tag::from_bytes("CPP ")},
    {{116, 114, 117, 0}, Tag::from_bytes("TUA ")},
    {{116, 114, 117, 0}, Tag::from_bytes("SYR ")},
    {{116, 115, 0, 0}, Tag::from_bytes("TSG ")},
    {{116, 115, 106, 0}, Tag::from_bytes("TSJ ")},
    {{116, 116, 0, 0}, Tag::from_bytes("TAT ")},
    {{116, 116, 99, 0}, Tag::from_bytes("MYN ")},
    {{116, 116, 109, 0}, Tag::from_bytes("ATH ")},
    {{116, 116, 113, 0}, Tag::from_bytes("TTQ ")},
    {{116, 116, 113, 0}, Tag::from_bytes("TMH ")},
    {{116, 116, 113, 0}, Tag::from_bytes("BBR ")},
    {{116, 117, 109, 0}, Tag::from_bytes("TUM ")},
    {{116, 117, 115, 0}, Tag::from_bytes("TUS ")},
    {{116, 117, 117, 0}, Tag::from_bytes("ATH ")},
    {{116, 117, 121, 0}, Tag::from_bytes("KAL ")},
    {{116, 118, 108, 0}, Tag::from_bytes("TVL ")},
    {{116, 118, 121, 0}, Tag::from_bytes("CPP ")},
    {{116, 119, 0, 0}, Tag::from_bytes("TWI ")},
    {{116, 119, 0, 0}, Tag::from_bytes("AKA ")},
    {{116, 120, 99, 0}, Tag::from_bytes("ATH ")},
    {{116, 120, 121, 0}, Tag::from_bytes("MLG ")},
    {{116, 121, 0, 0}, Tag::from_bytes("THT ")},
    {{116, 121, 118, 0}, Tag::from_bytes("TUV ")},
    {{116, 121, 122, 0}, Tag::from_bytes("TYZ ")},
    {{116, 122, 104, 0}, Tag::from_bytes("MYN ")},
    {{116, 122, 106, 0}, Tag::from_bytes("MYN ")},
    {{116, 122, 109, 0}, Tag::from_bytes("TZM ")},
    {{116, 122, 109, 0}, Tag::from_bytes("BBR ")},
    {{116, 122, 111, 0}, Tag::from_bytes("TZO ")},
    {{116, 122, 111, 0}, Tag::from_bytes("MYN ")},
    {{117, 98, 108, 0}, Tag::from_bytes("BIK ")},
    {{117, 100, 105, 0}, Tag::from_bytes("UDI ")},
    {{117, 100, 109, 0}, Tag::from_bytes("UDM ")},
    {{117, 103, 0, 0}, Tag::from_bytes("UYG ")},
    {{117, 107, 0, 0}, Tag::from_bytes("UKR ")},
    {{117, 107, 105, 0}, Tag::from_bytes("KUI ")},
    {{117, 108, 110, 0}, Tag::from_bytes("CPP ")},
    {{117, 109, 98, 0}, Tag::from_bytes("UMB ")},
    {{117, 110, 114, 0}, Tag::from_bytes("MUN ")},
    {{117, 114, 0, 0}, Tag::from_bytes("URD ")},
    {{117, 114, 107, 0}, Tag::from_bytes("MLY ")},
    {{117, 115, 112, 0}, Tag::from_bytes("MYN ")},
    {{117, 122, 0, 0}, Tag::from_bytes("UZB ")},
    {{117, 122, 110, 0}, Tag::from_bytes("UZB ")},
    {{117, 122, 115, 0}, Tag::from_bytes("UZB ")},
    {{118, 97, 112, 0}, Tag::from_bytes("QIN ")},
    {{118, 101, 0, 0}, Tag::from_bytes("VEN ")},
    {{118, 101, 99, 0}, Tag::from_bytes("VEC ")},
    {{118, 105, 0, 0}, Tag::from_bytes("VIT ")},
    {{118, 105, 99, 0}, Tag::from_bytes("CPP ")},
    {{118, 107, 107, 0}, Tag::from_bytes("MLY ")},
    {{118, 107, 112, 0}, Tag::from_bytes("CPP ")},
    {{118, 107, 116, 0}, Tag::from_bytes("MLY ")},
    {{118, 108, 115, 0}, Tag::from_bytes("FLE ")},
    {{118, 109, 119, 0}, Tag::from_bytes("MAK ")},
    {{118, 111, 0, 0}, Tag::from_bytes("VOL ")},
    {{118, 114, 111, 0}, Tag::from_bytes("VRO ")},
    {{118, 114, 111, 0}, Tag::from_bytes("ETI ")},
    {{118, 115, 110, 0}, Tag::from_bytes("SAN ")},
    {{119, 97, 0, 0}, Tag::from_bytes("WLN ")},
    {{119, 97, 114, 0}, Tag::from_bytes("WAR ")},
    {{119, 98, 108, 0}, Tag::from_bytes("WBL ")},
    {{119, 98, 109, 0}, Tag::from_bytes("WA  ")},
    {{119, 98, 114, 0}, Tag::from_bytes("WAG ")},
    {{119, 98, 114, 0}, Tag::from_bytes("RAJ ")},
    {{119, 99, 105, 0}, Tag::from_bytes("WCI ")},
    {{119, 100, 116, 0}, Tag::from_bytes("WDT ")},
    {{119, 101, 97, 0}, Tag::from_bytes("KRN ")},
    {{119, 101, 115, 0}, Tag::from_bytes("CPP ")},
    {{119, 101, 117, 0}, Tag::from_bytes("QIN ")},
    {{119, 108, 99, 0}, Tag::from_bytes("CMR ")},
    {{119, 108, 101, 0}, Tag::from_bytes("SIG ")},
    {{119, 108, 107, 0}, Tag::from_bytes("ATH ")},
    {{119, 110, 105, 0}, Tag::from_bytes("CMR ")},
    {{119, 111, 0, 0}, Tag::from_bytes("WLF ")},
    {{119, 114, 121, 0}, Tag::from_bytes("MAW ")},
    {{119, 115, 103, 0}, Tag::from_bytes("GON ")},
    {{119, 116, 109, 0}, Tag::from_bytes("WTM ")},
    {{119, 117, 117, 0}, Tag::from_bytes("ZHS ")},
    {{119, 121, 97, 0}, Tag::from_bytes("WDT ")},
    {{119, 121, 97, 0}, Tag::from_bytes("WYN ")},
    {{119, 121, 110, 0}, Tag::from_bytes("WYN ")},
    {{120, 97, 108, 0}, Tag::from_bytes("KLM ")},
    {{120, 97, 108, 0}, Tag::from_bytes("TOD ")},
    {{120, 97, 110, 0}, Tag::from_bytes("SEK ")},
    {{120, 104, 0, 0}, Tag::from_bytes("XHS ")},
    {{120, 106, 98, 0}, Tag::from_bytes("XJB ")},
    {{120, 107, 102, 0}, Tag::from_bytes("XKF ")},
    {{120, 109, 103, 0}, Tag::from_bytes("BML ")},
    {{120, 109, 109, 0}, Tag::from_bytes("MLY ")},
    {{120, 109, 109, 0}, Tag::from_bytes("CPP ")},
    {{120, 109, 118, 0}, Tag::from_bytes("MLG ")},
    {{120, 109, 119, 0}, Tag::from_bytes("MLG ")},
    {{120, 110, 106, 0}, Tag::from_bytes("SXT ")},
    {{120, 110, 113, 0}, Tag::from_bytes("SXT ")},
    {{120, 110, 114, 0}, Tag::from_bytes("DGR ")},
    {{120, 111, 103, 0}, Tag::from_bytes("XOG ")},
    {{120, 112, 101, 0}, Tag::from_bytes("XPE ")},
    {{120, 112, 101, 0}, Tag::from_bytes("KPL ")},
    {{120, 115, 108, 0}, Tag::from_bytes("SSL ")},
    {{120, 115, 108, 0}, Tag::from_bytes("SLA ")},
    {{120, 115, 108, 0}, Tag::from_bytes("ATH ")},
    {{120, 115, 116, 0}, Tag::from_bytes("SIG ")},
    {{120, 117, 98, 0}, Tag::from_bytes("XUB ")},
    {{120, 117, 106, 0}, Tag::from_bytes("XUJ ")},
    {{120, 117, 112, 0}, Tag::from_bytes("ATH ")},
    {{120, 119, 111, 0}, Tag::from_bytes("TOD ")},
    {{121, 97, 106, 0}, Tag::from_bytes("BAD0")},
    {{121, 97, 111, 0}, Tag::from_bytes("YAO ")},
    {{121, 97, 112, 0}, Tag::from_bytes("YAP ")},
    {{121, 98, 98, 0}, Tag::from_bytes("BML ")},
    {{121, 98, 100, 0}, Tag::from_bytes("ARK ")},
    {{121, 99, 114, 0}, Tag::from_bytes("CPP ")},
    {{121, 100, 100, 0}, Tag::from_bytes("JII ")},
    {{121, 103, 112, 0}, Tag::from_bytes("YGP ")},
    {{121, 105, 0, 0}, Tag::from_bytes("JII ")},
    {{121, 105, 104, 0}, Tag::from_bytes("JII ")},
    {{121, 110, 97, 0}, Tag::from_bytes("YNA ")},
    {{121, 111, 0, 0}, Tag::from_bytes("YBA ")},
    {{121, 111, 115, 0}, Tag::from_bytes("QIN ")},
    {{121, 117, 97, 0}, Tag::from_bytes("MYN ")},
    {{121, 117, 101, 0}, Tag::from_bytes("ZHH ")},
    {{121, 117, 102, 0}, Tag::from_bytes("YUF ")},
    {{121, 119, 113, 0}, Tag::from_bytes("YWQ ")},
    {{122, 97, 0, 0}, Tag::from_bytes("ZHA ")},
    {{122, 99, 104, 0}, Tag::from_bytes("ZHA ")},
    {{122, 100, 106, 0}, Tag::from_bytes("CMR ")},
    {{122, 101, 97, 0}, Tag::from_bytes("ZEA ")},
    {{122, 101, 104, 0}, Tag::from_bytes("ZHA ")},
    {{122, 101, 110, 0}, Tag::from_bytes("BBR ")},
    {{122, 103, 98, 0}, Tag::from_bytes("ZHA ")},
    {{122, 103, 104, 0}, Tag::from_bytes("ZGH ")},
    {{122, 103, 104, 0}, Tag::from_bytes("BBR ")},
    {{122, 103, 109, 0}, Tag::from_bytes("ZHA ")},
    {{122, 103, 110, 0}, Tag::from_bytes("ZHA ")},
    {{122, 104, 0, 0}, Tag::from_bytes("ZHS ")},
    {{122, 104, 100, 0}, Tag::from_bytes("ZHA ")},
    {{122, 104, 110, 0}, Tag::from_bytes("ZHA ")},
    {{122, 107, 98, 0}, Tag::from_bytes("KHA ")},
    {{122, 108, 106, 0}, Tag::from_bytes("ZHA ")},
    {{122, 108, 109, 0}, Tag::from_bytes("MLY ")},
    {{122, 108, 110, 0}, Tag::from_bytes("ZHA ")},
    {{122, 108, 113, 0}, Tag::from_bytes("ZHA ")},
    {{122, 109, 105, 0}, Tag::from_bytes("MLY ")},
    {{122, 109, 122, 0}, Tag::from_bytes("BAD0")},
    {{122, 110, 101, 0}, Tag::from_bytes("ZND ")},
    {{122, 111, 109, 0}, Tag::from_bytes("QIN ")},
    {{122, 113, 101, 0}, Tag::from_bytes("ZHA ")},
    {{122, 115, 109, 0}, Tag::from_bytes("MLY ")},
    {{122, 117, 0, 0}, Tag::from_bytes("ZUL ")},
    {{122, 117, 109, 0}, Tag::from_bytes("LRC ")},
    {{122, 121, 98, 0}, Tag::from_bytes("ZHA ")},
    {{122, 121, 103, 0}, Tag::from_bytes("ZHA ")},
    {{122, 121, 106, 0}, Tag::from_bytes("ZHA ")},
    {{122, 121, 110, 0}, Tag::from_bytes("ZHA ")},
    {{122, 121, 112, 0}, Tag::from_bytes("QIN ")},
    {{122, 122, 97, 0}, Tag::from_bytes("ZZA ")},
    {{122, 122, 106, 0}, Tag::from_bytes("ZHA ")},
}};

// Port of `ThreeTags`: the at-most-three tags a language resolves to.
class ThreeTags {
public:
    static constexpr size_t CAPACITY = 3;

    /// Port of `SmallVec::push`: the fourth tag is dropped, which the
    /// callers guard against with `is_full`.
    void push(Tag tag) {
        if (len_ < CAPACITY) items_[len_++] = tag;
    }
    [[nodiscard]] bool is_full() const { return len_ >= CAPACITY; }
    /// Port of `SmallVec::left`: how many more fit.
    [[nodiscard]] size_t left() const { return CAPACITY - len_; }
    [[nodiscard]] size_t size() const { return len_; }
    [[nodiscard]] const Tag* data() const { return items_; }
    [[nodiscard]] const Tag& operator[](size_t i) const { return items_[i]; }
    [[nodiscard]] const Tag* begin() const { return items_; }
    [[nodiscard]] const Tag* end() const { return items_ + len_; }

private:
    Tag items_[CAPACITY]{};
    size_t len_ = 0;
};

}

namespace harfrust::tag_table {

/// Port of `lang_matches`: `language` starts with `spec`, followed by
/// nothing or a `-`.
bool lang_matches(std::string_view language, std::string_view spec) {
    if (language.substr(0, spec.size()) != spec) return false;
    return language.size() == spec.size() ||
           (language.size() > spec.size() && language[spec.size()] == '-');
}

/// Port of `subtag_matches`: `subtag` occurs in `language` at a
/// boundary.
bool subtag_matches(std::string_view language, std::string_view subtag) {
    for (size_t i = 0; i + subtag.size() <= language.size(); ++i) {
        if (language.substr(i, subtag.size()) != subtag) continue;
        if (i + subtag.size() == language.size()) return true;
        const char c = language[i + subtag.size()];
        const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                          (c >= '0' && c <= '9');
        if (!alnum) return true;
    }
    return false;
}

/// Port of `strncmp`: the first `n` bytes of `language` are `spec`.
bool strncmp(std::string_view language, std::string_view spec, size_t n) {
    return language.substr(0, n) == spec.substr(0, n);
}

/// Port of `tags_from_complex_language`.
bool tags_from_complex_language(std::string_view language, ThreeTags& tags) {
    if (subtag_matches(language, "-fonnapa")) {
        tags.push(Tag::from_bytes("APPH"));
        return true;
    }
    if (subtag_matches(language, "-polyton")) {
        tags.push(Tag::from_bytes("PGR "));
        return true;
    }
    if (subtag_matches(language, "-arevmda")) {
        tags.push(Tag::from_bytes("HYE "));
        return true;
    }
    if (subtag_matches(language, "-provenc")) {
        tags.push(Tag::from_bytes("PRO "));
        return true;
    }
    if (subtag_matches(language, "-fonipa")) {
        tags.push(Tag::from_bytes("IPPH"));
        return true;
    }
    if (subtag_matches(language, "-fonupa")) {
        tags.push(Tag::from_bytes("UPPH"));
        return true;
    }
    if (subtag_matches(language, "-geok")) {
        tags.push(Tag::from_bytes("KGE "));
        return true;
    }
    if (subtag_matches(language, "-syre")) {
        tags.push(Tag::from_bytes("SYRE"));
        return true;
    }
    if (subtag_matches(language, "-syrj")) {
        tags.push(Tag::from_bytes("SYRJ"));
        return true;
    }
    if (subtag_matches(language, "-syrn")) {
        tags.push(Tag::from_bytes("SYRN"));
        return true;
    }
    switch (uint8_t(language.empty() ? 0 : language[0])) {
        case 'a': {
            if (language.substr(1) == "rt-lojban") {
                tags.push(Tag::from_bytes("JBO "));
                return true;
            }
            break;
        }
        case 'c': {
            if (lang_matches(language.substr(1), "do-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "do-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "jy-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "jy-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "mn-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "mn-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "np-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "np-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "px-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "px-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "sp-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "sp-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "zh-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "zh-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "zo-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "zo-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "do-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "do-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "jy-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "jy-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "mn-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "mn-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "np-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "np-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "px-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "px-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "sp-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "sp-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "zh-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "zh-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "zo-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "zo-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "do-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "do-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "do-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "jy-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "jy-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "jy-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "mn-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "mn-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "mn-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "np-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "np-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "np-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "px-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "px-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "px-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "sp-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "sp-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "sp-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "zh-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "zh-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "zh-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "zo-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "zo-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "zo-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            break;
        }
        case 'g': {
            if (lang_matches(language.substr(1), "an-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "an-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "an-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "an-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "a-latg")) {
                tags.push(Tag::from_bytes("IRT "));
                return true;
            }
            if (strncmp(language.substr(1), "an-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "an-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "an-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            break;
        }
        case 'h': {
            if (lang_matches(language.substr(1), "ak-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "ak-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "nm-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "nm-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "sn-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "sn-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "ak-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "ak-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "nm-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "nm-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "sn-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "sn-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "ak-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "ak-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "ak-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "nm-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "nm-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "nm-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "sn-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "sn-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "sn-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            break;
        }
        case 'i': {
            if (language.substr(1) == "-navajo") {
                tags.push(Tag::from_bytes("NAV "));
                tags.push(Tag::from_bytes("ATH "));
                return true;
            }
            if (language.substr(1) == "-hak") {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (language.substr(1) == "-lux") {
                tags.push(Tag::from_bytes("LTZ "));
                return true;
            }
            break;
        }
        case 'l': {
            if (lang_matches(language.substr(1), "uh-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "uh-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "uh-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "uh-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (lang_matches(language.substr(1), "zh-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (strncmp(language.substr(1), "uh-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "uh-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "uh-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            break;
        }
        case 'm': {
            if (lang_matches(language.substr(1), "np-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "np-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "np-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "np-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "np-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "np-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "np-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "nw-", 3) && subtag_matches(language, "-th")) {
                tags.push(Tag::from_bytes("MONT"));
                return true;
            }
            break;
        }
        case 'n': {
            if (lang_matches(language.substr(1), "an-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "an-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "an-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "an-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "an-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "an-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "an-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (language.substr(1) == "o-bok") {
                tags.push(Tag::from_bytes("NOR "));
                return true;
            }
            if (language.substr(1) == "o-nyn") {
                tags.push(Tag::from_bytes("NYN "));
                return true;
            }
            break;
        }
        case 'r': {
            if (strncmp(language.substr(1), "o-", 2) && subtag_matches(language, "-md")) {
                tags.push(Tag::from_bytes("MOL "));
                tags.push(Tag::from_bytes("ROM "));
                return true;
            }
            break;
        }
        case 's': {
            if (lang_matches(language.substr(1), "jc-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "jc-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "jc-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "jc-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "jc-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "jc-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "jc-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            break;
        }
        case 'w': {
            if (lang_matches(language.substr(1), "uu-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "uu-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "uu-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "uu-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (strncmp(language.substr(1), "uu-", 3) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "uu-", 3) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "uu-", 3) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            break;
        }
        case 'y': {
            if (lang_matches(language.substr(1), "ue-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            break;
        }
        case 'z': {
            if (lang_matches(language.substr(1), "h-hant-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (lang_matches(language.substr(1), "h-hant-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (language.substr(1) == "h-min-nan") {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "h-hans")) {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (lang_matches(language.substr(1), "h-hant")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            if (language.substr(1) == "h-min") {
                tags.push(Tag::from_bytes("ZHS "));
                return true;
            }
            if (strncmp(language.substr(1), "h-", 2) && subtag_matches(language, "-hk")) {
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "h-", 2) && subtag_matches(language, "-mo")) {
                tags.push(Tag::from_bytes("ZHTM"));
                tags.push(Tag::from_bytes("ZHH "));
                return true;
            }
            if (strncmp(language.substr(1), "h-", 2) && subtag_matches(language, "-tw")) {
                tags.push(Tag::from_bytes("ZHT "));
                return true;
            }
            break;
        }
        default: break;
    }
    return false;
    return false;
}

} // namespace harfrust::tag_table
