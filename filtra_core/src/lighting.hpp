// Port of filtra_core/src/lighting.rs

#pragma once

#include <array>
#include <optional>
#include <variant>

namespace filtra_core {

/// The reflection model of a lighting primitive.
struct Reflection {
    struct Diffuse {
        /// The diffuse constant `kd`.
        float constant = 0.0f;
        bool operator==(const Diffuse&) const = default;
    };
    struct Specular {
        /// The specular constant `ks`.
        float constant = 0.0f;
        /// The specular exponent.
        float exponent = 0.0f;
        bool operator==(const Specular&) const = default;
    };

    std::variant<Diffuse, Specular> v{};

    bool operator==(const Reflection&) const = default;
};

/// The light source of a lighting primitive, in user space.
struct Light {
    struct Distant {
        /// The unit vector pointing to the light.
        std::array<float, 3> direction{};
        bool operator==(const Distant&) const = default;
    };
    struct Point {
        /// The position.
        std::array<float, 3> position{};
        bool operator==(const Point&) const = default;
    };
    struct Spot {
        /// The position.
        std::array<float, 3> position{};
        /// The unit vector the light points along, or zero if it points at itself.
        std::array<float, 3> direction{};
        /// The exponent controlling how focused the light is.
        float exponent = 0.0f;
        /// The cosine of the cone's half-angle, if the light has a cone.
        std::optional<float> cone;
        bool operator==(const Spot&) const = default;
    };

    std::variant<Distant, Point, Spot> v{};

    bool operator==(const Light&) const = default;
};

/// Lighting of the alpha of an image as a height map (`feDiffuseLighting`, `feSpecularLighting`).
struct Lighting {
    /// The reflection model.
    Reflection reflection;
    /// The height of the surface where alpha is 1, in user units.
    float surface_scale = 0.0f;
    /// The light source in user space.
    Light light;
    /// The color of the light in the color space of the result.
    std::array<float, 3> color{};
    /// The number of pixels per user unit along the x- and y-axis.
    std::array<float, 2> scale{};
    /// The position of the user-space origin in pixels.
    std::array<float, 2> origin{};

    bool operator==(const Lighting&) const = default;
};

} // namespace filtra_core
