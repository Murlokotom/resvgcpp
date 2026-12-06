// svg2png - convert SVG files to PNG with the resvgcpp renderer.
//
// A command-line front end over the public C API, in the spirit of resvg's own
// example binaries. It is optional: configure with
// -DRESVGCPP_BUILD_TOOLS=ON to build it and -DRESVGCPP_INSTALL_TOOLS=ON to
// install it next to the libraries.
//
//   svg2png in.svg                          -> in.png
//   svg2png in.svg out.png
//   svg2png in.svg out.png -w 512 -h 256    -> exact size, aspect ignored
//   svg2png in.svg out.png -w 512           -> height follows the aspect ratio
//   svg2png in.svg out.png --style theme.css
//   svg2png -d art/ -o png/ --style theme.css
//   svg2png -d art/ -o png/ --style theme.css --recursive
//
// The stylesheet goes through `resvg_tree_apply_stylesheet`, which is the
// post-parse restyling extension; `--style-at-parse` uses the upstream
// `resvg_options_set_stylesheet` instead. They agree unless a document's own
// `<style>` has a rule of equal specificity (then the document wins, in both).

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include <zlib.h>

#include "resvgcpp/resvg.h"

namespace {

namespace fs = std::filesystem;

// ---------------------------------------------------------------- PNG output

// Straight-alpha RGBA8 (colour type 6, bit depth 8).
//
// The renderer produces premultiplied alpha and PNG stores straight alpha, so
// the colour channels are divided by alpha. This is the same conversion the
// comparison harness uses, which keeps a converted image byte-comparable with
// the reference renderer's output.
bool write_png(const fs::path& path, uint32_t w, uint32_t h, const uint8_t* rgba_premul) {
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(h) * (1 + static_cast<size_t>(w) * 4));

    for (uint32_t y = 0; y < h; ++y) {
        raw.push_back(0); // filter type: none
        for (uint32_t x = 0; x < w; ++x) {
            const uint8_t* p = rgba_premul + (static_cast<size_t>(y) * w + x) * 4;
            const uint8_t a = p[3];
            uint8_t r = 0, g = 0, b = 0;
            if (a == 255) {
                r = p[0];
                g = p[1];
                b = p[2];
            } else if (a != 0) {
                r = static_cast<uint8_t>((p[0] * 255u + a / 2u) / a);
                g = static_cast<uint8_t>((p[1] * 255u + a / 2u) / a);
                b = static_cast<uint8_t>((p[2] * 255u + a / 2u) / a);
            }
            raw.push_back(r);
            raw.push_back(g);
            raw.push_back(b);
            raw.push_back(a);
        }
    }

    uLongf zlen = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> z(static_cast<size_t>(zlen));
    if (compress2(z.data(), &zlen, raw.data(), static_cast<uLong>(raw.size()), 6) != Z_OK) {
        return false;
    }
    z.resize(zlen);

    std::vector<uint8_t> png;
    const auto put32 = [&png](uint32_t v) {
        png.push_back(static_cast<uint8_t>(v >> 24));
        png.push_back(static_cast<uint8_t>(v >> 16));
        png.push_back(static_cast<uint8_t>(v >> 8));
        png.push_back(static_cast<uint8_t>(v));
    };
    const auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
        put32(static_cast<uint32_t>(data.size()));
        const size_t body = png.size();
        png.insert(png.end(), type, type + 4);
        png.insert(png.end(), data.begin(), data.end());
        put32(static_cast<uint32_t>(
            crc32(0, png.data() + body, static_cast<uInt>(png.size() - body))));
    };

    const uint8_t signature[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    png.insert(png.end(), std::begin(signature), std::end(signature));

    std::vector<uint8_t> ihdr;
    ihdr.push_back(static_cast<uint8_t>(w >> 24));
    ihdr.push_back(static_cast<uint8_t>(w >> 16));
    ihdr.push_back(static_cast<uint8_t>(w >> 8));
    ihdr.push_back(static_cast<uint8_t>(w));
    ihdr.push_back(static_cast<uint8_t>(h >> 24));
    ihdr.push_back(static_cast<uint8_t>(h >> 16));
    ihdr.push_back(static_cast<uint8_t>(h >> 8));
    ihdr.push_back(static_cast<uint8_t>(h));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(6); // colour type: RGBA
    ihdr.push_back(0); // compression: deflate
    ihdr.push_back(0); // filter method
    ihdr.push_back(0); // interlace: none

    chunk("IHDR", ihdr);
    chunk("IDAT", z);
    chunk("IEND", {});

    std::FILE* f = std::fopen(path.string().c_str(), "wb");
    if (!f) return false;
    const size_t written = std::fwrite(png.data(), 1, png.size(), f);
    std::fclose(f);
    return written == png.size();
}

