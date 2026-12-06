// Port of fontdb-0.24.0/src/lib.rs

#include "lib.hpp"

#include "mmap.hpp"

#include <algorithm>
#include <cstdio>
#include <span>
#include <set>
#include <string>

#include "ttf_parser/mod.hpp"
#include "ttf_parser/name.hpp"
#include "ttf_parser/os2.hpp"

namespace fontdb {

uint16_t stretch_to_number(Stretch s) {
    return static_cast<uint16_t>(s) + 1;
}

/// Macintosh Roman to UTF-16 encoding table (port of fontdb's `MAC_ROMAN`).
static const uint16_t MAC_ROMAN[256] = {
    0x0000, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0007,
    0x0008, 0x0009, 0x000A, 0x000B, 0x000C, 0x000D, 0x000E, 0x000F,
    0x0010, 0x2318, 0x21E7, 0x2325, 0x2303, 0x0015, 0x0016, 0x0017,
    0x0018, 0x0019, 0x001A, 0x001B, 0x001C, 0x001D, 0x001E, 0x001F,
    0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027,
    0x0028, 0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F,
    0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037,
    0x0038, 0x0039, 0x003A, 0x003B, 0x003C, 0x003D, 0x003E, 0x003F,
    0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047,
    0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 0x004D, 0x004E, 0x004F,
    0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057,
    0x0058, 0x0059, 0x005A, 0x005B, 0x005C, 0x005D, 0x005E, 0x005F,
    0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067,
    0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,
    0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077,
    0x0078, 0x0079, 0x007A, 0x007B, 0x007C, 0x007D, 0x007E, 0x007F,
    0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1,
    0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5, 0x00E7, 0x00E9, 0x00E8,
    0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3,
    0x00F2, 0x00F4, 0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC,
    0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x00DF,
    0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8,
    0x221E, 0x00B1, 0x2264, 0x2265, 0x00A5, 0x00B5, 0x2202, 0x2211,
    0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8,
    0x00BF, 0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB,
    0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5, 0x0152, 0x0153,
    0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA,
    0x00FF, 0x0178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02,
    0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1,
    0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4,
    0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9, 0x0131, 0x02C6, 0x02DC,
    0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7,
};

Database::Database() = default;

ID Database::push_face_info(FaceInfo info) {
    // Port of `Database::push_face_info` / `SlotMap::insert_with_key`.
    ID id;
    if (!faces_.empty() && !faces_.back().occupied) {
        id = ID{uint32_t(faces_.size() - 1), faces_.back().generation};
    } else {
        id = ID{uint32_t(faces_.size()), 0};
        faces_.push_back(Slot{});
    }
    auto& slot = faces_[id.idx];
    slot.occupied = true;
    info.id = id;
    slot.info = std::move(info);
    return id;
}

void Database::load_font_data(std::vector<uint8_t> data) {
    load_font_source(Source::binary(std::make_shared<const std::vector<uint8_t>>(std::move(data))));
}

namespace {

std::optional<FaceInfo> parse_face_info(const Source& source, std::span<const uint8_t> data,
                                        uint32_t index) {
    // Port of `parse_face_info`.
    auto raw_face = ttf_parser::RawFace::parse(data, index);
    if (!raw_face) return std::nullopt; // MalformedFont

    // --- parse_names ---
    constexpr auto NAME_TAG = ttf_parser::Tag::from_bytes("name");
    auto name_data = raw_face->table(NAME_TAG);
    if (!name_data) return std::nullopt;
    auto name_table = ttf_parser::parse_name_table(*name_data);
    if (!name_table) return std::nullopt;

    // Port of `collect_families` + `name_to_unicode`.
    auto collect_families = [](uint16_t wanted_id, const ttf_parser::Names& names)
        -> std::vector<std::pair<std::string, ttf_parser::Language>> {
        std::vector<std::pair<std::string, ttf_parser::Language>> families;
        auto to_unicode = [](const ttf_parser::Name& n) -> std::optional<std::string> {
            if (ttf_parser::name_is_unicode(n)) {
                if (n.name.size() % 2 != 0) return std::nullopt;
                std::string out;
                out.reserve(n.name.size() / 2);
                for (size_t i = 0; i + 1 < n.name.size(); i += 2) {
                    uint32_t cp = (uint32_t(n.name[i]) << 8) | n.name[i + 1];
                    // Port of `String::from_utf16`: reject unpaired surrogates.
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (i + 3 >= n.name.size()) return std::nullopt;
                        const uint32_t lo = (uint32_t(n.name[i + 2]) << 8) | n.name[i + 3];
                        if (lo < 0xDC00 || lo > 0xDFFF) return std::nullopt;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        i += 2;
                        // Encode UTF-8 (4 bytes).
                        out += char(0xF0 | (cp >> 18));
                        out += char(0x80 | ((cp >> 12) & 0x3F));
                        out += char(0x80 | ((cp >> 6) & 0x3F));
                        out += char(0x80 | (cp & 0x3F));
                        continue;
                    }
                    if (cp >= 0xDC00 && cp <= 0xDFFF) return std::nullopt;
                    if (cp < 0x80) {
                        out += char(cp);
                    } else if (cp < 0x800) {
                        out += char(0xC0 | (cp >> 6));
                        out += char(0x80 | (cp & 0x3F));
                    } else {
                        out += char(0xE0 | (cp >> 12));
                        out += char(0x80 | ((cp >> 6) & 0x3F));
                        out += char(0x80 | (cp & 0x3F));
                    }
                }
                return out;
            }
            // MacRoman encoding (encoding 0 on Macintosh).
            if (n.platform_id == ttf_parser::PlatformId::Macintosh && n.encoding_id == 0) {
                // Port of the `MAC_ROMAN` table.
                std::string out;
                for (uint8_t b : n.name) {
                    const uint32_t cp = MAC_ROMAN[b];
                    if (cp < 0x80) {
                        out += char(cp);
                    } else if (cp < 0x800) {
                        out += char(0xC0 | (cp >> 6));
                        out += char(0x80 | (cp & 0x3F));
                    } else {
                        out += char(0xE0 | (cp >> 12));
                        out += char(0x80 | ((cp >> 6) & 0x3F));
                        out += char(0x80 | (cp & 0x3F));
                    }
                }
                return out;
            }
            return std::nullopt;
        };

        for (uint16_t i = 0; i < names.len(); ++i) {
            auto n = names.get(i);
            if (!n) continue;
            if (n->name_id == wanted_id && ttf_parser::name_is_unicode(*n)) {
                if (auto v = to_unicode(*n)) {
                    families.emplace_back(std::move(*v), ttf_parser::name_language(*n));
                }
            }
        }

        // If no Unicode English US family name was found then look for English
        // MacRoman as well.
        const bool has_en_us = std::any_of(families.begin(), families.end(), [](const auto& f) {
            return f.second == ttf_parser::Language::English_UnitedStates;
        });
        if (!has_en_us) {
            for (uint16_t i = 0; i < names.len(); ++i) {
                auto n = names.get(i);
                if (!n) continue;
                if (n->name_id == wanted_id &&
                    n->platform_id == ttf_parser::PlatformId::Macintosh && n->encoding_id == 0) {
                    if (auto v = to_unicode(*n)) {
                        families.emplace_back(std::move(*v), ttf_parser::name_language(*n));
                        break;
                    }
                }
            }
        }
        return families;
    };

