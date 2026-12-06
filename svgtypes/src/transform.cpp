// Port of svgtypes/src/transform.rs

#include "transform.hpp"
#include "stream.hpp"
#include <cmath>
#include <numbers>

namespace svgtypes {

TransformListParser::TransformListParser(std::string_view text)
    : stream(text), rotate_ts(std::nullopt), last_angle(std::nullopt) {}

std::optional<Result<TransformListToken>> TransformListParser::next() {
    if (last_angle.has_value()) {
        double a = *last_angle;
        last_angle.reset();
        return Result<TransformListToken>(TransformListToken::rotate(a));
    }

    if (rotate_ts.has_value()) {
        auto [x,y] = *rotate_ts;
        rotate_ts.reset();
        return Result<TransformListToken>(TransformListToken::translate(-x, -y));
    }

    stream.skip_spaces();

    if (stream.at_end()) {
        // empty attribute is still a valid value
        return std::nullopt;
    }

    auto res = parse_next();
    if (res.is_err()) {
        stream.jump_to_end();
    }

    return res;
}

Result<TransformListToken> TransformListParser::parse_next() {
    Stream& s = stream;

    size_t start = s.pos();
    auto name = s.consume_ascii_ident();
    s.skip_spaces();
    auto cb = s.consume_byte('(');
    if (cb.is_err()) return cb.unwrap_err();

    TransformListToken t = TransformListToken::matrix(0,0,0,0,0,0);
    bool set = false;

    if (name == "matrix") {
        auto a = s.parse_list_number(); if (a.is_err()) return a.unwrap_err();
        auto b = s.parse_list_number(); if (b.is_err()) return b.unwrap_err();
        auto c = s.parse_list_number(); if (c.is_err()) return c.unwrap_err();
        auto d = s.parse_list_number(); if (d.is_err()) return d.unwrap_err();
        auto e = s.parse_list_number(); if (e.is_err()) return e.unwrap_err();
        auto f = s.parse_list_number(); if (f.is_err()) return f.unwrap_err();
        t = TransformListToken::matrix(a.unwrap(),b.unwrap(),c.unwrap(),d.unwrap(),e.unwrap(),f.unwrap());
        set = true;
    } else if (name == "translate") {
        auto x = s.parse_list_number(); if (x.is_err()) return x.unwrap_err();
        s.skip_spaces();
        double y = 0.0;
        if (s.is_curr_byte_eq(')')) {
            // 'If <ty> is not provided, it is assumed to be zero.'
            y = 0.0;
        } else {
            auto yn = s.parse_list_number(); if (yn.is_err()) return yn.unwrap_err();
            y = yn.unwrap();
        }
        t = TransformListToken::translate(x.unwrap(), y);
        set = true;
    } else if (name == "scale") {
        auto x = s.parse_list_number(); if (x.is_err()) return x.unwrap_err();
        s.skip_spaces();
        double y;
        if (s.is_curr_byte_eq(')')) {
            // 'If <sy> is not provided, it is assumed to be equal to <sx>.'
            y = x.unwrap();
        } else {
            auto yn = s.parse_list_number(); if (yn.is_err()) return yn.unwrap_err();
            y = yn.unwrap();
        }
        t = TransformListToken::scale(x.unwrap(), y);
        set = true;
    } else if (name == "rotate") {
        auto a = s.parse_list_number(); if (a.is_err()) return a.unwrap_err();
        s.skip_spaces();
        if (!s.is_curr_byte_eq(')')) {
            auto cx = s.parse_list_number(); if (cx.is_err()) return cx.unwrap_err();
            auto cy = s.parse_list_number(); if (cy.is_err()) return cy.unwrap_err();
            rotate_ts = std::make_pair(cx.unwrap(), cy.unwrap());
            last_angle = a.unwrap();
            t = TransformListToken::translate(cx.unwrap(), cy.unwrap());
            set = true;
        } else {
            t = TransformListToken::rotate(a.unwrap());
            set = true;
        }
    } else if (name == "skewX") {
        auto a = s.parse_list_number(); if (a.is_err()) return a.unwrap_err();
        t = TransformListToken::skew_x(a.unwrap());
        set = true;
    } else if (name == "skewY") {
        auto a = s.parse_list_number(); if (a.is_err()) return a.unwrap_err();
        t = TransformListToken::skew_y(a.unwrap());
        set = true;
    } else {
        return Error::UnexpectedData(s.calc_char_pos_at(start));
    }

    if (!set) return Error::UnexpectedData(s.calc_char_pos_at(start));

    s.skip_spaces();
    auto cb2 = s.consume_byte(')');
    if (cb2.is_err()) return cb2.unwrap_err();
    s.skip_spaces();

    if (s.is_curr_byte_eq(',')) {
        s.advance(1);
    }

    return t;
}

static inline Transform multiply(const Transform& ts1, const Transform& ts2) {
    return Transform{
        ts1.a * ts2.a + ts1.c * ts2.b,
        ts1.b * ts2.a + ts1.d * ts2.b,
        ts1.a * ts2.c + ts1.c * ts2.d,
        ts1.b * ts2.c + ts1.d * ts2.d,
        ts1.a * ts2.e + ts1.c * ts2.f + ts1.e,
        ts1.b * ts2.e + ts1.d * ts2.f + ts1.f,
    };
}

Result<Transform> transform_from_str(std::string_view text) {
    TransformListParser tokens(text);
    Transform ts{}; // default identity

    while (auto token = tokens.next()) {
        if (token->is_err()) return token->unwrap_err();
        auto tok = token->unwrap();
        switch (tok.kind) {
            case TransformListToken::Kind::Matrix:
                ts = multiply(ts, Transform::new_(tok.a,tok.b,tok.c,tok.d,tok.e,tok.f));
                break;
            case TransformListToken::Kind::Translate:
                ts = multiply(ts, Transform::new_(1.0,0.0,0.0,1.0,tok.tx,tok.ty));
                break;
            case TransformListToken::Kind::Scale:
                ts = multiply(ts, Transform::new_(tok.sx,0.0,0.0,tok.sy,0.0,0.0));
                break;
            case TransformListToken::Kind::Rotate: {
                double v = tok.angle * 3.14159265358979323846 / 180.0;
                double a = std::cos(v);
                double b = std::sin(v);
                double c = -b;
                double d = a;
                ts = multiply(ts, Transform::new_(a,b,c,d,0.0,0.0));
                break;
            }
            case TransformListToken::Kind::SkewX: {
                double c = std::tan(tok.angle * 3.14159265358979323846 / 180.0);
                ts = multiply(ts, Transform::new_(1.0,0.0,c,1.0,0.0,0.0));
                break;
            }
            case TransformListToken::Kind::SkewY: {
                double b = std::tan(tok.angle * 3.14159265358979323846 / 180.0);
                ts = multiply(ts, Transform::new_(1.0,b,0.0,1.0,0.0,0.0));
                break;
            }
        }
    }

    return ts;
}

} // namespace svgtypes