// ---------------------------------------------------------------- helpers

std::string read_file(const fs::path& path, bool& ok) {
    std::string out;
    std::FILE* f = std::fopen(path.string().c_str(), "rb");
    if (!f) {
        ok = false;
        return out;
    }
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    ok = std::ferror(f) == 0;
    std::fclose(f);
    return out;
}

struct Size {
    uint32_t w = 0;
    uint32_t h = 0;
};

// `w` or `h` may be zero, meaning "derive from the aspect ratio".
Size target_size(resvg_size natural, uint32_t want_w, uint32_t want_h) {
    const double nw = natural.width > 0.0 ? natural.width : 1.0;
    const double nh = natural.height > 0.0 ? natural.height : 1.0;

    uint32_t w = want_w;
    uint32_t h = want_h;
    if (w == 0 && h == 0) {
        w = static_cast<uint32_t>(nw + 0.5);
        h = static_cast<uint32_t>(nh + 0.5);
    } else if (w == 0) {
        w = static_cast<uint32_t>(nw * (static_cast<double>(h) / nh) + 0.5);
    } else if (h == 0) {
        h = static_cast<uint32_t>(nh * (static_cast<double>(w) / nw) + 0.5);
    }
    return {std::max(w, 1u), std::max(h, 1u)};
}

// ---------------------------------------------------------------- conversion

struct Settings {
    uint32_t width = 0;
    uint32_t height = 0;
    std::string style;
    bool style_at_parse = false;
};

