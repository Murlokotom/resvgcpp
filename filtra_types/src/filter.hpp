// Port of filtra_types/src/filter.rs

#pragma once

#include "color.hpp"
#include "primitive/mod.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace filtra_types {

/// A rectangle in user space.
struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    static constexpr Rect new_(float x, float y, float width, float height) { return {x,y,width,height}; }
    static constexpr Rect from_ltrb(float l, float t, float r, float b) { return {l,t,r-l,b-t}; }
    constexpr float left() const { return x; }
    constexpr float top() const { return y; }
    constexpr float right() const { return x + width; }
    constexpr float bottom() const { return y + height; }

    Rect outset(float amount) const {
        return {x - amount, y - amount, width + 2.0f * amount, height + 2.0f * amount};
    }

    Rect union_(const Rect& other) const {
        float x0 = x < other.x ? x : other.x;
        float y0 = y < other.y ? y : other.y;
        float x1 = (x + width) > (other.x + other.width) ? (x + width) : (other.x + other.width);
        float y1 = (y + height) > (other.y + other.height) ? (y + height) : (other.y + other.height);
        return from_ltrb(x0, y0, x1, y1);
    }

    bool operator==(const Rect&) const = default;
};

/// The `x`, `y`, `width` and `height` attributes of a filter primitive in user space.
struct Subregion {
    std::optional<float> x;
    std::optional<float> y;
    std::optional<float> width;
    std::optional<float> height;

    Rect resolve(const Rect& def) const {
        return Rect::new_(x.value_or(def.x), y.value_or(def.y),
                          width.value_or(def.width), height.value_or(def.height));
    }

    static Subregion from_rect(const Rect& r) {
        return {r.x, r.y, r.width, r.height};
    }

    bool operator==(const Subregion&) const = default;
};

/// An input of a filter primitive.
struct Input {
    enum class Kind { SourceGraphic, SourceAlpha, Result };

    Kind kind = Kind::SourceGraphic;
    /// The index of an earlier node of the same filter (for `Result`).
    size_t index = 0;

    static Input source_graphic() { return {Kind::SourceGraphic, 0}; }
    static Input source_alpha() { return {Kind::SourceAlpha, 0}; }
    static Input result(size_t idx) { return {Kind::Result, idx}; }

    bool operator==(const Input&) const = default;
};

/// A filter primitive with its inputs and common attributes.
template<typename I>
struct Node {
    /// The primitive.
    Primitive<I> primitive;
    /// The inputs in the order the primitive takes them (`in`, `in2` or the merge nodes).
    std::vector<Input> inputs;
    /// The filter primitive subregion.
    Subregion subregion;
    /// The `color-interpolation-filters` property.
    ColorInterpolation color_interpolation = ColorInterpolation::LinearRgb;

    /// Creates a node without subregion attributes and with the initial color
    /// interpolation. Port of Node::new.
    static Node new_(Primitive<I> primitive, std::vector<Input> inputs) {
        Node n;
        n.primitive = std::move(primitive);
        n.inputs = std::move(inputs);
        n.subregion = Subregion{};
        n.color_interpolation = ColorInterpolation::LinearRgb;
        return n;
    }

    bool operator==(const Node&) const = default;
};

/// A `filter` element: its region and its primitives, with `I` the content of
/// `feImage` nodes.
template<typename I>
struct Filter {
    /// The filter region in user space.
    Rect region{};
    std::vector<Node<I>> nodes_;

    Filter() = default;
    explicit Filter(Rect r) : region(r) {}

    /// Appends a node and returns the input that refers to its result.
    /// Port of Filter::push: a reference to a node that doesn't exist yet acts
    /// like a missing `in` (§9.2).
    Input push(Node<I> node) {
        size_t count = nodes_.size();
        for (Input& input : node.inputs) {
            if (input.kind == Input::Kind::Result && input.index >= count) {
                input = count == 0 ? Input::source_graphic() : Input::result(count - 1);
            }
        }
        nodes_.push_back(std::move(node));
        return Input::result(count);
    }

    /// The nodes in document order.
    const std::vector<Node<I>>& nodes() const { return nodes_; }

    /// The filter primitive subregion of each node, with missing attributes
    /// filled in (§9.4). Port of Filter::subregions.
    std::vector<Rect> subregions() const {
        std::vector<Rect> subregions;
        subregions.reserve(nodes_.size());

        for (const Node<I>& node : nodes_) {
            // Missing attributes default to the union of the input subregions, or to the filter
            // region for nodes without inputs, with a standard input, and for `feTile`.
            bool uses_region = std::holds_alternative<Tile>(node.primitive.v);
            if (!uses_region) {
                for (const Input& input : node.inputs) {
                    if (input.kind == Input::Kind::SourceGraphic ||
                        input.kind == Input::Kind::SourceAlpha) {
                        uses_region = true;
                        break;
                    }
                }
            }

            std::optional<Rect> def;
            for (const Input& input : node.inputs) {
                if (input.kind == Input::Kind::Result) {
                    def = def.has_value() ? def->union_(subregions[input.index])
                                          : subregions[input.index];
                }
            }
            if (uses_region || !def.has_value()) def = region;

            subregions.push_back(node.subregion.resolve(*def));
        }

        return subregions;
    }

    /// The filter with the content of each `feImage` mapped by `f`.
    /// Port of try_map_images: returns false on the first error.
    template<typename F>
    bool try_map_images(F&& f, Filter& out) && {
        Filter mapped(region);
        for (Node<I>& node : nodes_) {
            Node<I> mapped_node;
            if (!std::move(node.primitive).try_map_image(f, mapped_node.primitive)) return false;
            mapped_node.inputs = std::move(node.inputs);
            mapped_node.subregion = node.subregion;
            mapped_node.color_interpolation = node.color_interpolation;
            mapped.nodes_.push_back(std::move(mapped_node));
        }
        out = std::move(mapped);
        return true;
    }
};

} // namespace filtra_types
