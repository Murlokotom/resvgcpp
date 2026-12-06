#include "shaders/mod.hpp"
#include "shaders/pattern.hpp"
#include "shaders/linear_gradient.hpp"
#include "shaders/radial_gradient.hpp"
#include "shaders/sweep_gradient.hpp"
#include "pipeline/mod.hpp"

namespace tiny_skia {

bool Shader::is_opaque() const {
    switch (kind) {
        case Kind::SolidColor: return solid_color.is_opaque();
        case Kind::Pattern: return false;
        case Kind::LinearGradient: return linear_gradient && linear_gradient->is_opaque();
        case Kind::RadialGradient: return false;
        case Kind::SweepGradient: return sweep_gradient && sweep_gradient->is_opaque();
    }
    return false;
}

bool Shader::push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& p) const {
    switch (kind) {
        case Kind::SolidColor: {
            auto c = ColorSpace_expand_color(cs, solid_color).premultiply();
            p.push_uniform_color(c);
            return true;
        }
        case Kind::Pattern:
            if (pattern) return pattern->push_stages(cs, p);
            return false;
        case Kind::LinearGradient:
            if (linear_gradient) return linear_gradient->push_stages(cs, p);
            return false;
        case Kind::RadialGradient:
            if (radial_gradient) return radial_gradient->push_stages(cs, p);
            return false;
        case Kind::SweepGradient:
            if (sweep_gradient) return sweep_gradient->push_stages(cs, p);
            return false;
    }
    return false;
}

void Shader::transform(const Transform& ts) {
    switch (kind) {
        case Kind::SolidColor: break;
        case Kind::Pattern:
            if (pattern) pattern->transform = pattern->transform.post_concat(ts);
            break;
        case Kind::LinearGradient:
            if (linear_gradient) linear_gradient->base.transform = linear_gradient->base.transform.post_concat(ts);
            break;
        case Kind::RadialGradient:
            if (radial_gradient) radial_gradient->base.transform = radial_gradient->base.transform.post_concat(ts);
            break;
        case Kind::SweepGradient:
            if (sweep_gradient) sweep_gradient->base.transform = sweep_gradient->base.transform.post_concat(ts);
            break;
    }
}

void Shader::apply_opacity(float opacity) {
    switch (kind) {
        case Kind::SolidColor: solid_color.apply_opacity(opacity); break;
        case Kind::Pattern:
            if (pattern) {
                float o = pattern->opacity.get() * std::min(std::max(opacity, 0.0f), 1.0f);
                pattern->opacity = tiny_skia_path::NormalizedF32::new_clamped(o);
            }
            break;
        case Kind::LinearGradient:
            if (linear_gradient) linear_gradient->base.apply_opacity(opacity);
            break;
        case Kind::RadialGradient:
            if (radial_gradient) radial_gradient->base.apply_opacity(opacity);
            break;
        case Kind::SweepGradient:
            if (sweep_gradient) sweep_gradient->base.apply_opacity(opacity);
            break;
    }
}

} // namespace tiny_skia

