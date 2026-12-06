// Port of fontdb-0.24.0/src/lib.rs

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ttf_parser/language.hpp"

namespace fontdb {

/// Port of `fontdb::ID`.
///
/// Rust wraps a `slotmap` key (index + generation). The C++ port uses the same
/// shape: a monotonically increasing `idx` and a `generation` guard, so that an
/// ID from a removed face never compares equal to a live one.
struct ID {
    /// Rust's default (`ID::dummy()`) is `u64::MAX`; the C++ port models the
    /// invalid key as `idx == UINT32_MAX && generation == UINT32_MAX`.
    uint32_t idx = UINT32_MAX;
    uint32_t generation = UINT32_MAX;

    static ID dummy() { return ID{}; }
    bool operator==(const ID& o) const = default;
    bool operator!=(const ID& o) const = default;
    bool operator<(const ID& o) const { return idx != o.idx ? idx < o.idx : generation < o.generation; }
};

/// Port of `fontdb::Source`.
///
/// C++ deviation: Rust's `Binary(Arc<dyn AsRef<[u8]>>)` / `SharedFile(path, Arc)`
/// are collapsed into "shared bytes", and `File(path)` is kept distinct so the
/// data is read on demand. `Arc` becomes `std::shared_ptr<const std::vector<uint8_t>>`.
struct Source {
    enum class Kind { Binary, File, SharedFile };
    Kind kind = Kind::Binary;
    std::filesystem::path path;
    std::shared_ptr<const std::vector<uint8_t>> data;

    static Source binary(std::shared_ptr<const std::vector<uint8_t>> d) {
        return Source{Kind::Binary, {}, std::move(d)};
    }
    static Source file(std::filesystem::path p) { return Source{Kind::File, std::move(p), nullptr}; }
    static Source shared_file(std::filesystem::path p, std::shared_ptr<const std::vector<uint8_t>> d) {
        return Source{Kind::SharedFile, std::move(p), std::move(d)};
    }
};

/// Port of `fontdb::Language`.
///
/// Rust re-exports `ttf_parser::Language`; the port aliases the inlined
/// `ttf_parser` enum for the same type identity.
using Language = ttf_parser::Language;

/// Port of `fontdb::Stretch` (re-exported from `ttf_parser::Width`).
enum class Stretch {
    UltraCondensed,
    ExtraCondensed,
    Condensed,
    SemiCondensed,
    Normal,
    SemiExpanded,
    Expanded,
    ExtraExpanded,
    UltraExpanded,
};

uint16_t stretch_to_number(Stretch s);

/// Port of `fontdb::Weight`.
struct Weight {
    uint16_t value = 400;
    static constexpr Weight thin() { return {100}; }
    static constexpr Weight extra_light() { return {200}; }
    static constexpr Weight light() { return {300}; }
    static constexpr Weight normal() { return {400}; }
    static constexpr Weight medium() { return {500}; }
    static constexpr Weight semibold() { return {600}; }
    static constexpr Weight bold() { return {700}; }
    static constexpr Weight extra_bold() { return {800}; }
    static constexpr Weight black() { return {900}; }
    bool operator==(const Weight& o) const = default;
    bool operator!=(const Weight& o) const = default;
};

/// Port of `fontdb::Style`.
enum class Style { Normal, Italic, Oblique };

/// Port of `fontdb::Family`.
///
/// `Name` borrows a string in Rust; the port stores a `std::string_view` for the
/// same non-owning semantics.
struct Family {
    enum class Kind { Name, Serif, SansSerif, Cursive, Fantasy, Monospace };
    Kind kind = Kind::Name;
    std::string_view name;

