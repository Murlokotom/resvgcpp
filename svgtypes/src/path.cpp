// Port of svgtypes/src/path.rs

#include "path.hpp"
#include <cmath>
#include <numbers>
#include <functional>

namespace svgtypes {

static inline bool is_cmd(uint8_t c) {
    return c=='M'||c=='m'||c=='Z'||c=='z'||c=='L'||c=='l'||c=='H'||c=='h'||
           c=='V'||c=='v'||c=='C'||c=='c'||c=='S'||c=='s'||c=='Q'||c=='q'||
           c=='T'||c=='t'||c=='A'||c=='a';
}
static inline bool is_absolute_cmd(uint8_t c) {
    return c=='M'||c=='Z'||c=='L'||c=='H'||c=='V'||c=='C'||c=='S'||c=='Q'||c=='T'||c=='A';
}
static inline uint8_t to_relative(uint8_t c) {
    switch (c) {
        case 'M': return 'm'; case 'Z': return 'z'; case 'L': return 'l';
        case 'H': return 'h'; case 'V': return 'v'; case 'C': return 'c';
        case 'S': return 's'; case 'Q': return 'q'; case 'T': return 't';
        case 'A': return 'a'; default: return c;
    }
}
static inline bool is_number_start(uint8_t c) {
    return (c>='0'&&c<='9') || c=='.' || c=='-' || c=='+';
}

uint8_t PathSegment::command() const {
    if (abs) {
        switch (kind) {
            case Kind::MoveTo: return 'M';
            case Kind::LineTo: return 'L';
            case Kind::HorizontalLineTo: return 'H';
            case Kind::VerticalLineTo: return 'V';
            case Kind::CurveTo: return 'C';
            case Kind::SmoothCurveTo: return 'S';
            case Kind::Quadratic: return 'Q';
            case Kind::SmoothQuadratic: return 'T';
            case Kind::EllipticalArc: return 'A';
            case Kind::ClosePath: return 'Z';
        }
    } else {
        switch (kind) {
            case Kind::MoveTo: return 'm';
            case Kind::LineTo: return 'l';
            case Kind::HorizontalLineTo: return 'h';
            case Kind::VerticalLineTo: return 'v';
            case Kind::CurveTo: return 'c';
            case Kind::SmoothCurveTo: return 's';
            case Kind::Quadratic: return 'q';
            case Kind::SmoothQuadratic: return 't';
            case Kind::EllipticalArc: return 'a';
            case Kind::ClosePath: return 'z';
        }
    }
    return 'M';
}

static Result<bool> parse_flag(Stream& s) {
    s.skip_spaces();
    auto c = s.curr_byte();
    if (c.is_err()) return c.unwrap_err();
    uint8_t ch = c.unwrap();
    if (ch == '0' || ch == '1') {
        s.advance(1);
        if (s.is_curr_byte_eq(',')) s.advance(1);
        s.skip_spaces();
        return ch == '1';
    }
    return Error::UnexpectedData(s.calc_char_pos_at(s.pos()));
}

static Result<PathSegment> next_impl(Stream& s, std::optional<uint8_t>& prev_cmd) {
    size_t start = s.pos();

    bool has_prev_cmd = prev_cmd.has_value();
    uint8_t first_char = s.curr_byte_unchecked();

    if (!has_prev_cmd && !is_cmd(first_char)) {
        return Error::UnexpectedData(s.calc_char_pos_at(start));
    }

    if (!has_prev_cmd && !(first_char == 'M' || first_char == 'm')) {
        // The first segment must be a MoveTo.
        return Error::UnexpectedData(s.calc_char_pos_at(start));
    }

    bool is_implicit_move_to = false;
    uint8_t cmd = 0;
    if (is_cmd(first_char)) {
        is_implicit_move_to = false;
        cmd = first_char;
        s.advance(1);
    } else if (is_number_start(first_char) && has_prev_cmd) {
        uint8_t p_cmd = *prev_cmd;
        if (p_cmd == 'Z' || p_cmd == 'z') {
            return Error::UnexpectedData(s.calc_char_pos_at(start));
        }
        if (p_cmd == 'M' || p_cmd == 'm') {
            is_implicit_move_to = true;
            cmd = is_absolute_cmd(p_cmd) ? (uint8_t)'L' : (uint8_t)'l';
        } else {
            is_implicit_move_to = false;
            cmd = p_cmd;
        }
    } else {
        return Error::UnexpectedData(s.calc_char_pos_at(start));
    }

    uint8_t cmdl = to_relative(cmd);
    bool absolute = is_absolute_cmd(cmd);
    Result<PathSegment> token = PathSegment::close_path(absolute);

    auto pn = [&](Result<double>& out) -> bool {
        auto v = s.parse_list_number();
        if (v.is_err()) { token = v.unwrap_err(); return false; }
        out = v.unwrap();
        return true;
    };

    switch (cmdl) {
        case 'm': {
            Result<double> x=0.0,y=0.0; if(!pn(x)||!pn(y)) return token.unwrap_err();
            token = PathSegment::move_to(absolute, x.unwrap(), y.unwrap());
            break;
        }
        case 'l': {
            Result<double> x=0.0,y=0.0; if(!pn(x)||!pn(y)) return token.unwrap_err();
            token = PathSegment::line_to(absolute, x.unwrap(), y.unwrap());
            break;
        }
        case 'h': {
            Result<double> x=0.0; if(!pn(x)) return token.unwrap_err();
            token = PathSegment::horizontal_line_to(absolute, x.unwrap());
            break;
        }
        case 'v': {
            Result<double> y=0.0; if(!pn(y)) return token.unwrap_err();
            token = PathSegment::vertical_line_to(absolute, y.unwrap());
            break;
        }
        case 'c': {
            Result<double> x1=0.0,y1=0.0,x2=0.0,y2=0.0,x=0.0,y=0.0;
            if(!pn(x1)||!pn(y1)||!pn(x2)||!pn(y2)||!pn(x)||!pn(y)) return token.unwrap_err();
            token = PathSegment::curve_to(absolute,x1.unwrap(),y1.unwrap(),x2.unwrap(),y2.unwrap(),x.unwrap(),y.unwrap());
            break;
        }
        case 's': {
            Result<double> x2=0.0,y2=0.0,x=0.0,y=0.0;
            if(!pn(x2)||!pn(y2)||!pn(x)||!pn(y)) return token.unwrap_err();
            token = PathSegment::smooth_curve_to(absolute,x2.unwrap(),y2.unwrap(),x.unwrap(),y.unwrap());
            break;
        }
        case 'q': {
            Result<double> x1=0.0,y1=0.0,x=0.0,y=0.0;
            if(!pn(x1)||!pn(y1)||!pn(x)||!pn(y)) return token.unwrap_err();
            token = PathSegment::quadratic(absolute,x1.unwrap(),y1.unwrap(),x.unwrap(),y.unwrap());
            break;
        }
        case 't': {
            Result<double> x=0.0,y=0.0; if(!pn(x)||!pn(y)) return token.unwrap_err();
            token = PathSegment::smooth_quadratic(absolute, x.unwrap(), y.unwrap());
            break;
        }
        case 'a': {
            Result<double> rx=0.0,ry=0.0,xar=0.0,x=0.0,y=0.0;
            if(!pn(rx)||!pn(ry)||!pn(xar)) return token.unwrap_err();
            auto la = parse_flag(s); if (la.is_err()) return la.unwrap_err();
            auto sw = parse_flag(s); if (sw.is_err()) return sw.unwrap_err();
            if(!pn(x)||!pn(y)) return token.unwrap_err();
            token = PathSegment::elliptical_arc(absolute, rx.unwrap(),ry.unwrap(),xar.unwrap(),la.unwrap(),sw.unwrap(),x.unwrap(),y.unwrap());
            break;
        }
        case 'z':
            token = PathSegment::close_path(absolute);
            break;
        default:
            return Error::UnexpectedData(s.calc_char_pos_at(start));
    }

    prev_cmd = is_implicit_move_to ? std::optional<uint8_t>(absolute ? (uint8_t)'M' : (uint8_t)'m') : std::optional<uint8_t>(cmd);
    return token;
}

std::optional<Result<PathSegment>> PathParser::next() {
    stream.skip_spaces();
    if (stream.at_end()) return std::nullopt;
    auto res = next_impl(stream, prev_cmd);
    if (res.is_err()) stream.jump_to_end();
    return res;
}

// --- SimplifyingPathParser ---

static constexpr double PI = 3.14159265358979323846;

static inline double deg_to_rad(double d) { return d * PI / 180.0; }

struct SvgArc {
    double from_x, from_y, to_x, to_y;
    double rx, ry, x_rotation;
    bool large_arc, sweep;
};

static inline bool svg_arc_is_straight(const SvgArc& a) {
    return std::abs(a.rx) <= 1e-5 || std::abs(a.ry) <= 1e-5 || (a.from_x==a.to_x && a.from_y==a.to_y);
}

struct ArcParams {
    double cx, cy, rx, ry, start_angle, sweep_angle, x_rotation;
};

static std::optional<ArcParams> arc_from_svg_arc(const SvgArc& arc) {
    if (svg_arc_is_straight(arc)) return std::nullopt;

    double rx = std::abs(arc.rx);
    double ry = std::abs(arc.ry);

    double xr = std::fmod(arc.x_rotation, 2.0 * PI);
    double sin_phi = std::sin(xr), cos_phi = std::cos(xr);
    double hd_x = (arc.from_x - arc.to_x) * 0.5;
    double hd_y = (arc.from_y - arc.to_y) * 0.5;
    double hs_x = (arc.from_x + arc.to_x) * 0.5;
    double hs_y = (arc.from_y + arc.to_y) * 0.5;

    // F6.5.1
    double p_x = cos_phi * hd_x + sin_phi * hd_y;
    double p_y = -sin_phi * hd_x + cos_phi * hd_y;

    // F6.6.2
    double rf = p_x*p_x/(rx*rx) + p_y*p_y/(ry*ry);
    if (rf > 1.0) {
        double scale = std::sqrt(rf);
        rx *= scale; ry *= scale;
    }

    double rxry = rx*ry;
    double rxpy = rx*p_y;
    double rypx = ry*p_x;
    double sum_of_sq = rxpy*rxpy + rypx*rypx;
    if (sum_of_sq == 0.0) return std::nullopt;

    // F6.5.2
    double sign_coe = (arc.large_arc == arc.sweep) ? -1.0 : 1.0;
    double coe = sign_coe * std::sqrt(std::abs((rxry*rxry - sum_of_sq) / sum_of_sq));
    double transformed_cx = coe * rxpy / ry;
    double transformed_cy = -coe * rypx / rx;

    // F6.5.3
    double center_x = cos_phi * transformed_cx - sin_phi * transformed_cy + hs_x;
    double center_y = sin_phi * transformed_cx + cos_phi * transformed_cy + hs_y;

    double start_vx = (p_x - transformed_cx) / rx;
    double start_vy = (p_y - transformed_cy) / ry;
    double end_vx = (-p_x - transformed_cx) / rx;
    double end_vy = (-p_y - transformed_cy) / ry;

    double start_angle = std::atan2(start_vy, start_vx);
    double sweep_angle = std::fmod(std::atan2(end_vy, end_vx) - start_angle, 2.0 * PI);
    if (arc.sweep && sweep_angle < 0.0) sweep_angle += 2.0 * PI;
    else if (!arc.sweep && sweep_angle > 0.0) sweep_angle -= 2.0 * PI;

    return ArcParams{center_x, center_y, rx, ry, start_angle, sweep_angle, arc.x_rotation};
}

static inline std::pair<double,double> rotate_pt(double x, double y, double angle) {
    double s = std::sin(angle), c = std::cos(angle);
    return {x*c - y*s, x*s + y*c};
}
static inline std::pair<double,double> sample_ellipse(double rx, double ry, double x_rot, double angle) {
    double s = std::sin(angle), c = std::cos(angle);
    double u = rx*c, v = ry*s;
    return rotate_pt(u, v, x_rot);
}

static void arc_to_cubic_beziers(const ArcParams& a, double tolerance,
    const std::function<void(double,double,double,double,double,double)>& cb) {
    double sign = (a.sweep_angle >= 0.0) ? 1.0 : -1.0;
    double scaled_err = std::max(a.rx, a.ry) / tolerance;
    double n_err = std::pow(1.1163 * scaled_err, 1.0/6.0);
    if (n_err < 3.999999) n_err = 3.999999;
    double n_d = std::ceil(n_err * std::abs(a.sweep_angle) * (1.0 / (2.0 * PI)));
    if (n_d < 1.0) n_d = 1.0;
    size_t n = (size_t)n_d;
    double angle_step = a.sweep_angle / n_d;
    double arm_len = (4.0/3.0) * std::tan(std::abs(0.25 * angle_step)) * sign;
    double angle0 = a.start_angle;
    auto [p0x, p0y] = sample_ellipse(a.rx, a.ry, a.x_rotation, angle0);

    for (size_t i = 0; i < n; ++i) {
        double angle1 = angle0 + angle_step;
        auto [e1x,e1y] = sample_ellipse(a.rx, a.ry, a.x_rotation, angle0 + PI/2.0);
        double p1x = p0x + arm_len * e1x;
        double p1y = p0y + arm_len * e1y;
        auto [p3x,p3y] = sample_ellipse(a.rx, a.ry, a.x_rotation, angle1);
        auto [e2x,e2y] = sample_ellipse(a.rx, a.ry, a.x_rotation, angle1 + PI/2.0);
        double p2x = p3x - arm_len * e2x;
        double p2y = p3y - arm_len * e2y;

        cb(a.cx + p1x, a.cy + p1y, a.cx + p2x, a.cy + p2y, a.cx + p3x, a.cy + p3y);

        angle0 = angle1;
        p0x = p3x; p0y = p3y;
    }
}

std::optional<Result<SimplePathSegment>> SimplifyingPathParser::next() {
    if (!buffer.empty()) {
        auto v = buffer.front();
        buffer.erase(buffer.begin());
        return Result<SimplePathSegment>(v);
    }

    auto seg_r = parser.next();
    if (!seg_r.has_value()) return std::nullopt;
    if (seg_r->is_err()) return Result<SimplePathSegment>(seg_r->unwrap_err());
    PathSegment segment = seg_r->unwrap();

    // If a ClosePath segment is followed by any command other than MoveTo or ClosePath
    // then MoveTo is implicit.
    if (prev_simple_seg.has_value() && prev_simple_seg->kind == SimplePathSegment::Kind::ClosePath) {
        if (!(segment.kind == PathSegment::Kind::MoveTo || segment.kind == PathSegment::Kind::ClosePath)) {
            auto new_seg = SimplePathSegment::move_to(prev_mx, prev_my);
            buffer.push_back(new_seg);
            prev_simple_seg = new_seg;
        }
    }

    switch (segment.kind) {
        case PathSegment::Kind::MoveTo: {
            double x = segment.x, y = segment.y;
            if (!segment.abs) {
                if (prev_simple_seg.has_value() && prev_simple_seg->kind == SimplePathSegment::Kind::ClosePath) {
                    x += prev_mx; y += prev_my;
                } else {
                    x += prev_x; y += prev_y;
                }
            }
            buffer.push_back(SimplePathSegment::move_to(x, y));
            prev_seg = segment;
            break;
        }
        case PathSegment::Kind::LineTo: {
            double x = segment.x, y = segment.y;
            if (!segment.abs) { x += prev_x; y += prev_y; }
            buffer.push_back(SimplePathSegment::line_to(x, y));
            prev_seg = segment;
            break;
        }
        case PathSegment::Kind::HorizontalLineTo: {
            double x = segment.x;
            if (!segment.abs) x += prev_x;
            buffer.push_back(SimplePathSegment::line_to(x, prev_y));
            prev_seg = segment;
            break;
        }
        case PathSegment::Kind::VerticalLineTo: {
            double y = segment.y;
            if (!segment.abs) y += prev_y;
            buffer.push_back(SimplePathSegment::line_to(prev_x, y));
            prev_seg = segment;
            break;
        }
        case PathSegment::Kind::CurveTo: {
            double x1=segment.x1,y1=segment.y1,x2=segment.x2,y2=segment.y2,x=segment.x,y=segment.y;
            if (!segment.abs) { x1+=prev_x; y1+=prev_y; x2+=prev_x; y2+=prev_y; x+=prev_x; y+=prev_y; }
            buffer.push_back(SimplePathSegment::curve_to(x1,y1,x2,y2,x,y));
            prev_seg = PathSegment::curve_to(true,x1,y1,x2,y2,x,y);
            break;
        }
        case PathSegment::Kind::SmoothCurveTo: {
            double x2=segment.x2,y2=segment.y2,x=segment.x,y=segment.y;
            double x1, y1;
            if (prev_seg.kind == PathSegment::Kind::CurveTo || prev_seg.kind == PathSegment::Kind::SmoothCurveTo) {
                double px2 = prev_seg.x2, py2 = prev_seg.y2, px = prev_seg.x, py = prev_seg.y;
                x1 = px * 2.0 - px2; y1 = py * 2.0 - py2;
            } else {
                x1 = prev_x; y1 = prev_y;
            }
            if (!segment.abs) { x2+=prev_x; y2+=prev_y; x+=prev_x; y+=prev_y; }
            buffer.push_back(SimplePathSegment::curve_to(x1,y1,x2,y2,x,y));
            prev_seg = PathSegment::smooth_curve_to(true,x2,y2,x,y);
            break;
        }
        case PathSegment::Kind::Quadratic: {
            double x1=segment.x1,y1=segment.y1,x=segment.x,y=segment.y;
            if (!segment.abs) { x1+=prev_x; y1+=prev_y; x+=prev_x; y+=prev_y; }
            buffer.push_back(SimplePathSegment::quadratic(x1,y1,x,y));
            prev_seg = PathSegment::quadratic(true,x1,y1,x,y);
            break;
        }
        case PathSegment::Kind::SmoothQuadratic: {
            double x=segment.x,y=segment.y;
            double x1, y1;
            if (prev_seg.kind == PathSegment::Kind::Quadratic) {
                x1 = prev_seg.x * 2.0 - prev_seg.x1; y1 = prev_seg.y * 2.0 - prev_seg.y1;
            } else if (prev_seg.kind == PathSegment::Kind::SmoothQuadratic) {
                x1 = prev_seg.x * 2.0 - prev_tx; y1 = prev_seg.y * 2.0 - prev_ty;
            } else {
                x1 = prev_x; y1 = prev_y;
            }
            prev_tx = x1; prev_ty = y1;
            if (!segment.abs) { x+=prev_x; y+=prev_y; }
            buffer.push_back(SimplePathSegment::quadratic(x1,y1,x,y));
            prev_seg = PathSegment::smooth_quadratic(true,x,y);
            break;
        }
        case PathSegment::Kind::EllipticalArc: {
            double x = segment.x, y = segment.y;
            if (!segment.abs) { x += prev_x; y += prev_y; }
            SvgArc sarc{prev_x, prev_y, x, y, segment.rx, segment.ry, deg_to_rad(segment.x_axis_rotation), segment.large_arc, segment.sweep};
            auto ap = arc_from_svg_arc(sarc);
            if (ap.has_value()) {
                arc_to_cubic_beziers(*ap, 0.1, [&](double x1,double y1,double x2,double y2,double xx,double yy){
                    buffer.push_back(SimplePathSegment::curve_to(x1,y1,x2,y2,xx,yy));
                });
            } else {
                buffer.push_back(SimplePathSegment::line_to(x, y));
            }
            prev_seg = segment;
            break;
        }
        case PathSegment::Kind::ClosePath: {
            if (prev_simple_seg.has_value() && prev_simple_seg->kind == SimplePathSegment::Kind::ClosePath) {
                // Do not add sequential ClosePath segments.
            } else {
                buffer.push_back(SimplePathSegment::close_path());
            }
            prev_seg = segment;
            break;
        }
    }

    // Remember last position.
    if (!buffer.empty()) {
        auto new_segment = buffer.back();
        prev_simple_seg = new_segment;
        switch (new_segment.kind) {
            case SimplePathSegment::Kind::MoveTo:
                prev_x = new_segment.x; prev_y = new_segment.y;
                prev_mx = prev_x; prev_my = prev_y;
                break;
            case SimplePathSegment::Kind::LineTo:
                prev_x = new_segment.x; prev_y = new_segment.y;
                break;
            case SimplePathSegment::Kind::CurveTo:
                prev_x = new_segment.x; prev_y = new_segment.y;
                break;
            case SimplePathSegment::Kind::Quadratic:
                prev_x = new_segment.x; prev_y = new_segment.y;
                break;
            case SimplePathSegment::Kind::ClosePath:
                prev_x = prev_mx; prev_y = prev_my;
                break;
        }
    }

    if (buffer.empty()) return next();

    auto v = buffer.front();
    buffer.erase(buffer.begin());
    return Result<SimplePathSegment>(v);
}

} // namespace svgtypes
