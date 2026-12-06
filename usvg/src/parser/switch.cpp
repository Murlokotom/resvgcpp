// Port of resvg/crates/usvg/src/parser/switch.rs

#include "parser/switch.hpp"

#include <cstring>
#include <string_view>

namespace usvg::parser::switch_ {

namespace {

// Full list can be found here: https://www.w3.org/TR/SVG11/feature.html
constexpr std::string_view kFeatures[] = {
    "http://www.w3.org/TR/SVG11/feature#SVGDOM-static",
    "http://www.w3.org/TR/SVG11/feature#SVG-static",
    "http://www.w3.org/TR/SVG11/feature#CoreAttribute", // no xml:base and xml:lang
    "http://www.w3.org/TR/SVG11/feature#Structure",
    "http://www.w3.org/TR/SVG11/feature#BasicStructure",
    "http://www.w3.org/TR/SVG11/feature#ContainerAttribute", // `enable-background`
    "http://www.w3.org/TR/SVG11/feature#ConditionalProcessing",
    "http://www.w3.org/TR/SVG11/feature#Image",
    "http://www.w3.org/TR/SVG11/feature#Style",
    // "http://www.w3.org/TR/SVG11/feature#ViewportAttribute", // `clip` and `overflow`, not yet
    "http://www.w3.org/TR/SVG11/feature#Shape",
    "http://www.w3.org/TR/SVG11/feature#Text",
    "http://www.w3.org/TR/SVG11/feature#BasicText",
    "http://www.w3.org/TR/SVG11/feature#PaintAttribute", // no color-interpolation and color-rendering
    "http://www.w3.org/TR/SVG11/feature#BasicPaintAttribute", // no color-interpolation
    "http://www.w3.org/TR/SVG11/feature#OpacityAttribute",
    "http://www.w3.org/TR/SVG11/feature#GraphicsAttribute",
    "http://www.w3.org/TR/SVG11/feature#BasicGraphicsAttribute",
    "http://www.w3.org/TR/SVG11/feature#Marker",
    // "http://www.w3.org/TR/SVG11/feature#ColorProfile", // not yet
    "http://www.w3.org/TR/SVG11/feature#Gradient",
    "http://www.w3.org/TR/SVG11/feature#Pattern",
    "http://www.w3.org/TR/SVG11/feature#Clip",
    "http://www.w3.org/TR/SVG11/feature#BasicClip",
    "http://www.w3.org/TR/SVG11/feature#Mask",
    "http://www.w3.org/TR/SVG11/feature#Filter",
    "http://www.w3.org/TR/SVG11/feature#BasicFilter",
    // only xlink:href
    "http://www.w3.org/TR/SVG11/feature#XlinkAttribute",
    // "http://www.w3.org/TR/SVG11/feature#Font",
    // "http://www.w3.org/TR/SVG11/feature#BasicFont",
};

// SVG spec 5.8.5. Port of switch.rs is_valid_sys_lang.
bool is_valid_sys_lang(svgtree::Node node, const Options& opt) {
    // 'The attribute value is a comma-separated list of language names
    // as defined in BCP 47.'
    //
    // But we support only simple cases like `en` or `en-US`.
    // No one really uses this, especially with complex BCP 47 values.
    auto langs = node.attribute(svgtree::AId::SystemLanguage);
    if (!langs.has_value()) return true;

    bool has_match = false;
    size_t begin = 0;
    while (true) {
        size_t end = std::string_view(*langs).find(',', begin);
        std::string_view lang = std::string_view(*langs).substr(
            begin, end == std::string_view::npos ? std::string_view::npos : end - begin);

        // Port of `lang.trim()`.
        while (!lang.empty() && (lang.front() == ' ' || lang.front() == '\t' ||
                                 lang.front() == '\n' || lang.front() == '\r')) {
            lang.remove_prefix(1);
        }
        while (!lang.empty() && (lang.back() == ' ' || lang.back() == '\t' ||
                                 lang.back() == '\n' || lang.back() == '\r')) {
            lang.remove_suffix(1);
        }

        // 'Evaluates to `true` if one of the languages indicated by user preferences exactly
        // equals one of the languages given in the value of this parameter.'
        for (const std::string& v : opt.languages) {
            if (v == lang) {
                has_match = true;
                break;
            }
        }

        // 'If one of the languages indicated by user preferences exactly equals a prefix
        // of one of the languages given in the value of this parameter such that
        // the first tag character following the prefix is `-`.'
        if (!has_match) {
            size_t idx = lang.find('-');
            if (idx != std::string_view::npos) {
                std::string_view lang_prefix = lang.substr(0, idx);
                for (const std::string& v : opt.languages) {
                    if (v == lang_prefix) {
                        has_match = true;
                        break;
                    }
                }
            }
        }

        if (has_match || end == std::string_view::npos) break;
        begin = end + 1;
    }

    return has_match;
}

} // namespace

// Port of switch.rs is_condition_passed.
bool is_condition_passed(svgtree::Node node, const Options& opt) {
    if (!node.is_element()) {
        return false;
    }

    if (node.has_attribute(svgtree::AId::RequiredExtensions)) {
        return false;
    }

    // 'The value is a list of feature strings, with the individual values separated by white space.
    // Determines whether all of the named features are supported by the user agent.
    // Only feature strings defined in the Feature String appendix are allowed.
    // If all of the given features are supported, then the attribute evaluates to true;
    // otherwise, the current element and its children are skipped and thus will not be rendered.'
    if (auto features = node.attribute(svgtree::AId::RequiredFeatures)) {
        size_t begin = 0;
        std::string_view value(*features);
        while (begin <= value.size()) {
            size_t end = value.find(' ', begin);
            std::string_view feature = value.substr(
                begin, end == std::string_view::npos ? std::string_view::npos : end - begin);
            // Rust `split(' ')` also yields empty items; they never match a
            // feature string, so an empty item fails the check like Rust.
            bool found = false;
            for (std::string_view f : kFeatures) {
                if (f == feature) {
                    found = true;
                    break;
                }
            }
            if (!found) return false;
            if (end == std::string_view::npos) break;
            begin = end + 1;
        }
    }

    if (!is_valid_sys_lang(node, opt)) {
        return false;
    }

    return true;
}

// Port of switch.rs convert.
void convert(svgtree::Node node, State& state, Cache& cache, Group& parent) {
    // Find the first child whose conditional-processing attributes pass.
    svgtree::Node child;
    for (auto c = node.first_child(); !c.is_null(); c = c.next_sibling()) {
        if (is_condition_passed(c, *state.opt)) {
            child = c;
            break;
        }
    }
    if (child.is_null()) return;

    if (auto g = converter::convert_group_with_overrides(node, state, false, cache, parent, [&](Group& gm) {
            converter::convert_element(child, state, cache, gm);
        })) {
        parent.children.push_back(Node{g});
    }
}

} // namespace usvg::parser::switch_