    static Family serif() { return {Kind::Serif, {}}; }
    static Family sans_serif() { return {Kind::SansSerif, {}}; }
    static Family cursive() { return {Kind::Cursive, {}}; }
    static Family fantasy() { return {Kind::Fantasy, {}}; }
    static Family monospace() { return {Kind::Monospace, {}}; }
    static Family named(std::string_view n) { return {Kind::Name, n}; }
};

/// Port of `fontdb::Query`.
struct Query {
    std::vector<Family> families;
    Weight weight = Weight::normal();
    Stretch stretch = Stretch::Normal;
    Style style = Style::Normal;
};

/// Port of `fontdb::FaceInfo`.
struct FaceInfo {
    ID id;
    Source source;
    uint32_t index = 0;
    /// Pairs of name + language. The first is English US when present.
    std::vector<std::pair<std::string, Language>> families;
    std::string post_script_name;
    Style style = Style::Normal;
    Weight weight = Weight::normal();
    Stretch stretch = Stretch::Normal;
    bool monospaced = false;
};

/// Port of `fontdb::LoadError` (kept for the internal parse path only).
enum class LoadError { MalformedFont, UnnamedFont, IoError };

/// Port of `fontdb::Database`.
///
/// C++ deviation: Rust stores faces in a `SlotMap`; the port stores a slot
/// vector indexed by `ID::idx` with a per-slot generation, reproducing the same
/// "ID stays valid until removed" semantics without a third-party slot map.
class Database {
public:
    Database();

    /// Port of `Database::load_font_data`.
    void load_font_data(std::vector<uint8_t> data);

    /// Port of `Database::load_font_source`.
    std::vector<ID> load_font_source(Source source);

    /// Port of `Database::load_font_file`.
    ///
    /// Returns `false` on an I/O error (Rust returns `Err(io::Error)`).
    bool load_font_file(const std::filesystem::path& path);

    /// Port of `Database::load_fonts_dir`.
    void load_fonts_dir(const std::filesystem::path& dir);

    /// Port of `Database::load_system_fonts` (Windows branches only, matching
    /// the target platform of this port).
    void load_system_fonts();

    /// Port of `Database::query`.
    std::optional<ID> query(const Query& q) const;

    /// Port of `Database::faces`.
    std::vector<const FaceInfo*> faces() const;

    /// Port of `Database::face`.
    const FaceInfo* face(ID id) const;

    /// Port of `Database::face_source`.
    std::optional<std::pair<Source, uint32_t>> face_source(ID id) const;

    /// Port of `Database::with_face_data`.
    ///
    /// C++ deviation: the Rust closure returns `T`; the port returns
    /// `std::optional<T>`, with `nullopt` when the source cannot be read.
    std::optional<std::vector<uint8_t>> with_face_data(ID id) const;

    /// Port of `Database::with_face_data(id, closure)`: hands the backing bytes
    /// out by reference, so `Binary`/`SharedFile` sources are not copied.
    /// Use this instead of `with_face_data` in per-glyph hot paths.
    void with_face_data_raw(ID id,
                            const std::function<void(const std::vector<uint8_t>&, uint32_t)>& f) const;

    /// Port of `LoadedFont::new`'s `Source::Binary(data)` arm: returns the bytes
    /// that already live in memory, without a copy. `nullopt` for a `File`
    /// source, which the caller then has to read itself.
    std::optional<std::shared_ptr<const std::vector<uint8_t>>> shared_face_data(ID id) const;

    /// Port of `Database::set_*_family`.
    void set_serif_family(std::string name) { family_serif_ = std::move(name); }
    void set_sans_serif_family(std::string name) { family_sans_serif_ = std::move(name); }
    void set_cursive_family(std::string name) { family_cursive_ = std::move(name); }
    void set_fantasy_family(std::string name) { family_fantasy_ = std::move(name); }
    void set_monospace_family(std::string name) { family_monospace_ = std::move(name); }

    /// Port of `Database::family_name`.
    std::string_view family_name(const Family& family) const;

    /// Appends a fully parsed face and returns its ID.
    ID push_face_info(FaceInfo info);

private:
    void load_fonts_from_file(const std::filesystem::path& path, std::span<const uint8_t> data);
    void load_fonts_dir_impl(const std::filesystem::path& dir,
                             std::vector<std::filesystem::path>& seen);

    /// C++ deviation: the slot table replaces Rust's `SlotMap<InnerId, FaceInfo>`.
    struct Slot {
        uint32_t generation = 0;
        bool occupied = false;
        FaceInfo info;
    };
    std::vector<Slot> faces_;

    std::string family_serif_ = "Times New Roman";
    std::string family_sans_serif_ = "Arial";
    std::string family_cursive_ = "Comic Sans MS";
    std::string family_fantasy_ = "Impact";
    std::string family_monospace_ = "Courier New";
};

} // namespace fontdb
