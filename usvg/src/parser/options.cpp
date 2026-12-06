// Port of resvg/crates/usvg/src/parser/options.rs

#include "parser/options.hpp"

#include <cstdio>

#include "parser/image.hpp"

namespace usvg {

ImageHrefResolver ImageHrefResolver::make_default() {
    // Port of `ImageHrefResolver::default()`.
    ImageHrefResolver r;
    r.resolve_data =
        [](const std::string& mime, std::shared_ptr<std::vector<uint8_t>> data,
           const Options& opts) { return parser::image::default_data_resolver(mime, std::move(data), opts); };
    r.resolve_string = [](const std::string& href, const Options& opts) {
        return parser::image::default_string_resolver(href, opts);
    };
    return r;
}

std::filesystem::path Options::get_abs_path(const std::filesystem::path& rel_path) const {
    if (resources_dir) return *resources_dir / rel_path;
    return rel_path;
}

FontDatabase& Options::fontdb_mut() {
    // Port of `Arc::make_mut`: clone when someone else holds a reference.
    // `fontdb::Database` is copyable, so this is the same clone-on-write.
    if (!fontdb) fontdb = std::make_shared<FontDatabase>();
    else if (fontdb.use_count() > 1) fontdb = std::make_shared<FontDatabase>(*fontdb);
    return *fontdb;
}

} // namespace usvg
