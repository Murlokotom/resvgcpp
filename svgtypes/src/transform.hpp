// Port of svgtypes/src/transform.rs

#pragma once

#include "error.hpp"
#include "stream.hpp"
#include <optional>
#include <string_view>
#include <utility>

namespace svgtypes {

struct Transform {
    double a = 1.0;
    double b = 0.0;
    double c = 0.0;
    double d = 1.0;
    double e = 0.0;
    double f = 0.0;

    static Transform new_(double a, double b, double c, double d, double e, double f) { return {a,b,c,d,e,f}; }
    bool operator==(const Transform&) const = default;
};

struct TransformListToken {
    enum class Kind { Matrix, Translate, Scale, Rotate, SkewX, SkewY };
    Kind kind = Kind::Matrix;
    double a=0,b=0,c=0,d=0,e=0,f=0; // matrix
    double tx=0,ty=0; // translate
    double sx=0,sy=0; // scale
    double angle=0;   // rotate/skew

    static TransformListToken matrix(double a,double b,double c,double d,double e,double f) {
        TransformListToken t; t.kind=Kind::Matrix; t.a=a;t.b=b;t.c=c;t.d=d;t.e=e;t.f=f; return t;
    }
    static TransformListToken translate(double tx,double ty) {
        TransformListToken t; t.kind=Kind::Translate; t.tx=tx;t.ty=ty; return t;
    }
    static TransformListToken scale(double sx,double sy) {
        TransformListToken t; t.kind=Kind::Scale; t.sx=sx;t.sy=sy; return t;
    }
    static TransformListToken rotate(double angle) {
        TransformListToken t; t.kind=Kind::Rotate; t.angle=angle; return t;
    }
    static TransformListToken skew_x(double angle) {
        TransformListToken t; t.kind=Kind::SkewX; t.angle=angle; return t;
    }
    static TransformListToken skew_y(double angle) {
        TransformListToken t; t.kind=Kind::SkewY; t.angle=angle; return t;
    }
    bool operator==(const TransformListToken&) const = default;
};

struct TransformListParser {
    Stream stream;
    std::optional<std::pair<double,double>> rotate_ts;
    std::optional<double> last_angle;

    explicit TransformListParser(std::string_view text);
    std::optional<Result<TransformListToken>> next();
private:
    Result<TransformListToken> parse_next();
};

Result<Transform> transform_from_str(std::string_view text);

} // namespace svgtypes