bool convert_one(const fs::path& svg_path, const fs::path& png_path, const Settings& settings,
                 resvg_options* opt) {
    resvg_options_set_resources_dir(opt, svg_path.parent_path().string().c_str());

    if (settings.style_at_parse) {
        resvg_options_set_stylesheet(opt, settings.style.empty() ? nullptr : settings.style.c_str());
    }

    resvg_render_tree* tree = nullptr;
    const int32_t err = resvg_parse_tree_from_file(svg_path.string().c_str(), opt, &tree);
    if (err != RESVG_OK || tree == nullptr) {
        std::fprintf(stderr, "error: %s: parse failed (%d)\n", svg_path.string().c_str(), err);
        return false;
    }

    if (!settings.style_at_parse && !settings.style.empty()) {
        const int32_t style_err = resvg_tree_apply_stylesheet(tree, settings.style.c_str());
        if (style_err != RESVG_OK) {
            std::fprintf(stderr, "error: %s: stylesheet rejected (%d)\n",
                         svg_path.string().c_str(), style_err);
            resvg_tree_destroy(tree);
            return false;
        }
    }

    const Size size = target_size(resvg_get_image_size(tree), settings.width, settings.height);
    std::vector<uint8_t> pixels(static_cast<size_t>(size.w) * size.h * 4, 0);
    resvg_render(tree, resvg_transform_identity(), size.w, size.h,
                 reinterpret_cast<char*>(pixels.data()));
    resvg_tree_destroy(tree);

    std::error_code ec;
    if (png_path.has_parent_path()) fs::create_directories(png_path.parent_path(), ec);
    if (!write_png(png_path, size.w, size.h, pixels.data())) {
        std::fprintf(stderr, "error: %s: cannot write\n", png_path.string().c_str());
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- arguments

void print_usage() {
    std::printf(
        "usage: svg2png <input.svg> [output.png] [options]\n"
        "       svg2png --dir <dir> [--out <dir>] [options]\n"
        "\n"
        "Without an output name the input gets a .png extension; for a directory\n"
        "that happens inside the output directory. With --out, a single input is\n"
        "treated as a file and a directory input writes its tree there.\n"
        "\n"
        "options:\n"
        "  -d, --dir <dir>        convert every .svg/.svgz in <dir>\n"
        "  -o, --out <path>       output file or directory\n"
        "  -w, --width <px>       output width  (height keeps the aspect ratio)\n"
        "  -h, --height <px>      output height (width keeps the aspect ratio)\n"
        "  -s, --style <file>     CSS applied before rendering\n"
        "  -r, --recursive        with --dir, descend into subdirectories\n"
        "      --style-at-parse   apply the CSS at parse time instead of restyling\n"
        "      --fonts <dir>      load the font files in <dir>\n"
        "      --system-fonts     also load the system fonts\n"
        "      --serif <name>     override the serif family\n"
        "      --sans-serif <name>   override the sans-serif family\n"
        "      --cursive <name>      override the cursive family\n"
        "      --fantasy <name>      override the fantasy family\n"
        "      --monospace <name>    override the monospace family\n"
        "      --help             show this text\n");
}

struct Args {
    fs::path input;
    fs::path output;
    fs::path style;
    std::vector<fs::path> font_dirs;
    std::string serif;
    std::string sans_serif;
    std::string cursive;
    std::string fantasy;
    std::string monospace;
    uint32_t width = 0;
    uint32_t height = 0;
    bool recursive = false;
    bool system_fonts = false;
    bool style_at_parse = false;
    bool dir_mode = false;
};

bool parse_args(int argc, char** argv, Args& args) {
    std::vector<std::string> positional;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&](const char* what) -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "error: %s needs a value\n", what);
                std::exit(2);
            }
            return argv[++i];
        };

        if (a == "-d" || a == "--dir") {
            args.input = value("--dir");
            args.dir_mode = true;
        } else if (a == "-o" || a == "--out") {
            args.output = value("--out");
        } else if (a == "-w" || a == "--width") {
            args.width = static_cast<uint32_t>(std::strtoul(value("--width").c_str(), nullptr, 10));
        } else if (a == "-h" || a == "--height") {
            args.height = static_cast<uint32_t>(std::strtoul(value("--height").c_str(), nullptr, 10));
        } else if (a == "-s" || a == "--style") {
            args.style = value("--style");
        } else if (a == "-r" || a == "--recursive") {
            args.recursive = true;
        } else if (a == "--style-at-parse") {
            args.style_at_parse = true;
        } else if (a == "--fonts") {
            args.font_dirs.emplace_back(value("--fonts"));
        } else if (a == "--serif") {
            args.serif = value("--serif");
        } else if (a == "--sans-serif") {
            args.sans_serif = value("--sans-serif");
        } else if (a == "--cursive") {
            args.cursive = value("--cursive");
        } else if (a == "--fantasy") {
            args.fantasy = value("--fantasy");
        } else if (a == "--monospace") {
            args.monospace = value("--monospace");
        } else if (a == "--system-fonts") {
            args.system_fonts = true;
        } else if (a == "--help") {
            print_usage();
            return false;
        } else if (!a.empty() && a[0] == '-') {
            std::fprintf(stderr, "error: unknown option %s\n", a.c_str());
            return false;
        } else {
            positional.push_back(a);
        }
    }

    if (args.dir_mode) {
        if (!positional.empty()) {
            std::fprintf(stderr, "error: --dir cannot be combined with a positional input\n");
            return false;
        }
    } else {
        if (positional.empty()) {
            print_usage();
            return false;
        }
        args.input = positional[0];
        if (positional.size() > 1) args.output = positional[1];
        if (positional.size() > 2) {
            std::fprintf(stderr, "error: too many arguments\n");
            return false;
        }
    }

    if (!args.dir_mode && args.recursive) {
        std::fprintf(stderr, "error: --recursive only applies to --dir\n");
        return false;
    }

    return true;
}

bool is_svg(const fs::path& path) {
    const std::string ext = path.extension().string();
    return ext == ".svg" || ext == ".svgz";
}

} // namespace

