// Port of usvg/src/parser/svgtree/names.rs

/*
Rust source (reference, usvg/src/parser/svgtree/names.rs): generated AId/EId enums and PHF maps.
C++ port uses std::unordered_map for name lookup; behavior should be equivalent.
*/

#include "names.hpp"
#include <unordered_map>
#include <string>

namespace usvg::svgtree {

std::optional<EId> eid_from_str(std::string_view s) {
    static const std::unordered_map<std::string, EId> map = {
        {"feFlood", EId::FeFlood},
        {"radialGradient", EId::RadialGradient},
        {"feImage", EId::FeImage},
        {"stop", EId::Stop},
        {"fePointLight", EId::FePointLight},
        {"feConvolveMatrix", EId::FeConvolveMatrix},
        {"feComposite", EId::FeComposite},
        {"clipPath", EId::ClipPath},
        {"feMerge", EId::FeMerge},
        {"defs", EId::Defs},
        {"mask", EId::Mask},
        {"svg", EId::Svg},
        {"symbol", EId::Symbol},
        {"linearGradient", EId::LinearGradient},
        {"feSpecularLighting", EId::FeSpecularLighting},
        {"feFuncB", EId::FeFuncB},
        {"filter", EId::Filter},
        {"feFuncG", EId::FeFuncG},
        {"circle", EId::Circle},
        {"g", EId::G},
        {"tref", EId::Tref},
        {"feFuncA", EId::FeFuncA},
        {"image", EId::Image},
        {"text", EId::Text},
        {"line", EId::Line},
        {"pattern", EId::Pattern},
        {"use", EId::Use},
        {"feDropShadow", EId::FeDropShadow},
        {"feSpotLight", EId::FeSpotLight},
        {"marker", EId::Marker},
        {"style", EId::Style},
        {"switch", EId::Switch},
        {"tspan", EId::Tspan},
        {"feColorMatrix", EId::FeColorMatrix},
        {"feOffset", EId::FeOffset},
        {"path", EId::Path},
        {"feGaussianBlur", EId::FeGaussianBlur},
        {"feTile", EId::FeTile},
        {"feTurbulence", EId::FeTurbulence},
        {"feMergeNode", EId::FeMergeNode},
        {"feMorphology", EId::FeMorphology},
        {"a", EId::A},
        {"textPath", EId::TextPath},
        {"ellipse", EId::Ellipse},
        {"feComponentTransfer", EId::FeComponentTransfer},
        {"feDistantLight", EId::FeDistantLight},
        {"polyline", EId::Polyline},
        {"polygon", EId::Polygon},
        {"feBlend", EId::FeBlend},
        {"feDisplacementMap", EId::FeDisplacementMap},
        {"feDiffuseLighting", EId::FeDiffuseLighting},
        {"rect", EId::Rect},
        {"feFuncR", EId::FeFuncR},
    };
    auto it = map.find(std::string(s));
    if (it == map.end()) return std::nullopt;
    return it->second;
}

std::string_view eid_to_str(EId id) {
    switch (id) {
        case EId::A: return "a";
        case EId::Circle: return "circle";
        case EId::ClipPath: return "clipPath";
        case EId::Defs: return "defs";
        case EId::Ellipse: return "ellipse";
        case EId::FeBlend: return "feBlend";
        case EId::FeColorMatrix: return "feColorMatrix";
        case EId::FeComponentTransfer: return "feComponentTransfer";
        case EId::FeComposite: return "feComposite";
        case EId::FeConvolveMatrix: return "feConvolveMatrix";
        case EId::FeDiffuseLighting: return "feDiffuseLighting";
        case EId::FeDisplacementMap: return "feDisplacementMap";
        case EId::FeDistantLight: return "feDistantLight";
        case EId::FeDropShadow: return "feDropShadow";
        case EId::FeFlood: return "feFlood";
        case EId::FeFuncA: return "feFuncA";
        case EId::FeFuncB: return "feFuncB";
        case EId::FeFuncG: return "feFuncG";
        case EId::FeFuncR: return "feFuncR";
        case EId::FeGaussianBlur: return "feGaussianBlur";
        case EId::FeImage: return "feImage";
        case EId::FeMerge: return "feMerge";
        case EId::FeMergeNode: return "feMergeNode";
        case EId::FeMorphology: return "feMorphology";
        case EId::FeOffset: return "feOffset";
        case EId::FePointLight: return "fePointLight";
        case EId::FeSpecularLighting: return "feSpecularLighting";
        case EId::FeSpotLight: return "feSpotLight";
        case EId::FeTile: return "feTile";
        case EId::FeTurbulence: return "feTurbulence";
        case EId::Filter: return "filter";
        case EId::G: return "g";
        case EId::Image: return "image";
        case EId::Line: return "line";
        case EId::LinearGradient: return "linearGradient";
        case EId::Marker: return "marker";
        case EId::Mask: return "mask";
        case EId::Path: return "path";
        case EId::Pattern: return "pattern";
        case EId::Polygon: return "polygon";
        case EId::Polyline: return "polyline";
        case EId::RadialGradient: return "radialGradient";
        case EId::Rect: return "rect";
        case EId::Stop: return "stop";
        case EId::Style: return "style";
        case EId::Svg: return "svg";
        case EId::Switch: return "switch";
        case EId::Symbol: return "symbol";
        case EId::Text: return "text";
        case EId::TextPath: return "textPath";
        case EId::Tref: return "tref";
        case EId::Tspan: return "tspan";
        case EId::Use: return "use";
    }
    return "";
}

std::optional<AId> aid_from_str(std::string_view s) {
    static const std::unordered_map<std::string, AId> map = {
        {"alignment-baseline", AId::AlignmentBaseline},
        {"fx", AId::Fx},
        {"targetY", AId::TargetY},
        {"clip-path", AId::ClipPath},
        {"lengthAdjust", AId::LengthAdjust},
        {"mask-size", AId::MaskSize},
        {"unicode-bidi", AId::UnicodeBidi},
        {"z", AId::Z},
        {"font-variant-numeric", AId::FontVariantNumeric},
        {"clip-rule", AId::ClipRule},
        {"font", AId::Font},
        {"gradientUnits", AId::GradientUnits},
        {"style", AId::Style},
        {"font-stretch", AId::FontStretch},
        {"intercept", AId::Intercept},
        {"mask-border-slice", AId::MaskBorderSlice},
        {"y", AId::Y},
        {"xChannelSelector", AId::XChannelSelector},
        {"numOctaves", AId::NumOctaves},
        {"x1", AId::X1},
        {"fill-rule", AId::FillRule},
        {"image-rendering", AId::ImageRendering},
        {"surfaceScale", AId::SurfaceScale},
        {"seed", AId::Seed},
        {"mix-blend-mode", AId::MixBlendMode},
        {"path", AId::Path},
        {"mask-border-repeat", AId::MaskBorderRepeat},
        {"transform", AId::Transform},
        {"stroke", AId::Stroke},
        {"refX", AId::RefX},
        {"text-orientation", AId::TextOrientation},
        {"line-height", AId::LineHeight},
        {"display", AId::Display},
        {"kerning", AId::Kerning},
        {"transform-origin", AId::TransformOrigin},
        {"shape-subtract", AId::ShapeSubtract},
        {"width", AId::Width},
        {"stroke-miterlimit", AId::StrokeMiterlimit},
        {"dy", AId::Dy},
        {"text-decoration-color", AId::TextDecorationColor},
        {"white-space", AId::WhiteSpace},
        {"diffuseConstant", AId::DiffuseConstant},
        {"text-decoration-stroke", AId::TextDecorationStroke},
        {"values", AId::Values},
        {"font-size", AId::FontSize},
        {"shape-image-threshold", AId::ShapeImageThreshold},
        {"href", AId::Href},
        {"cy", AId::Cy},
        {"mask-image", AId::MaskImage},
        {"unicode-range", AId::UnicodeRange},
        {"specularConstant", AId::SpecularConstant},
        {"baseline-shift", AId::BaselineShift},
        {"k3", AId::K3},
        {"text-anchor", AId::TextAnchor},
        {"mask-border-mode", AId::MaskBorderMode},
        {"requiredFeatures", AId::RequiredFeatures},
        {"color-rendering", AId::ColorRendering},
        {"amplitude", AId::Amplitude},
        {"mask-border-width", AId::MaskBorderWidth},
        {"stroke-linecap", AId::StrokeLinecap},
        {"paint-order", AId::PaintOrder},
        {"lighting-color", AId::LightingColor},
        {"dx", AId::Dx},
        {"markerWidth", AId::MarkerWidth},
        {"scale", AId::Scale},
        {"id", AId::Id},
        {"color", AId::Color},
        {"in2", AId::In2},
        {"targetX", AId::TargetX},
        {"direction", AId::Direction},
        {"pointsAtX", AId::PointsAtX},
        {"stitchTiles", AId::StitchTiles},
        {"patternUnits", AId::PatternUnits},
        {"shape-padding", AId::ShapePadding},
        {"k2", AId::K2},
        {"font-optical-sizing", AId::FontOpticalSizing},
        {"k4", AId::K4},
        {"vector-effect", AId::VectorEffect},
        {"mask-composite", AId::MaskComposite},
        {"stroke-width", AId::StrokeWidth},
        {"font-variation-settings", AId::FontVariationSettings},
        {"mask-border-outset", AId::MaskBorderOutset},
        {"in", AId::In},
        {"stroke-linejoin", AId::StrokeLinejoin},
        {"stop-opacity", AId::StopOpacity},
        {"inline-size", AId::InlineSize},
        {"mask-type", AId::MaskType},
        {"filterUnits", AId::FilterUnits},
        {"color-profile", AId::ColorProfile},
        {"space", AId::Space},
        {"text-decoration-fill", AId::TextDecorationFill},
        {"font-kerning", AId::FontKerning},
        {"offset", AId::Offset},
        {"pointsAtZ", AId::PointsAtZ},
        {"text-align", AId::TextAlign},
        {"clip", AId::Clip},
        {"y1", AId::Y1},
        {"mask-origin", AId::MaskOrigin},
        {"mask-mode", AId::MaskMode},
        {"yChannelSelector", AId::YChannelSelector},
        {"font-variant-caps", AId::FontVariantCaps},
        {"marker-mid", AId::MarkerMid},
        {"shape-rendering", AId::ShapeRendering},
        {"text-rendering", AId::TextRendering},
        {"fill-opacity", AId::FillOpacity},
        {"word-spacing", AId::WordSpacing},
        {"fill", AId::Fill},
        {"mask-clip", AId::MaskClip},
        {"font-feature-settings", AId::FontFeatureSettings},
        {"radius", AId::Radius},
        {"kernelMatrix", AId::KernelMatrix},
        {"kernelUnitLength", AId::KernelUnitLength},
        {"mask-border-source", AId::MaskBorderSource},
        {"k1", AId::K1},
        {"mask", AId::Mask},
        {"opacity", AId::Opacity},
        {"markerUnits", AId::MarkerUnits},
        {"visibility", AId::Visibility},
        {"spreadMethod", AId::SpreadMethod},
        {"pointsAtY", AId::PointsAtY},
        {"d", AId::D},
        {"slope", AId::Slope},
        {"side", AId::Side},
        {"tableValues", AId::TableValues},
        {"order", AId::Order},
        {"text-align-last", AId::TextAlignLast},
        {"font-size-adjust", AId::FontSizeAdjust},
        {"rotate", AId::Rotate},
        {"shape-margin", AId::ShapeMargin},
        {"limitingConeAngle", AId::LimitingConeAngle},
        {"font-weight", AId::FontWeight},
        {"text-decoration-line", AId::TextDecorationLine},
        {"stop-color", AId::StopColor},
        {"requiredExtensions", AId::RequiredExtensions},
        {"enable-background", AId::EnableBackground},
        {"systemLanguage", AId::SystemLanguage},
        {"clipPathUnits", AId::ClipPathUnits},
        {"stroke-dashoffset", AId::StrokeDashoffset},
        {"ry", AId::Ry},
        {"overflow", AId::Overflow},
        {"class", AId::Class},
        {"mask-border", AId::MaskBorder},
        {"specularExponent", AId::SpecularExponent},
        {"text-decoration", AId::TextDecoration},
        {"startOffset", AId::StartOffset},
        {"stroke-dasharray", AId::StrokeDasharray},
        {"fr", AId::Fr},
        {"mask-position", AId::MaskPosition},
        {"writing-mode", AId::WritingMode},
        {"font-synthesis", AId::FontSynthesis},
        {"isolation", AId::Isolation},
        {"rx", AId::Rx},
        {"bias", AId::Bias},
        {"markerHeight", AId::MarkerHeight},
        {"edgeMode", AId::EdgeMode},
        {"r", AId::R},
        {"stroke-opacity", AId::StrokeOpacity},
        {"maskContentUnits", AId::MaskContentUnits},
        {"height", AId::Height},
        {"font-variant-position", AId::FontVariantPosition},
        {"operator", AId::Operator},
        {"font-family", AId::FontFamily},
        {"fy", AId::Fy},
        {"dominant-baseline", AId::DominantBaseline},
        {"y2", AId::Y2},
        {"shape-inside", AId::ShapeInside},
        {"letter-spacing", AId::LetterSpacing},
        {"azimuth", AId::Azimuth},
        {"stdDeviation", AId::StdDeviation},
        {"flood-color", AId::FloodColor},
        {"flood-opacity", AId::FloodOpacity},
        {"type", AId::Type},
        {"font-variant-east-asian", AId::FontVariantEastAsian},
        {"points", AId::Points},
        {"refY", AId::RefY},
        {"text-underline-position", AId::TextUnderlinePosition},
        {"patternContentUnits", AId::PatternContentUnits},
        {"baseFrequency", AId::BaseFrequency},
        {"color-interpolation", AId::ColorInterpolation},
        {"font-variant-ligatures", AId::FontVariantLigatures},
        {"font-style", AId::FontStyle},
        {"filter", AId::Filter},
        {"text-decoration-style", AId::TextDecorationStyle},
        {"preserveAlpha", AId::PreserveAlpha},
        {"mode", AId::Mode},
        {"divisor", AId::Divisor},
        {"cx", AId::Cx},
        {"patternTransform", AId::PatternTransform},
        {"background-color", AId::BackgroundColor},
        {"preserveAspectRatio", AId::PreserveAspectRatio},
        {"gradientTransform", AId::GradientTransform},
        {"x2", AId::X2},
        {"pathLength", AId::PathLength},
        {"marker-start", AId::MarkerStart},
        {"glyph-orientation-horizontal", AId::GlyphOrientationHorizontal},
        {"maskUnits", AId::MaskUnits},
        {"textLength", AId::TextLength},
        {"viewBox", AId::ViewBox},
        {"text-overflow", AId::TextOverflow},
        {"glyph-orientation-vertical", AId::GlyphOrientationVertical},
        {"result", AId::Result},
        {"primitiveUnits", AId::PrimitiveUnits},
        {"exponent", AId::Exponent},
        {"x", AId::X},
        {"font-variant", AId::FontVariant},
        {"elevation", AId::Elevation},
        {"color-interpolation-filters", AId::ColorInterpolationFilters},
        {"text-indent", AId::TextIndent},
        {"marker-end", AId::MarkerEnd},
        {"transform-box", AId::TransformBox},
        {"orient", AId::Orient},
    };
    auto it = map.find(std::string(s));
    if (it == map.end()) return std::nullopt;
    return it->second;
}

std::string_view aid_to_str(AId id) {
    switch (id) {
        case AId::AlignmentBaseline: return "alignment-baseline";
        case AId::Amplitude: return "amplitude";
        case AId::Azimuth: return "azimuth";
        case AId::BackgroundColor: return "background-color";
        case AId::BaseFrequency: return "baseFrequency";
        case AId::BaselineShift: return "baseline-shift";
        case AId::Bias: return "bias";
        case AId::Class: return "class";
        case AId::Clip: return "clip";
        case AId::ClipPath: return "clip-path";
        case AId::ClipRule: return "clip-rule";
        case AId::ClipPathUnits: return "clipPathUnits";
        case AId::Color: return "color";
        case AId::ColorInterpolation: return "color-interpolation";
        case AId::ColorInterpolationFilters: return "color-interpolation-filters";
        case AId::ColorProfile: return "color-profile";
        case AId::ColorRendering: return "color-rendering";
        case AId::Cx: return "cx";
        case AId::Cy: return "cy";
        case AId::D: return "d";
        case AId::DiffuseConstant: return "diffuseConstant";
        case AId::Direction: return "direction";
        case AId::Display: return "display";
        case AId::Divisor: return "divisor";
        case AId::DominantBaseline: return "dominant-baseline";
        case AId::Dx: return "dx";
        case AId::Dy: return "dy";
        case AId::EdgeMode: return "edgeMode";
        case AId::Elevation: return "elevation";
        case AId::EnableBackground: return "enable-background";
        case AId::Exponent: return "exponent";
        case AId::Fill: return "fill";
        case AId::FillOpacity: return "fill-opacity";
        case AId::FillRule: return "fill-rule";
        case AId::Filter: return "filter";
        case AId::FilterUnits: return "filterUnits";
        case AId::FloodColor: return "flood-color";
        case AId::FloodOpacity: return "flood-opacity";
        case AId::Font: return "font";
        case AId::FontFamily: return "font-family";
        case AId::FontFeatureSettings: return "font-feature-settings";
        case AId::FontKerning: return "font-kerning";
        case AId::FontOpticalSizing: return "font-optical-sizing";
        case AId::FontSize: return "font-size";
        case AId::FontSizeAdjust: return "font-size-adjust";
        case AId::FontStretch: return "font-stretch";
        case AId::FontStyle: return "font-style";
        case AId::FontSynthesis: return "font-synthesis";
        case AId::FontVariant: return "font-variant";
        case AId::FontVariantCaps: return "font-variant-caps";
        case AId::FontVariantEastAsian: return "font-variant-east-asian";
        case AId::FontVariantLigatures: return "font-variant-ligatures";
        case AId::FontVariantNumeric: return "font-variant-numeric";
        case AId::FontVariantPosition: return "font-variant-position";
        case AId::FontVariationSettings: return "font-variation-settings";
        case AId::FontWeight: return "font-weight";
        case AId::Fr: return "fr";
        case AId::Fx: return "fx";
        case AId::Fy: return "fy";
        case AId::GlyphOrientationHorizontal: return "glyph-orientation-horizontal";
        case AId::GlyphOrientationVertical: return "glyph-orientation-vertical";
        case AId::GradientTransform: return "gradientTransform";
        case AId::GradientUnits: return "gradientUnits";
        case AId::Height: return "height";
        case AId::Href: return "href";
        case AId::Id: return "id";
        case AId::ImageRendering: return "image-rendering";
        case AId::In: return "in";
        case AId::In2: return "in2";
        case AId::InlineSize: return "inline-size";
        case AId::Intercept: return "intercept";
        case AId::Isolation: return "isolation";
        case AId::K1: return "k1";
        case AId::K2: return "k2";
        case AId::K3: return "k3";
        case AId::K4: return "k4";
        case AId::KernelMatrix: return "kernelMatrix";
        case AId::KernelUnitLength: return "kernelUnitLength";
        case AId::Kerning: return "kerning";
        case AId::LengthAdjust: return "lengthAdjust";
        case AId::LetterSpacing: return "letter-spacing";
        case AId::LightingColor: return "lighting-color";
        case AId::LimitingConeAngle: return "limitingConeAngle";
        case AId::LineHeight: return "line-height";
        case AId::MarkerEnd: return "marker-end";
        case AId::MarkerMid: return "marker-mid";
        case AId::MarkerStart: return "marker-start";
        case AId::MarkerHeight: return "markerHeight";
        case AId::MarkerUnits: return "markerUnits";
        case AId::MarkerWidth: return "markerWidth";
        case AId::Mask: return "mask";
        case AId::MaskBorder: return "mask-border";
        case AId::MaskBorderMode: return "mask-border-mode";
        case AId::MaskBorderOutset: return "mask-border-outset";
        case AId::MaskBorderRepeat: return "mask-border-repeat";
        case AId::MaskBorderSlice: return "mask-border-slice";
        case AId::MaskBorderSource: return "mask-border-source";
        case AId::MaskBorderWidth: return "mask-border-width";
        case AId::MaskClip: return "mask-clip";
        case AId::MaskComposite: return "mask-composite";
        case AId::MaskImage: return "mask-image";
        case AId::MaskMode: return "mask-mode";
        case AId::MaskOrigin: return "mask-origin";
        case AId::MaskPosition: return "mask-position";
        case AId::MaskSize: return "mask-size";
        case AId::MaskType: return "mask-type";
        case AId::MaskContentUnits: return "maskContentUnits";
        case AId::MaskUnits: return "maskUnits";
        case AId::MixBlendMode: return "mix-blend-mode";
        case AId::Mode: return "mode";
        case AId::NumOctaves: return "numOctaves";
        case AId::Offset: return "offset";
        case AId::Opacity: return "opacity";
        case AId::Operator: return "operator";
        case AId::Order: return "order";
        case AId::Orient: return "orient";
        case AId::Overflow: return "overflow";
        case AId::PaintOrder: return "paint-order";
        case AId::Path: return "path";
        case AId::PathLength: return "pathLength";
        case AId::PatternContentUnits: return "patternContentUnits";
        case AId::PatternTransform: return "patternTransform";
        case AId::PatternUnits: return "patternUnits";
        case AId::Points: return "points";
        case AId::PointsAtX: return "pointsAtX";
        case AId::PointsAtY: return "pointsAtY";
        case AId::PointsAtZ: return "pointsAtZ";
        case AId::PreserveAlpha: return "preserveAlpha";
        case AId::PreserveAspectRatio: return "preserveAspectRatio";
        case AId::PrimitiveUnits: return "primitiveUnits";
        case AId::R: return "r";
        case AId::Radius: return "radius";
        case AId::RefX: return "refX";
        case AId::RefY: return "refY";
        case AId::RequiredExtensions: return "requiredExtensions";
        case AId::RequiredFeatures: return "requiredFeatures";
        case AId::Result: return "result";
        case AId::Rotate: return "rotate";
        case AId::Rx: return "rx";
        case AId::Ry: return "ry";
        case AId::Scale: return "scale";
        case AId::Seed: return "seed";
        case AId::ShapeImageThreshold: return "shape-image-threshold";
        case AId::ShapeInside: return "shape-inside";
        case AId::ShapeMargin: return "shape-margin";
        case AId::ShapePadding: return "shape-padding";
        case AId::ShapeRendering: return "shape-rendering";
        case AId::ShapeSubtract: return "shape-subtract";
        case AId::Side: return "side";
        case AId::Slope: return "slope";
        case AId::Space: return "space";
        case AId::SpecularConstant: return "specularConstant";
        case AId::SpecularExponent: return "specularExponent";
        case AId::SpreadMethod: return "spreadMethod";
        case AId::StartOffset: return "startOffset";
        case AId::StdDeviation: return "stdDeviation";
        case AId::StitchTiles: return "stitchTiles";
        case AId::StopColor: return "stop-color";
        case AId::StopOpacity: return "stop-opacity";
        case AId::Stroke: return "stroke";
        case AId::StrokeDasharray: return "stroke-dasharray";
        case AId::StrokeDashoffset: return "stroke-dashoffset";
        case AId::StrokeLinecap: return "stroke-linecap";
        case AId::StrokeLinejoin: return "stroke-linejoin";
        case AId::StrokeMiterlimit: return "stroke-miterlimit";
        case AId::StrokeOpacity: return "stroke-opacity";
        case AId::StrokeWidth: return "stroke-width";
        case AId::Style: return "style";
        case AId::SurfaceScale: return "surfaceScale";
        case AId::SystemLanguage: return "systemLanguage";
        case AId::TableValues: return "tableValues";
        case AId::TargetX: return "targetX";
        case AId::TargetY: return "targetY";
        case AId::TextAlign: return "text-align";
        case AId::TextAlignLast: return "text-align-last";
        case AId::TextAnchor: return "text-anchor";
        case AId::TextDecoration: return "text-decoration";
        case AId::TextDecorationColor: return "text-decoration-color";
        case AId::TextDecorationFill: return "text-decoration-fill";
        case AId::TextDecorationLine: return "text-decoration-line";
        case AId::TextDecorationStroke: return "text-decoration-stroke";
        case AId::TextDecorationStyle: return "text-decoration-style";
        case AId::TextIndent: return "text-indent";
        case AId::TextOrientation: return "text-orientation";
        case AId::TextOverflow: return "text-overflow";
        case AId::TextRendering: return "text-rendering";
        case AId::TextUnderlinePosition: return "text-underline-position";
        case AId::TextLength: return "textLength";
        case AId::Transform: return "transform";
        case AId::TransformBox: return "transform-box";
        case AId::TransformOrigin: return "transform-origin";
        case AId::Type: return "type";
        case AId::UnicodeBidi: return "unicode-bidi";
        case AId::UnicodeRange: return "unicode-range";
        case AId::Values: return "values";
        case AId::VectorEffect: return "vector-effect";
        case AId::ViewBox: return "viewBox";
        case AId::Visibility: return "visibility";
        case AId::WhiteSpace: return "white-space";
        case AId::Width: return "width";
        case AId::WordSpacing: return "word-spacing";
        case AId::WritingMode: return "writing-mode";
        case AId::X: return "x";
        case AId::X1: return "x1";
        case AId::X2: return "x2";
        case AId::XChannelSelector: return "xChannelSelector";
        case AId::Y: return "y";
        case AId::Y1: return "y1";
        case AId::Y2: return "y2";
        case AId::YChannelSelector: return "yChannelSelector";
        case AId::Z: return "z";
    }
    return "";
}

bool eid_is_graphic(EId id) {
    switch (id) {
        case EId::Circle: case EId::Ellipse: case EId::Image: case EId::Line:
        case EId::Path: case EId::Polygon: case EId::Polyline: case EId::Rect:
        case EId::Text: case EId::Use:
            return true;
        default: return false;
    }
}

bool eid_is_gradient(EId id) {
    return id == EId::LinearGradient || id == EId::RadialGradient;
}

bool eid_is_paint_server(EId id) {
    return id == EId::LinearGradient || id == EId::RadialGradient || id == EId::Pattern;
}

bool aid_is_presentation(AId id) {
    switch (id) {
        case AId::AlignmentBaseline: case AId::BaselineShift: case AId::BackgroundColor:
        case AId::ClipPath: case AId::ClipRule: case AId::Color:
        case AId::ColorInterpolation: case AId::ColorInterpolationFilters: case AId::ColorRendering:
        case AId::Direction: case AId::Display: case AId::DominantBaseline:
        case AId::Fill: case AId::FillOpacity: case AId::FillRule: case AId::Filter:
        case AId::FloodColor: case AId::FloodOpacity: case AId::FontFamily:
        case AId::FontKerning: case AId::FontOpticalSizing: case AId::FontSize:
        case AId::FontSizeAdjust: case AId::FontStretch: case AId::FontStyle:
        case AId::FontVariant: case AId::FontWeight: case AId::FontVariationSettings:
        case AId::GlyphOrientationHorizontal: case AId::GlyphOrientationVertical:
        case AId::ImageRendering: case AId::Isolation: case AId::LetterSpacing:
        case AId::LightingColor: case AId::MarkerEnd: case AId::MarkerMid: case AId::MarkerStart:
        case AId::Mask: case AId::MaskType: case AId::MixBlendMode:
        case AId::Opacity: case AId::Overflow: case AId::PaintOrder:
        case AId::ShapeRendering: case AId::StopColor: case AId::StopOpacity:
        case AId::Stroke: case AId::StrokeDasharray: case AId::StrokeDashoffset:
        case AId::StrokeLinecap: case AId::StrokeLinejoin: case AId::StrokeMiterlimit:
        case AId::StrokeOpacity: case AId::StrokeWidth: case AId::TextAnchor:
        case AId::TextDecoration: case AId::TextOverflow: case AId::TextRendering:
        case AId::Transform: case AId::TransformOrigin: case AId::UnicodeBidi:
        case AId::VectorEffect: case AId::Visibility: case AId::WhiteSpace:
        case AId::WordSpacing: case AId::WritingMode:
            return true;
        default: return false;
    }
}

static bool is_non_inheritable(AId id) {
    switch (id) {
        case AId::AlignmentBaseline: case AId::BaselineShift: case AId::ClipPath:
        case AId::Display: case AId::Filter: case AId::FloodColor: case AId::FloodOpacity:
        case AId::Mask: case AId::Opacity: case AId::Overflow: case AId::LightingColor:
        case AId::StopColor: case AId::StopOpacity: case AId::TextDecoration:
        case AId::Transform: case AId::TransformOrigin:
            return true;
        default: return false;
    }
}

bool aid_is_inheritable(AId id) {
    return aid_is_presentation(id) && !is_non_inheritable(id);
}

bool aid_allows_inherit_value(AId id) {
    switch (id) {
        case AId::AlignmentBaseline: case AId::BaselineShift: case AId::ClipPath:
        case AId::ClipRule: case AId::Color: case AId::ColorInterpolation:
        case AId::ColorInterpolationFilters: case AId::Direction: case AId::Display:
        case AId::DominantBaseline: case AId::Fill: case AId::FillOpacity: case AId::FillRule:
        case AId::Filter: case AId::FloodColor: case AId::FloodOpacity:
        case AId::FontFamily: case AId::FontKerning: case AId::FontOpticalSizing:
        case AId::FontSize: case AId::FontStretch: case AId::FontStyle:
        case AId::FontVariant: case AId::FontWeight: case AId::ImageRendering:
        case AId::Kerning: case AId::LetterSpacing: case AId::MarkerEnd: case AId::MarkerMid:
        case AId::MarkerStart: case AId::Mask: case AId::Opacity: case AId::Overflow:
        case AId::ShapeRendering: case AId::StopColor: case AId::StopOpacity:
        case AId::Stroke: case AId::StrokeDasharray: case AId::StrokeDashoffset:
        case AId::StrokeLinecap: case AId::StrokeLinejoin: case AId::StrokeMiterlimit:
        case AId::StrokeOpacity: case AId::StrokeWidth: case AId::TextAnchor:
        case AId::TextDecoration: case AId::TextRendering: case AId::Visibility:
        case AId::WordSpacing: case AId::WritingMode:
            return true;
        default: return false;
    }
}

} // namespace usvg::svgtree