    auto families = collect_families(ttf_parser::name_id::TYPOGRAPHIC_FAMILY, *name_table);
    if (families.empty()) {
        families = collect_families(ttf_parser::name_id::FAMILY, *name_table);
    }

    // Make English US the first one.
    if (families.size() > 1) {
        auto it = families.begin();
        for (; it != families.end(); ++it) {
            if (it->second == ttf_parser::Language::English_UnitedStates) break;
        }
        if (it != families.end() && it != families.begin()) std::iter_swap(families.begin(), it);
    }

    if (families.empty()) return std::nullopt; // UnnamedFont

    std::optional<std::string> post_script_name;
    for (uint16_t i = 0; i < name_table->len(); ++i) {
        auto n = name_table->get(i);
        if (!n) continue;
        if (n->name_id != ttf_parser::name_id::POST_SCRIPT_NAME) continue;
        if (!ttf_parser::name_is_unicode(*n) &&
            !(n->platform_id == ttf_parser::PlatformId::Macintosh && n->encoding_id == 0))
            continue;
        // Re-run the same decoding used for families.
        if (ttf_parser::name_is_unicode(*n)) {
            std::string out;
            bool ok = true;
            for (size_t k = 0; k + 1 < n->name.size(); k += 2) {
                uint32_t cp = (uint32_t(n->name[k]) << 8) | n->name[k + 1];
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (k + 3 >= n->name.size()) { ok = false; break; }
                    const uint32_t lo = (uint32_t(n->name[k + 2]) << 8) | n->name[k + 3];
                    if (lo < 0xDC00 || lo > 0xDFFF) { ok = false; break; }
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    k += 2;
                    out += char(0xF0 | (cp >> 18));
                    out += char(0x80 | ((cp >> 12) & 0x3F));
                    out += char(0x80 | ((cp >> 6) & 0x3F));
                    out += char(0x80 | (cp & 0x3F));
                    continue;
                }
                if (cp >= 0xDC00 && cp <= 0xDFFF) { ok = false; break; }
                if (cp < 0x80) out += char(cp);
                else if (cp < 0x800) {
                    out += char(0xC0 | (cp >> 6));
                    out += char(0x80 | (cp & 0x3F));
                } else {
                    out += char(0xE0 | (cp >> 12));
                    out += char(0x80 | ((cp >> 6) & 0x3F));
                    out += char(0x80 | (cp & 0x3F));
                }
            }
            if (ok) post_script_name = std::move(out);
        } else {
            std::string out;
            for (uint8_t b : n->name) {
                const uint32_t cp = MAC_ROMAN[b];
                if (cp < 0x80) out += char(cp);
                else if (cp < 0x800) {
                    out += char(0xC0 | (cp >> 6));
                    out += char(0x80 | (cp & 0x3F));
                } else {
                    out += char(0xE0 | (cp >> 12));
                    out += char(0x80 | ((cp >> 6) & 0x3F));
                    out += char(0x80 | (cp & 0x3F));
                }
            }
            post_script_name = std::move(out);
        }
        break;
    }
    if (!post_script_name) return std::nullopt;