int main(int argc, char** argv) {
    Args args;
    if (!parse_args(argc, argv, args)) {
        return argc > 1 && std::strcmp(argv[1], "--help") == 0 ? 0 : 2;
    }

    bool style_ok = true;
    std::string style;
    if (!args.style.empty()) {
        style = read_file(args.style, style_ok);
        if (!style_ok) {
            std::fprintf(stderr, "error: cannot read stylesheet %s\n", args.style.string().c_str());
            return 1;
        }
    }

    Settings settings;
    settings.width = args.width;
    settings.height = args.height;
    settings.style = style;
    settings.style_at_parse = args.style_at_parse;

    resvg_options* opt = resvg_options_create();
    // The renderer's defaults are the library's defaults; a family can be pinned
    // explicitly when a batch needs reproducible output across machines.
    if (!args.serif.empty()) resvg_options_set_serif_family(opt, args.serif.c_str());
    if (!args.sans_serif.empty()) resvg_options_set_sans_serif_family(opt, args.sans_serif.c_str());
    if (!args.cursive.empty()) resvg_options_set_cursive_family(opt, args.cursive.c_str());
    if (!args.fantasy.empty()) resvg_options_set_fantasy_family(opt, args.fantasy.c_str());
    if (!args.monospace.empty()) resvg_options_set_monospace_family(opt, args.monospace.c_str());
    for (const fs::path& dir : args.font_dirs) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) {
            std::fprintf(stderr, "warning: %s is not a directory\n", dir.string().c_str());
            continue;
        }
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string ext = entry.path().extension().string();
            if (ext == ".ttf" || ext == ".otf" || ext == ".ttc") {
                // The C API maps the file; a failure here is reported by the
                // renderer as a missing glyph, so only warn.
                if (resvg_options_load_font_file(opt, entry.path().string().c_str()) != RESVG_OK) {
                    std::fprintf(stderr, "warning: cannot load font %s\n",
                                 entry.path().string().c_str());
                }
            }
        }
    }
    if (args.system_fonts) resvg_options_load_system_fonts(opt);

    int converted = 0;
    int failed = 0;
    std::error_code ec;

    if (!fs::exists(args.input, ec)) {
        std::fprintf(stderr, "error: %s does not exist\n", args.input.string().c_str());
        resvg_options_destroy(opt);
        return 1;
    }

    if (args.dir_mode) {
        if (!fs::is_directory(args.input, ec)) {
            std::fprintf(stderr, "error: %s is not a directory\n", args.input.string().c_str());
            resvg_options_destroy(opt);
            return 1;
        }

        std::vector<fs::path> files;
        const auto collect = [&](const fs::directory_entry& entry) {
            if (entry.is_regular_file(ec) && is_svg(entry.path())) files.push_back(entry.path());
        };
        if (args.recursive) {
            for (const auto& entry : fs::recursive_directory_iterator(args.input, ec)) collect(entry);
        } else {
            for (const auto& entry : fs::directory_iterator(args.input, ec)) collect(entry);
        }
        std::sort(files.begin(), files.end());

        if (files.empty()) {
            std::fprintf(stderr, "error: no .svg files in %s\n", args.input.string().c_str());
            resvg_options_destroy(opt);
            return 1;
        }

        const fs::path out_dir = args.output.empty() ? args.input : args.output;
        fs::create_directories(out_dir, ec);

        for (const fs::path& svg : files) {
            fs::path relative = fs::relative(svg, args.input, ec);
            if (ec || relative.empty()) relative = svg.filename();
            fs::path png = out_dir / relative;
            png.replace_extension(".png");
            if (convert_one(svg, png, settings, opt)) {
                ++converted;
            } else {
                ++failed;
            }
        }
    } else {
        if (fs::is_directory(args.input, ec)) {
            std::fprintf(stderr, "error: %s is a directory, use --dir\n",
                         args.input.string().c_str());
            resvg_options_destroy(opt);
            return 1;
        }

        fs::path png;
        if (args.output.empty()) {
            png = args.input.parent_path() / (args.input.stem().string() + ".png");
        } else {
            png = args.output;
            // `svg2png in.svg outdir/` writes outdir/in.png.
            if (fs::is_directory(png, ec)) png /= args.input.stem().string() + ".png";
        }

        if (convert_one(args.input, png, settings, opt)) {
            ++converted;
        } else {
            ++failed;
        }
    }

    resvg_options_destroy(opt);

    if (failed) std::fprintf(stderr, "%d converted, %d failed\n", converted, failed);
    return failed == 0 ? 0 : 1;
}