    // --- parse_os2 ---
    Style style = Style::Normal;
    Weight weight = Weight::normal();
    Stretch stretch = Stretch::Normal;
    constexpr auto OS2_TAG = ttf_parser::Tag::from_bytes("OS/2");
    if (auto os2_data = raw_face->table(OS2_TAG)) {
        if (auto table = ttf_parser::OS2Table::parse(*os2_data)) {
            switch (table->style()) {
                case ttf_parser::Style::Normal: style = Style::Normal; break;
                case ttf_parser::Style::Italic: style = Style::Italic; break;
                case ttf_parser::Style::Oblique: style = Style::Oblique; break;
            }
            weight = Weight{table->weight().to_number()};
            stretch = static_cast<Stretch>(int(ttf_parser::width_to_number(table->width())) - 1);
        }
    }

    // --- parse_post ---
    bool monospaced = false;
    bool italic = false;
    constexpr auto POST_TAG = ttf_parser::Tag::from_bytes("post");
    if (auto post_data = raw_face->table(POST_TAG)) {
        const auto& d = *post_data;
        // u32 at offset 12 is non-zero => monospaced.
        monospaced = d.size() < 16 ? true : !(d[12] == 0 && d[13] == 0 && d[14] == 0 && d[15] == 0);
        if (d.size() < 16) monospaced = false;
        // Italic angle as f16.16 at offset 4.
        italic = d.size() < 8 ? false : !(d[4] == 0 && d[5] == 0 && d[6] == 0 && d[7] == 0);
    }

    if (style == Style::Normal && italic) style = Style::Italic;

    FaceInfo info;
    info.id = ID::dummy();
    info.source = source;
    info.index = index;
    info.families = std::move(families);
    info.post_script_name = std::move(*post_script_name);
    info.style = style;
    info.weight = weight;
    info.stretch = stretch;
    info.monospaced = monospaced;
    return info;
}

} // namespace

std::vector<ID> Database::load_font_source(Source source) {
    std::vector<ID> ids;

    // Port of `Source::with_data`. A `File` source is mapped rather than read,
    // matching the `memmap-fonts` feature the reference build enables.
    FaceData face;
    if (source.kind == Source::Kind::Binary || source.kind == Source::Kind::SharedFile) {
        if (!source.data) return ids;
        face = FaceData::from_bytes(source.data);
    } else {
        face = FaceData::from_file(source.path);
        if (!face) return ids;
    }

    const std::span<const uint8_t> bytes(face.data(), face.size());
    const uint32_t n = ttf_parser::fonts_in_collection(bytes).value_or(1);
    for (uint32_t index = 0; index < n; ++index) {
        if (auto info = parse_face_info(source, bytes, index)) {
            ids.push_back(push_face_info(std::move(*info)));
        }
        // Rust logs and skips malformed faces.
    }
    return ids;
}

bool Database::load_font_file(const std::filesystem::path& path) {
    // Port of `load_font_file_impl` with the `memmap-fonts` feature: the file is
    // mapped, not read. `FaceData` falls back to reading when mapping fails.
    // Reading with fread cost ~4.6 ms for a 7.3 MB colour-emoji font against
    // ~0.1 ms for the mapping, which was the whole gap on `text_emojis`.
    FaceData face = FaceData::from_file(path);
    if (!face) return false;

    load_fonts_from_file(path, std::span<const uint8_t>(face.data(), face.size()));
    return true;
}

void Database::load_fonts_from_file(const std::filesystem::path& path,
                                    std::span<const uint8_t> data) {
    const Source source = Source::file(path);
    const uint32_t n = ttf_parser::fonts_in_collection(data).value_or(1);
    for (uint32_t index = 0; index < n; ++index) {
        if (auto info = parse_face_info(source, data, index)) {
            push_face_info(std::move(*info));
        }
    }
}

void Database::load_fonts_dir(const std::filesystem::path& dir) {
    std::vector<std::filesystem::path> seen;
    load_fonts_dir_impl(dir, seen);
}

void Database::load_fonts_dir_impl(const std::filesystem::path& dir,
                                   std::vector<std::filesystem::path>& seen) {
    // Port of `load_fonts_dir_impl` + `canonicalize`.
    std::error_code ec;
    std::vector<std::filesystem::directory_entry> entries;
    for (auto it = std::filesystem::directory_iterator(dir, ec);
         !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
        entries.push_back(*it);
    }
    if (ec && entries.empty()) return;

    for (const auto& entry : entries) {
        const auto path = entry.path();

        std::error_code fec;
        auto file_type = entry.symlink_status(fec);
        if (fec) continue;

        std::filesystem::path canon;
        std::filesystem::file_status type;

        if (!std::filesystem::is_symlink(file_type)) {
            if (!seen.empty()) {
                if (std::find(seen.begin(), seen.end(), path) != seen.end()) continue;
                seen.push_back(path);
            }
            canon = path;
            type = file_type;
        } else {
            if (seen.empty() && std::filesystem::is_directory(file_type)) {
                for (const auto& slot : faces_) {
                    if (!slot.occupied) continue;
                    if (slot.info.source.kind == Source::Kind::Binary) continue;
                    seen.push_back(slot.info.source.path);
                }
            }
            std::error_code sec;
            if (std::filesystem::is_symlink(std::filesystem::symlink_status(path, sec))) continue;
            std::error_code cec;
            canon = std::filesystem::canonical(path, cec);
            if (cec) continue;
            if (std::find(seen.begin(), seen.end(), canon) != seen.end()) continue;
            seen.push_back(canon);
            std::error_code stec;
            type = std::filesystem::status(canon, stec);
            if (stec) continue;
        }

        if (std::filesystem::is_regular_file(type)) {
            auto ext = canon.extension().string();
            if (ext == ".ttf" || ext == ".ttc" || ext == ".TTF" || ext == ".TTC" ||
                ext == ".otf" || ext == ".otc" || ext == ".OTF" || ext == ".OTC") {
                load_font_file(canon);
            }
        } else if (std::filesystem::is_directory(type)) {
            load_fonts_dir_impl(canon, seen);
        }
    }
}

// Port of `Database::load_system_fonts` for the Windows, macOS and Linux branches
// of the Rust source. The C++ port has no `fontconfig`, so on Unix it follows the
// `load_no_fontconfig` fallback (the same one Rust takes when fontconfig is
// unavailable).
void Database::load_system_fonts() {
    std::vector<std::filesystem::path> seen;

#if defined(_WIN32)
    // Port of the `target_os = "windows"` branch.
    if (const char* system_root = std::getenv("SYSTEMROOT")) {
        load_fonts_dir_impl(std::filesystem::path(system_root) / "Fonts", seen);
    } else {
        load_fonts_dir_impl(std::filesystem::path("C:\\Windows\\Fonts\\"), seen);
    }

    if (const char* home = std::getenv("USERPROFILE")) {
        const auto home_path = std::filesystem::path(home);
        load_fonts_dir_impl(home_path / "AppData" / "Local" / "Microsoft" / "Windows" / "Fonts",
                            seen);
        load_fonts_dir_impl(home_path / "AppData" / "Roaming" / "Microsoft" / "Windows" / "Fonts",
                            seen);
    }
#elif defined(__APPLE__)
    // Port of the `target_os = "macos" | "ios"` branch.
    load_fonts_dir_impl("/Library/Fonts", seen);
    load_fonts_dir_impl("/System/Library/Fonts", seen);

    std::error_code aec;
    for (auto it = std::filesystem::directory_iterator("/System/Library/AssetsV2", aec);
         !aec && it != std::filesystem::directory_iterator(); it.increment(aec)) {
        const std::string name = it->path().filename().string();
        if (name.rfind("com_apple_MobileAsset_Font", 0) == 0) {
            load_fonts_dir_impl(it->path(), seen);
        }
    }

    load_fonts_dir_impl("/Network/Library/Fonts", seen);

    if (const char* home = std::getenv("HOME")) {
        load_fonts_dir_impl(std::filesystem::path(home) / "Library" / "Fonts", seen);
    }
    load_fonts_dir_impl("/usr/local/share/fonts/", seen);
    load_fonts_dir_impl("/usr/share/fonts/", seen);
#else
    // Port of `load_no_fontconfig` (the `unix` branch without the `fontconfig`
    // feature): the well-known font directories plus the per-user ones.
    load_fonts_dir_impl("/usr/share/fonts/", seen);
    load_fonts_dir_impl("/usr/local/share/fonts/", seen);

    if (const char* home = std::getenv("HOME")) {
        const auto home_path = std::filesystem::path(home);
        load_fonts_dir_impl(home_path / ".fonts", seen);
        load_fonts_dir_impl(home_path / ".local" / "share" / "fonts", seen);
    }
#endif
}

std::string_view Database::family_name(const Family& family) const {
    switch (family.kind) {
        case Family::Kind::Name: return family.name;
        case Family::Kind::Serif: return family_serif_;
        case Family::Kind::SansSerif: return family_sans_serif_;
        case Family::Kind::Cursive: return family_cursive_;
        case Family::Kind::Fantasy: return family_fantasy_;
        case Family::Kind::Monospace: return family_monospace_;
    }
    return {};
}

namespace {

/// Port of `find_best_match`.
std::optional<size_t> find_best_match(const std::vector<const FaceInfo*>& candidates,
                                      const Query& query) {
    std::vector<size_t> matching_set;
    matching_set.reserve(candidates.size());
    for (size_t i = 0; i < candidates.size(); ++i) matching_set.push_back(i);

    // Step 4a (`font-stretch`).
    const bool exact_stretch = std::any_of(matching_set.begin(), matching_set.end(),
                                           [&](size_t i) {
                                               return candidates[i]->stretch == query.stretch;
                                           });
    Stretch matching_stretch = query.stretch;
    if (!exact_stretch) {
        if (stretch_to_number(query.stretch) <= stretch_to_number(Stretch::Normal)) {
            // Closest narrower first.
            std::optional<size_t> best;
            uint16_t best_delta = 0;
            for (size_t i : matching_set) {
                if (stretch_to_number(candidates[i]->stretch) <
                    stretch_to_number(query.stretch)) {
                    const uint16_t delta = uint16_t(stretch_to_number(query.stretch) -
                                                    stretch_to_number(candidates[i]->stretch));
                    if (!best || delta < best_delta) {
                        best = i;
                        best_delta = delta;
                    }
                }
            }
            if (best) {
                matching_stretch = candidates[*best]->stretch;
            } else {
                std::optional<size_t> best2;
                uint16_t best2_delta = 0;
                for (size_t i : matching_set) {
                    const uint16_t delta = uint16_t(stretch_to_number(candidates[i]->stretch) -
                                                    stretch_to_number(query.stretch));
                    if (!best2 || delta < best2_delta) {
                        best2 = i;
                        best2_delta = delta;
                    }
                }
                if (!best2) return std::nullopt;
                matching_stretch = candidates[*best2]->stretch;
            }
        } else {
            // Closest wider first.
            std::optional<size_t> best;
            uint16_t best_delta = 0;
            for (size_t i : matching_set) {
                if (stretch_to_number(candidates[i]->stretch) >
                    stretch_to_number(query.stretch)) {
                    const uint16_t delta = uint16_t(stretch_to_number(candidates[i]->stretch) -
                                                    stretch_to_number(query.stretch));
                    if (!best || delta < best_delta) {
                        best = i;
                        best_delta = delta;
                    }
                }
            }
            if (best) {
                matching_stretch = candidates[*best]->stretch;
            } else {
                std::optional<size_t> best2;
                uint16_t best2_delta = 0;
                for (size_t i : matching_set) {
                    const uint16_t delta = uint16_t(stretch_to_number(query.stretch) -
                                                    stretch_to_number(candidates[i]->stretch));
                    if (!best2 || delta < best2_delta) {
                        best2 = i;
                        best2_delta = delta;
                    }
                }
                if (!best2) return std::nullopt;
                matching_stretch = candidates[*best2]->stretch;
            }
        }
    }
    matching_set.erase(std::remove_if(matching_set.begin(), matching_set.end(),
                                      [&](size_t i) {
                                          return candidates[i]->stretch != matching_stretch;
                                      }),
                       matching_set.end());

    // Step 4b (`font-style`).
    Style prefs[3];
    switch (query.style) {
        case Style::Italic: prefs[0] = Style::Italic; prefs[1] = Style::Oblique; prefs[2] = Style::Normal; break;
        case Style::Oblique: prefs[0] = Style::Oblique; prefs[1] = Style::Italic; prefs[2] = Style::Normal; break;
        case Style::Normal: prefs[0] = Style::Normal; prefs[1] = Style::Oblique; prefs[2] = Style::Italic; break;
    }
    std::optional<Style> matching_style;
    for (Style p : prefs) {
        if (std::any_of(matching_set.begin(), matching_set.end(),
                        [&](size_t i) { return candidates[i]->style == p; })) {
            matching_style = p;
            break;
        }
    }
    if (!matching_style) return std::nullopt;
    matching_set.erase(std::remove_if(matching_set.begin(), matching_set.end(),
                                      [&](size_t i) {
                                          return candidates[i]->style != *matching_style;
                                      }),
                       matching_set.end());

    // Step 4c (`font-weight`).
    const uint16_t weight = query.weight.value;
    std::optional<Weight> matching_weight;

    auto any_weight = [&](uint16_t w) {
        return std::any_of(matching_set.begin(), matching_set.end(),
                           [&](size_t i) { return candidates[i]->weight.value == w; });
    };

    if (any_weight(weight)) {
        matching_weight = Weight{weight};
    } else if (weight >= 400 && weight < 450 && any_weight(500)) {
        matching_weight = Weight::medium();
    } else if (weight >= 450 && weight <= 500 && any_weight(400)) {
        matching_weight = Weight::normal();
    } else if (weight <= 500) {
        std::optional<size_t> best;
        uint16_t best_delta = 0;
        for (size_t i : matching_set) {
            const uint16_t w = candidates[i]->weight.value;
            if (w <= weight) {
                const uint16_t delta = uint16_t(weight - w);
                if (!best || delta < best_delta) {
                    best = i;
                    best_delta = delta;
                }
            }
        }
        if (best) {
            matching_weight = candidates[*best]->weight;
        } else {
            std::optional<size_t> best2;
            uint16_t best2_delta = 0;
            for (size_t i : matching_set) {
                const uint16_t delta = uint16_t(candidates[i]->weight.value - weight);
                if (!best2 || delta < best2_delta) {
                    best2 = i;
                    best2_delta = delta;
                }
            }
            if (!best2) return std::nullopt;
            matching_weight = candidates[*best2]->weight;
        }
    } else {
        std::optional<size_t> best;
        uint16_t best_delta = 0;
        for (size_t i : matching_set) {
            const uint16_t w = candidates[i]->weight.value;
            if (w >= weight) {
                const uint16_t delta = uint16_t(w - weight);
                if (!best || delta < best_delta) {
                    best = i;
                    best_delta = delta;
                }
            }
        }
        if (best) {
            matching_weight = candidates[*best]->weight;
        } else {
            std::optional<size_t> best2;
            uint16_t best2_delta = 0;
            for (size_t i : matching_set) {
                const uint16_t delta = uint16_t(weight - candidates[i]->weight.value);
                if (!best2 || delta < best2_delta) {
                    best2 = i;
                    best2_delta = delta;
                }
            }
            if (!best2) return std::nullopt;
            matching_weight = candidates[*best2]->weight;
        }
    }
    matching_set.erase(std::remove_if(matching_set.begin(), matching_set.end(),
                                      [&](size_t i) {
                                          return !(candidates[i]->weight == *matching_weight);
                                      }),
                       matching_set.end());

    // Ignore step 4d (`font-size`).
    if (matching_set.empty()) return std::nullopt;
    return matching_set.front();
}

} // namespace

std::optional<ID> Database::query(const Query& q) const {
    for (const auto& family : q.families) {
        const auto name = family_name(family);
        std::vector<const FaceInfo*> candidates;
        for (const auto& slot : faces_) {
            if (!slot.occupied) continue;
            bool has = false;
            for (const auto& f : slot.info.families) {
                if (f.first == name) {
                    has = true;
                    break;
                }
            }
            if (has) candidates.push_back(&slot.info);
        }
        if (!candidates.empty()) {
            if (auto index = find_best_match(candidates, q)) return candidates[*index]->id;
        }
    }
    return std::nullopt;
}

std::vector<const FaceInfo*> Database::faces() const {
    std::vector<const FaceInfo*> out;
    for (const auto& slot : faces_) {
        if (slot.occupied) out.push_back(&slot.info);
    }
    return out;
}

const FaceInfo* Database::face(ID id) const {
    if (id.idx >= faces_.size()) return nullptr;
    const auto& slot = faces_[id.idx];
    if (!slot.occupied || slot.generation != id.generation) return nullptr;
    return &slot.info;
}

std::optional<std::shared_ptr<const std::vector<uint8_t>>> Database::shared_face_data(ID id) const {
    auto src = face_source(id);
    if (!src) return std::nullopt;
    const auto& source = src->first;
    if (source.kind == Source::Kind::Binary || source.kind == Source::Kind::SharedFile) {
        if (!source.data) return std::nullopt;
        return source.data;
    }
    return std::nullopt;
}

std::optional<std::pair<Source, uint32_t>> Database::face_source(ID id) const {
    const auto* info = face(id);
    if (!info) return std::nullopt;
    return std::make_pair(info->source, info->index);
}

std::optional<std::vector<uint8_t>> Database::with_face_data(ID id) const {
    auto src = face_source(id);
    if (!src) return std::nullopt;
    const auto& source = src->first;

    switch (source.kind) {
        case Source::Kind::Binary:
        case Source::Kind::SharedFile:
            if (!source.data) return std::nullopt;
            return *source.data;
        case Source::Kind::File: {
            std::FILE* f = std::fopen(source.path.string().c_str(), "rb");
            if (!f) return std::nullopt;
            std::vector<uint8_t> data;
            std::error_code size_ec;
            const auto size = std::filesystem::file_size(source.path, size_ec);
            if (!size_ec) data.reserve(static_cast<size_t>(size));
            uint8_t buf[65536];
            size_t n = 0;
            while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
                data.insert(data.end(), buf, buf + n);
            const bool ok = std::ferror(f) == 0;
            std::fclose(f);
            if (!ok) return std::nullopt;
            return data;
        }
    }
    return std::nullopt;
}

void Database::with_face_data_raw(ID id,
                                  const std::function<void(const std::vector<uint8_t>&, uint32_t)>& f) const {    // Port of the Rust `with_face_data(id, closure)` shape: Rust passes the
    // bytes by reference and never copies for `Binary`/`SharedFile`, while the
    // port's `with_face_data` returns them by value. `has_char` runs this for
    // every fallback candidate of every character, and the fallback font here
    // can be a 7 MB colour-emoji file that was copied on each lookup.
    auto src = face_source(id);
    if (!src) return;
    const auto& source = src->first;

    switch (source.kind) {
        case Source::Kind::Binary:
        case Source::Kind::SharedFile:
            if (!source.data) return;
            f(*source.data, src->second);
            return;
        case Source::Kind::File: {
            std::FILE* file = std::fopen(source.path.string().c_str(), "rb");
            if (!file) return;
            std::vector<uint8_t> data;
            std::error_code size_ec;
            const auto size = std::filesystem::file_size(source.path, size_ec);
            if (!size_ec) data.reserve(static_cast<size_t>(size));
            uint8_t buf[65536];
            size_t n = 0;
            while ((n = std::fread(buf, 1, sizeof(buf), file)) > 0)
                data.insert(data.end(), buf, buf + n);
            const bool ok = std::ferror(file) == 0;
            std::fclose(file);
            if (!ok) return;
            f(data, src->second);
            return;
        }
    }
}

} // namespace fontdb
