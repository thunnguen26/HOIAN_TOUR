// ============================================================================
// Procedural generator for Chua Cau (Lai Vien Kieu), Hoi An in modern C++17.
// Translates the procedural architectural builder into high-performance C++.
// ============================================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using json = nlohmann::json;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTau = 6.28318530717958647692f;

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
};

inline Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator*(float s, const Vec3& a) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(const Vec3& a) { return std::sqrt(dot(a, a)); }
inline Vec3 unit(const Vec3& a) {
    float l = length(a);
    return l > 1e-12f ? a * (1.0f / l) : a;
}

struct Color {
    uint8_t r = 0, g = 0, b = 0;
    Color() = default;
    Color(int r_, int g_, int b_)
        : r(static_cast<uint8_t>(std::clamp(r_, 0, 255))),
          g(static_cast<uint8_t>(std::clamp(g_, 0, 255))),
          b(static_cast<uint8_t>(std::clamp(b_, 0, 255))) {}
};

inline Color tint(const Color& c, float k) {
    return {
        static_cast<int>(std::round(c.r * k)),
        static_cast<int>(std::round(c.g * k)),
        static_cast<int>(std::round(c.b * k))
    };
}

// Deterministic 32-bit hash (fixed seed) used to give every stone its own
// brightness. Hashing the block's grid coordinates instead of drawing from the
// RNG stream keeps a block's tone identical even if the build order changes.
inline uint32_t hashBlockId(uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}

// +-8 % brightness per block, baked into the vertex colour (linear space).
inline Color blockJitter(const Color& c, uint32_t blockId) {
    const uint32_t h = hashBlockId(blockId * 0x9e3779b1u + 1719u);
    const float r = static_cast<float>(h & 0x00ffffffu) / 16777215.0f;
    return tint(c, 0.92f + 0.16f * r);
}

inline float srgbToLinear(float v) {
    float val = v / 255.0f;
    return (val <= 0.04045f) ? (val / 12.92f) : std::pow((val + 0.055f) / 1.055f, 2.4f);
}

// ----------------------------------------------------------------------------
// Color Palette calibrated to the August 2024 comprehensive restoration
// ----------------------------------------------------------------------------
const Color C_WOOD_OLD(88, 56, 38);
const Color C_WOOD_NEW(174, 122, 68);
const Color C_WOOD_DARK(58, 38, 28);
const Color C_LIME_RED(169, 58, 36);
const Color C_WALL_WHITE(205, 197, 178);
const Color C_WALL_GRAY(165, 155, 136);
const Color C_TILE_NEW(165, 105, 73);
const Color C_TILE_OLD(137, 99, 77);
const Color C_TILE_MOSS(126, 104, 79);
const Color C_COBALT(30, 74, 168);
const Color C_PORCELAIN(236, 239, 241);
const Color C_STONE_DRY(142, 135, 120);
const Color C_STONE_WET(63, 74, 51);
const Color C_GOLD(217, 168, 63);
const Color C_SEAL_RED(185, 35, 28);
const Color C_EYE_RED(179, 32, 26);

// ----------------------------------------------------------------------------
// Mesh Representation
// ----------------------------------------------------------------------------
class Mesh {
public:
    std::vector<float> pos;
    std::vector<float> norm;
    std::vector<uint8_t> col;
    std::vector<uint32_t> idx;

    struct VertKey {
        int32_t px, py, pz;
        int32_t nx, ny, nz;
        uint32_t color;
        bool operator<(const VertKey& o) const {
            return std::tie(px, py, pz, nx, ny, nz, color) <
                   std::tie(o.px, o.py, o.pz, o.nx, o.ny, o.nz, o.color);
        }
    };
    std::map<VertKey, uint32_t> cache;

    static VertKey makeKey(const Vec3& p, const Vec3& n, const Color& c) {
        auto q = [](float v) -> int32_t { return static_cast<int32_t>(std::round(v * 10000.0f)); };
        uint32_t colInt = (uint32_t)c.r | ((uint32_t)c.g << 8) | ((uint32_t)c.b << 16);
        return {q(p.x), q(p.y), q(p.z), q(n.x), q(n.y), q(n.z), colInt};
    }

    void face(const std::vector<Vec3>& pts, const Color& color, const std::vector<Vec3>& normals = {}) {
        if (pts.size() < 3) return;
        Vec3 n = unit(cross(pts[1] - pts[0], pts[2] - pts[0]));
        uint8_t lr = static_cast<uint8_t>(std::clamp(static_cast<int>(std::round(255.0f * srgbToLinear(color.r))), 0, 255));
        uint8_t lg = static_cast<uint8_t>(std::clamp(static_cast<int>(std::round(255.0f * srgbToLinear(color.g))), 0, 255));
        uint8_t lb = static_cast<uint8_t>(std::clamp(static_cast<int>(std::round(255.0f * srgbToLinear(color.b))), 0, 255));
        Color linCol{lr, lg, lb};

        std::vector<uint32_t> ids;
        ids.reserve(pts.size());
        for (size_t i = 0; i < pts.size(); ++i) {
            Vec3 normVec = normals.empty() ? n : normals[i];
            VertKey key = makeKey(pts[i], normVec, linCol);
            auto it = cache.find(key);
            uint32_t vidx;
            if (it == cache.end()) {
                vidx = static_cast<uint32_t>(pos.size() / 3);
                cache[key] = vidx;
                pos.push_back(pts[i].x); pos.push_back(pts[i].y); pos.push_back(pts[i].z);
                norm.push_back(normVec.x); norm.push_back(normVec.y); norm.push_back(normVec.z);
                col.push_back(lr); col.push_back(lg); col.push_back(lb); col.push_back(255);
            } else {
                vidx = it->second;
            }
            ids.push_back(vidx);
        }

        for (size_t i = 1; i + 1 < ids.size(); ++i) {
            idx.push_back(ids[0]);
            idx.push_back(ids[i]);
            idx.push_back(ids[i + 1]);
        }
    }

    void box(const Vec3& c, const Vec3& size, const Color& color) {
        float a = size.x * 0.5f, b = size.y * 0.5f, d = size.z * 0.5f;
        Vec3 p[8] = {
            {c.x - a, c.y - b, c.z - d},
            {c.x + a, c.y - b, c.z - d},
            {c.x + a, c.y - b, c.z + d},
            {c.x - a, c.y - b, c.z + d},
            {c.x - a, c.y + b, c.z - d},
            {c.x + a, c.y + b, c.z - d},
            {c.x + a, c.y + b, c.z + d},
            {c.x - a, c.y + b, c.z + d}
        };
        const int faces[6][4] = {
            {0, 1, 2, 3},
            {4, 7, 6, 5},
            {0, 4, 5, 1},
            {1, 5, 6, 2},
            {2, 6, 7, 3},
            {3, 7, 4, 0}
        };
        for (const auto& f : faces) {
            face({p[f[0]], p[f[1]], p[f[2]], p[f[3]]}, color);
        }
    }

    void rod(const Vec3& a, const Vec3& b, float r, const Color& color, int n = 10, float end = -1.0f) {
        if (end < 0.0f) end = r;
        Vec3 w = unit(b - a);
        Vec3 perpRef = (std::abs(w.z) < 0.9f) ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
        Vec3 u = unit(cross(perpRef, w));
        Vec3 v = cross(w, u);

        std::vector<Vec3> ns(n), lo(n), hi(n);
        for (int i = 0; i < n; ++i) {
            float ang = i * kTau / n;
            ns[i] = u * std::cos(ang) + v * std::sin(ang);
            lo[i] = a + ns[i] * r;
            hi[i] = b + ns[i] * end;
        }

        for (int i = 0; i < n; ++i) {
            int j = (i + 1) % n;
            std::vector<Vec3> quad = {lo[i], lo[j], hi[j], hi[i]};
            if (n > 5) {
                face(quad, color, {ns[i], ns[j], ns[j], ns[i]});
            } else {
                face(quad, color);
            }
        }
        std::vector<Vec3> loRev = lo;
        std::reverse(loRev.begin(), loRev.end());
        face(loRev, color);
        face(hi, color);
    }

    void path(const std::vector<Vec3>& points, float r, const Color& color, int n = 7) {
        for (size_t i = 0; i + 1 < points.size(); ++i) {
            if (points[i].x != points[i + 1].x || points[i].y != points[i + 1].y || points[i].z != points[i + 1].z) {
                rod(points[i], points[i + 1], r, color, n);
            }
        }
    }
};

// ----------------------------------------------------------------------------
// Architectural Details
// ----------------------------------------------------------------------------
void deck_plank(Mesh& mesh, float x, float y, float width, const Color& color) {
    float a = width / 2.0f;
    const std::vector<std::pair<float, float>> section = {
        {-a, -0.11f}, {a, -0.11f}, {a, -0.006f}, {a - 0.006f, 0.0f},
        {-a + 0.006f, 0.0f}, {-a, -0.006f}
    };
    std::vector<Vec3> ends0, ends1;
    for (const auto& p : section) {
        ends0.push_back({x + p.first, y + p.second, -1.59f});
        ends1.push_back({x + p.first, y + p.second, 1.59f});
    }
    std::vector<Vec3> ends0Rev = ends0;
    std::reverse(ends0Rev.begin(), ends0Rev.end());
    mesh.face(ends0Rev, color);
    mesh.face(ends1, color);
    for (size_t i = 0; i < section.size(); ++i) {
        size_t j = (i + 1) % section.size();
        mesh.face({ends0[i], ends0[j], ends1[j], ends1[i]}, color);
    }
}

template<typename PointFn, typename CrownFn>
void central_crest(Mesh& mesh, PointFn point, float half, CrownFn crown) {
    Color lime(190, 177, 151), blue(38, 76, 127), porcelain(223, 222, 207);
    auto panel_point = [&](float x, float depth, float h) {
        return point(x, depth, crown(x) + h);
    };

    for (int i = 0; i < 36; ++i) {
        float a = -half + 2.0f * half * i / 36.0f;
        float b = -half + 2.0f * half * (i + 1) / 36.0f;
        mesh.rod(panel_point(a, 0, 0.12f), panel_point(b, 0, 0.12f), 0.046f, lime, 8);
        mesh.rod(panel_point(a, 0, 0.41f), panel_point(b, 0, 0.41f), 0.047f, lime, 8);
        mesh.rod(panel_point(a, 0, 0.447f), panel_point(b, 0, 0.447f), 0.018f, porcelain, 8);
        if (std::abs((a + b) / 2.0f) > 0.73f) {
            for (float depth : {-0.034f, 0.034f}) {
                mesh.face({panel_point(a, depth, 0.13f), panel_point(b, depth, 0.13f),
                           panel_point(b, depth, 0.40f), panel_point(a, depth, 0.40f)}, lime);
            }
        }
    }
    for (float x : {-half, -0.75f, 0.75f, half}) {
        mesh.rod(panel_point(x, 0, 0.12f), panel_point(x, 0, 0.42f), 0.045f, porcelain, 8);
    }

    for (float x : {-0.54f, -0.27f, 0.0f, 0.27f, 0.54f}) {
        for (int i = 0; i < 24; ++i) {
            float angles[2] = {kTau * i / 24.0f, kTau * (i + 1) / 24.0f};
            auto ring = [&](float angle, bool inner, float depth) {
                float c = std::cos(angle), s = std::sin(angle);
                float r = inner ? (0.052f / std::max(std::abs(c), std::abs(s))) : 0.133f;
                return panel_point(x + r * c, depth, 0.267f + r * s);
            };
            for (float depth : {-0.04f, 0.04f}) {
                mesh.face({ring(angles[0], true, depth), ring(angles[1], true, depth),
                           ring(angles[1], false, depth), ring(angles[0], false, depth)}, Color(160, 110, 76));
            }
            for (bool inner : {true, false}) {
                mesh.face({ring(angles[0], inner, -0.04f), ring(angles[1], inner, -0.04f),
                           ring(angles[1], inner, 0.04f), ring(angles[0], inner, 0.04f)}, Color(143, 92, 65));
            }
        }
    }

    struct RadialRing { float r0, r1, d0, d1; Color c; };
    const RadialRing rings[4] = {
        {0.0f, 0.044f, 0.055f, 0.056f, blue},
        {0.044f, 0.112f, 0.056f, 0.069f, porcelain},
        {0.112f, 0.127f, 0.069f, 0.078f, blue},
        {0.127f, 0.14f, 0.078f, 0.075f, porcelain}
    };
    for (float x : {-1.83f, -1.24f, 1.24f, 1.83f}) {
        for (float side : {-1.0f, 1.0f}) {
            for (int i = 0; i < 32; ++i) {
                float angles[2] = {kTau * i / 32.0f, kTau * (i + 1) / 32.0f};
                for (const auto& rr : rings) {
                    auto p = [&](float r, float d, float t) {
                        return panel_point(x + r * std::cos(t), side * d, 0.27f + r * std::sin(t));
                    };
                    std::vector<Vec3> pts = {p(rr.r1, rr.d1, angles[0]), p(rr.r1, rr.d1, angles[1]), p(rr.r0, rr.d0, angles[1])};
                    if (rr.r0 > 0.0f) pts.push_back(p(rr.r0, rr.d0, angles[0]));
                    Color col = (rr.r0 == 0.044f && i % 4 == 0) ? blue : rr.c;
                    mesh.face(pts, col);
                }
            }
        }
    }

    mesh.rod(panel_point(0, -0.065f, 0.61f), panel_point(0, 0.065f, 0.61f), 0.128f, Color(185, 113, 63), 28);
    for (float sign : {-1.0f, 1.0f}) {
        for (const auto& span_info : {std::make_tuple(0.12f, 0.48f, 0.46f), std::make_tuple(0.29f, 0.47f, 0.27f)}) {
            float x_off = std::get<0>(span_info);
            float h_off = std::get<1>(span_info);
            float span = std::get<2>(span_info);
            std::vector<Vec3> pts;
            for (int i = 0; i < 16; ++i) {
                float px = sign * (x_off + span * i / 15.0f);
                float py = h_off + 0.12f * std::sin(i * kPi / 10.0f) + 0.07f * i / 15.0f;
                pts.push_back(panel_point(px, 0, py));
            }
            mesh.path(pts, 0.032f, porcelain, 8);
        }
    }
}

void add_shophouse(Mesh& mesh, float x, float z, float facing, float width, float height, Color plaster, bool turn = false) {
    auto p = [&](float u, float y, float d) -> Vec3 {
        return turn ? Vec3(x + facing * d, y, z + u) : Vec3(x + u, y, z + facing * d);
    };
    auto box = [&](float u, float y, float d, float w, float h, float depth, Color color) {
        mesh.box(p(u, y, d), turn ? Vec3(depth, h, w) : Vec3(w, h, depth), color);
    };

    Color wood(99, 72, 48), dark(60, 49, 38), clay(138, 89, 64);
    float ground = 1.15f, opening = width * 0.45f;
    box(0, ground + height * 0.5f, -2.75f, width, height, 4.0f, plaster);
    for (float side : {-1.0f, 1.0f}) {
        float jamb = (width - opening) * 0.5f;
        box(side * (opening + jamb) * 0.5f, ground + height * 0.5f, -0.38f, jamb, height, 0.78f, plaster);
        box(side * (opening * 0.5f + 0.035f), ground + 1.12f, -0.02f, 0.10f, 2.24f, 0.14f, wood);
    }
    box(0, ground + (height + 2.2f) * 0.5f, -0.38f, opening, height - 2.2f, 0.78f, plaster);
    for (int i = 0; i < 6; ++i) {
        float u = opening * ((i + 0.5f) / 6.0f - 0.5f);
        box(u, ground + 1.18f, -0.72f, opening / 6.0f - 0.018f, 2.15f, 0.085f, tint(wood, 0.83f + 0.05f * (i % 3)));
        box(u, ground + 1.62f, -0.665f, opening / 6.0f - 0.045f, 0.54f, 0.032f, dark);
    }
    for (float side : {-1.0f, 1.0f}) {
        float u = side * (width * 0.5f + 0.012f);
        mesh.face({p(u, ground + height, 0), p(u, ground + height, -4.75f),
                   p(u, ground + height + 1.04f, -2.3f)}, tint(plaster, 0.95f));
        box(u, ground + 0.24f, -2.34f, 0.055f, 0.45f, 4.72f, tint(plaster, 0.73f));
        box(u, ground + 1.78f, -2.50f, 0.075f, 1.48f, 0.98f, dark);
        for (float d : {-2.74f, -2.26f}) {
            box(u + side * 0.046f, ground + 1.78f, d, 0.09f, 1.35f, 0.43f, wood);
            for (int j = 0; j < 7; ++j) {
                box(u + side * 0.096f, ground + 1.49f + j * 0.105f, d, 0.04f, 0.039f, 0.36f, tint(wood, 0.74f));
            }
        }
        box(u + side * 0.05f, ground + 1.02f, -2.50f, 0.17f, 0.09f, 1.12f, wood);
    }
    box(0, ground + 0.08f, 0.42f, opening + 0.5f, 0.16f, 0.95f, Color(153, 145, 126));
    box(0, ground + 0.18f, -0.15f, opening + 0.18f, 0.20f, 0.83f, Color(175, 163, 140));
    for (float side : {-1.0f, 1.0f}) {
        float u = side * (width * 0.5f - 0.18f);
        box(u, ground + 1.15f, 0.94f, 0.095f, 2.3f, 0.095f, wood);
        mesh.rod(p(u, ground + 1.86f, 0.94f), p(u, ground + 2.34f, 0.53f), 0.053f, wood, 4);
    }
    auto roof = [&](float lo, float hi, float d0, float d1, float over) {
        float w = width * 0.5f + over;
        Vec3 a = p(-w, lo, d0), b = p(w, lo, d0), c = p(w, hi, d1), e = p(-w, hi, d1);
        mesh.face({a, b, c, e}, clay);
        mesh.face({a, b, p(w, lo - 0.085f, d0), p(-w, lo - 0.085f, d0)}, tint(clay, 0.72f));
        int divisions = std::max(1, static_cast<int>(std::round(width / 0.22f)));
        for (int j = 0; j <= divisions; ++j) {
            float u = -w + 2.0f * w * j / divisions;
            mesh.rod(p(u, lo + 0.018f, d0), p(u, hi + 0.018f, d1), 0.036f, tint(clay, 1.09f), 6);
        }
    };
    roof(ground + 2.35f, ground + 2.75f, 1.20f, -0.08f, 0.10f);
    roof(ground + height, ground + height + 1.05f, 0.26f, -2.3f, 0.17f);
    roof(ground + height, ground + height + 1.05f, -4.98f, -2.3f, 0.17f);
    box(0, ground + 2.31f, -0.02f, opening, 0.20f, 0.06f, dark);
    for (int j = 0; j < 11; ++j) {
        box(opening * (j - 5) / 11.0f, ground + 2.31f, 0.024f, 0.035f, 0.18f, 0.04f, wood);
    }
}

void landing(Mesh& mesh) {
    for (int i = 0; i < 6; ++i) {
        float x = 4.32f + i * 0.34f;
        float top = 0.20f + i * 0.16f;
        for (int j = 0; j < 3; ++j) {
            mesh.box({x, (top - 0.32f) * 0.5f, 5.40f + 0.75f * j}, {0.34f, top + 0.32f, 0.745f},
                     tint(Color(157, 149, 127), 0.91f + 0.025f * ((i + 2 * j) % 5)));
        }
    }
    for (int j = 0; j < 3; ++j) {
        mesh.box({3.78f, -0.06f, 5.40f + 0.75f * j}, {0.77f, 0.52f, 0.745f},
                 tint(Color(148, 143, 123), 1.0f + 0.018f * j));
    }
}

void plaque_letters(Mesh& mesh, float cy, float z, const Color& gold, const fs::path& pgmPath) {
    std::ifstream f(pgmPath, std::ios::binary);
    if (!f.is_open()) {
        std::cerr << "Warning: Could not open plaque-lettering.pgm at " << pgmPath << std::endl;
        return;
    }
    std::string magic;
    f >> magic;
    if (magic != "P5") return;
    int width = 0, height = 0, maxVal = 0;
    f >> width >> height >> maxVal;
    f.get(); // skip single whitespace/newline
    std::vector<uint8_t> pixels(width * height);
    f.read(reinterpret_cast<char*>(pixels.data()), width * height);

    struct V3C { float x, y, c; };
    auto clipped = [](const std::vector<V3C>& vertices, float threshold, bool above) {
        std::vector<V3C> out;
        V3C prev = vertices.back();
        for (const auto& cur : vertices) {
            if ((prev.c >= threshold) != (cur.c >= threshold)) {
                float t = (threshold - prev.c) / (cur.c - prev.c);
                out.push_back({prev.x + t * (cur.x - prev.x), prev.y + t * (cur.y - prev.y), threshold});
            }
            if ((cur.c >= threshold) == above) out.push_back(cur);
            prev = cur;
        }
        return out;
    };

    const float low = 56.5f, high = 189.5f;
    auto point = [&](const V3C& v) -> Vec3 {
        float t = std::clamp((v.c - low) / (high - low), 0.0f, 1.0f);
        return {
            ((v.x / (width - 1.0f) - 0.5f) * 0.996f + 0.017f),
            cy + (0.5f - v.y / (height - 1.0f)) * 0.346f,
            z + 0.038f + t * 0.009f
        };
    };

    for (int y = 0; y < height - 1; ++y) {
        int x = 0;
        while (x < width - 1) {
            auto coverage = [&](int i, int j) -> float {
                return static_cast<float>(pixels[j * width + i]);
            };
            std::vector<V3C> corners = {
                {static_cast<float>(x), static_cast<float>(y + 1), coverage(x, y + 1)},
                {static_cast<float>(x + 1), static_cast<float>(y + 1), coverage(x + 1, y + 1)},
                {static_cast<float>(x + 1), static_cast<float>(y), coverage(x + 1, y)},
                {static_cast<float>(x), static_cast<float>(y), coverage(x, y)}
            };
            float minC = std::min({corners[0].c, corners[1].c, corners[2].c, corners[3].c});
            float maxC = std::max({corners[0].c, corners[1].c, corners[2].c, corners[3].c});
            if (minC >= high) {
                int end = x + 1;
                while (end + 1 < width && std::min(coverage(end + 1, y), coverage(end + 1, y + 1)) >= high) {
                    end++;
                }
                mesh.face({point({static_cast<float>(x), static_cast<float>(y + 1), 255.0f}),
                           point({static_cast<float>(end), static_cast<float>(y + 1), 255.0f}),
                           point({static_cast<float>(end), static_cast<float>(y), 255.0f}),
                           point({static_cast<float>(x), static_cast<float>(y), 255.0f})}, gold);
                x = end;
                continue;
            }
            if (maxC > low) {
                std::vector<std::vector<V3C>> tris = {
                    {corners[0], corners[1], corners[2]},
                    {corners[0], corners[2], corners[3]}
                };
                for (const auto& tri : tris) {
                    auto facePoly = clipped(tri, high, true);
                    auto bevelPoly = clipped(tri, low, true);
                    if (!bevelPoly.empty()) bevelPoly = clipped(bevelPoly, high, false);
                    for (const auto& item : {std::make_pair(facePoly, gold), std::make_pair(bevelPoly, tint(gold, 0.92f))}) {
                        if (item.first.size() >= 3) {
                            std::vector<Vec3> pts;
                            for (const auto& v : item.first) pts.push_back(point(v));
                            mesh.face(pts, item.second);
                        }
                    }
                }
            }
            x++;
        }
    }
}

// ----------------------------------------------------------------------------
// GLB Exporter
// ----------------------------------------------------------------------------
void write_glb(const std::map<std::string, Mesh>& scene, const fs::path& outPath) {
    std::vector<uint8_t> binBuffer;
    json views = json::array();
    json accessors = json::array();
    json nodes = json::array();
    json meshesDesc = json::array();

    auto appendPad4 = [](std::vector<uint8_t>& buf, uint8_t padByte = 0) {
        size_t pad = (4 - (buf.size() % 4)) % 4;
        for (size_t i = 0; i < pad; ++i) buf.push_back(padByte);
    };

    auto addAccessor = [&](const void* data, size_t byteLength, int compType, const std::string& type,
                           size_t count, int target, json extra = json::object()) -> int {
        appendPad4(binBuffer, 0);
        size_t byteOffset = binBuffer.size();
        const uint8_t* bytePtr = reinterpret_cast<const uint8_t*>(data);
        binBuffer.insert(binBuffer.end(), bytePtr, bytePtr + byteLength);

        json view = {
            {"buffer", 0},
            {"byteOffset", byteOffset},
            {"byteLength", byteLength},
            {"target", target}
        };
        views.push_back(view);

        json acc = {
            {"bufferView", views.size() - 1},
            {"componentType", compType},
            {"type", type},
            {"count", count}
        };
        for (auto& el : extra.items()) {
            acc[el.key()] = el.value();
        }
        accessors.push_back(acc);
        return static_cast<int>(accessors.size() - 1);
    };

    int nodeIndex = 0;
    for (const auto& pair : scene) {
        const std::string& name = pair.first;
        const Mesh& m = pair.second;
        if (m.pos.empty() || m.idx.empty()) continue;

        size_t vertCount = m.pos.size() / 3;
        float minP[3] = {1e9f, 1e9f, 1e9f};
        float maxP[3] = {-1e9f, -1e9f, -1e9f};
        for (size_t i = 0; i < vertCount; ++i) {
            for (int k = 0; k < 3; ++k) {
                minP[k] = std::min(minP[k], m.pos[i * 3 + k]);
                maxP[k] = std::max(maxP[k], m.pos[i * 3 + k]);
            }
        }

        int posAcc = addAccessor(m.pos.data(), m.pos.size() * sizeof(float), 5126, "VEC3", vertCount, 34962,
                                 {{"min", {minP[0], minP[1], minP[2]}}, {"max", {maxP[0], maxP[1], maxP[2]}}});
        int normAcc = addAccessor(m.norm.data(), m.norm.size() * sizeof(float), 5126, "VEC3", vertCount, 34962);
        int colAcc = addAccessor(m.col.data(), m.col.size(), 5121, "VEC4", vertCount, 34962, {{"normalized", true}});
        int idxAcc = addAccessor(m.idx.data(), m.idx.size() * sizeof(uint32_t), 5125, "SCALAR", m.idx.size(), 34963);

        nodes.push_back({
            {"name", name},
            {"mesh", meshesDesc.size()}
        });
        meshesDesc.push_back({
            {"name", name},
            {"primitives", {{
                {"attributes", {
                    {"POSITION", posAcc},
                    {"NORMAL", normAcc},
                    {"COLOR_0", colAcc}
                }},
                {"indices", idxAcc},
                {"material", 0}
            }}}
        });
        nodeIndex++;
    }

    std::vector<int> allNodeIndices(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) allNodeIndices[i] = static_cast<int>(i);

    json doc = {
        {"asset", {{"version", "2.0"}, {"generator", "Hoi An C++ Architectural Generator"}}},
        {"scene", 0},
        {"scenes", {{{"nodes", allNodeIndices}}}},
        {"nodes", nodes},
        {"meshes", meshesDesc},
        {"materials", {{
            {"doubleSided", true},
            {"pbrMetallicRoughness", {{"metallicFactor", 0.0f}, {"roughnessFactor", 0.84f}}}
        }}},
        {"accessors", accessors},
        {"bufferViews", views},
        {"buffers", {{{"byteLength", binBuffer.size()}}}}
    };

    std::string jsonStr = doc.dump();
    // pad JSON to 4 bytes with spaces
    size_t jsonPad = (4 - (jsonStr.size() % 4)) % 4;
    jsonStr.append(jsonPad, ' ');

    appendPad4(binBuffer, 0);

    fs::create_directories(outPath.parent_path());
    std::ofstream out(outPath, std::ios::binary);
    if (!out.is_open()) {
        throw std::runtime_error("Cannot write to output file: " + outPath.string());
    }

    uint32_t totalLength = 12 + 8 + static_cast<uint32_t>(jsonStr.size()) + 8 + static_cast<uint32_t>(binBuffer.size());
    // GLB Header
    out.write("glTF", 4);
    uint32_t version = 2;
    out.write(reinterpret_cast<const char*>(&version), 4);
    out.write(reinterpret_cast<const char*>(&totalLength), 4);

    // Chunk 0: JSON
    uint32_t jsonLength = static_cast<uint32_t>(jsonStr.size());
    out.write(reinterpret_cast<const char*>(&jsonLength), 4);
    out.write("JSON", 4);
    out.write(jsonStr.data(), jsonStr.size());

    // Chunk 1: BIN
    uint32_t binLength = static_cast<uint32_t>(binBuffer.size());
    out.write(reinterpret_cast<const char*>(&binLength), 4);
    out.write("BIN\0", 4);
    out.write(reinterpret_cast<const char*>(binBuffer.data()), binBuffer.size());
    out.close();
}

// ----------------------------------------------------------------------------
// Phase 5: Curved Roof, Yin-Yang Tiles & Bezier Ridge Crest
// ----------------------------------------------------------------------------
inline Vec3 cubicBezier(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t) {
    float u = 1.0f - t;
    float uu = u * u;
    float tt = t * t;
    return (uu * u) * p0 + (3.0f * uu * t) * p1 + (3.0f * u * tt) * p2 + (tt * t) * p3;
}

// Computes roof surface elevation from local longitudinal coordinate a in [-half, half]
// and transverse coordinate b in [0, span]. Combines concave transverse sweep (curvature)
// with smooth longitudinal eave upturn toward the bay ends.
inline float curvedRoofHeight(float a, float b, float half, float span, float crest,
                              float curvature, float upturn) {
    float t = std::clamp(std::abs(b) / std::max(span, 1e-4f), 0.0f, 1.0f);
    float u = std::clamp(std::abs(a) / std::max(half, 1e-4f), 0.0f, 1.0f);
    float drop = 1.16f * ((1.0f + curvature) * t - curvature * t * t);
    float sweep = upturn * std::pow(u, 3.2f) * (0.45f + 0.55f * t);
    return crest - drop + sweep;
}

// Finite-difference surface normal for orienting tiles along the curved roof slope.
inline Vec3 curvedRoofNormal(float a, float b, float half, float span, float crest,
                             float curvature, float upturn, float s, bool rot) {
    const float eps = 0.02f;
    float h0 = curvedRoofHeight(a, b, half, span, crest, curvature, upturn);
    float ha = curvedRoofHeight(a + eps, b, half, span, crest, curvature, upturn);
    float hb = curvedRoofHeight(a, b + eps, half, span, crest, curvature, upturn);
    Vec3 da = rot ? Vec3(0.0f, ha - h0, eps) : Vec3(eps, ha - h0, 0.0f);
    Vec3 db = rot ? Vec3(s * eps, hb - h0, 0.0f) : Vec3(0.0f, hb - h0, s * eps);
    Vec3 n = unit(cross(db, da));
    if (n.y < 0.0f) n = n * -1.0f;
    return n;
}

// Solid under-roof soffit, closed eave fascia (thickness = 0.14m), rafters and purlins.
template<typename PointFn>
void buildRoofThicknessAndFraming(Mesh& frame, PointFn point, float length, float span,
                                  float crest, float curvature, float upturn,
                                  float s, bool rot) {
    const float half = length * 0.5f;
    const float kRoofThick = 0.14f;
    const int segA = 12;
    const int segB = 6;

    // Under-deck soffit grid following the curved roof surface.
    for (int i = 0; i < segA; ++i) {
        float a0 = -half + length * i / segA;
        float a1 = -half + length * (i + 1) / segA;
        for (int j = 0; j < segB; ++j) {
            float b0 = span * j / segB;
            float b1 = span * (j + 1) / segB;
            std::vector<Vec3> pts = {
                point(a0, s * b0, curvedRoofHeight(a0, b0, half, span, crest, curvature, upturn) - kRoofThick),
                point(a1, s * b0, curvedRoofHeight(a1, b0, half, span, crest, curvature, upturn) - kRoofThick),
                point(a1, s * b1, curvedRoofHeight(a1, b1, half, span, crest, curvature, upturn) - kRoofThick),
                point(a0, s * b1, curvedRoofHeight(a0, b1, half, span, crest, curvature, upturn) - kRoofThick)
            };
            if ((s == 1.0f && !rot) || (s == -1.0f && rot)) {
                std::reverse(pts.begin(), pts.end());
            }
            frame.face(pts, C_WOOD_DARK);
        }

        // Closed eave fascia along b = span so the roof edge has visible thickness.
        float h0 = curvedRoofHeight(a0, span, half, span, crest, curvature, upturn);
        float h1 = curvedRoofHeight(a1, span, half, span, crest, curvature, upturn);
        std::vector<Vec3> fascia = {
            point(a0, s * span, h0 - kRoofThick),
            point(a1, s * span, h1 - kRoofThick),
            point(a1, s * span, h1 + 0.015f),
            point(a0, s * span, h0 + 0.015f)
        };
        if ((s == -1.0f && !rot) || (s == 1.0f && rot)) {
            std::reverse(fascia.begin(), fascia.end());
        }
        frame.face(fascia, C_WOOD_OLD);
    }

    // Closed gable-end fascia at a = +-half.
    for (float endSign : {-1.0f, 1.0f}) {
        float aEnd = endSign * half;
        for (int j = 0; j < segB; ++j) {
            float b0 = span * j / segB;
            float b1 = span * (j + 1) / segB;
            float h0 = curvedRoofHeight(aEnd, b0, half, span, crest, curvature, upturn);
            float h1 = curvedRoofHeight(aEnd, b1, half, span, crest, curvature, upturn);
            std::vector<Vec3> barge = {
                point(aEnd, s * b0, h0 - kRoofThick),
                point(aEnd, s * b1, h1 - kRoofThick),
                point(aEnd, s * b1, h1 + 0.015f),
                point(aEnd, s * b0, h0 + 0.015f)
            };
            if (((endSign * s) < 0.0f && !rot) || ((endSign * s) > 0.0f && rot)) {
                std::reverse(barge.begin(), barge.end());
            }
            frame.face(barge, C_WOOD_OLD);
        }
    }

    // Curved eave purlin and rafters aligned under the soffit.
    for (int i = 0; i < segA; ++i) {
        float a0 = -half + length * i / segA;
        float a1 = -half + length * (i + 1) / segA;
        frame.rod(point(a0, s * span, curvedRoofHeight(a0, span, half, span, crest, curvature, upturn) - kRoofThick - 0.02f),
                  point(a1, s * span, curvedRoofHeight(a1, span, half, span, crest, curvature, upturn) - kRoofThick - 0.02f),
                  0.065f, C_WOOD_OLD, 4);
    }
    int rafterCount = std::max(4, static_cast<int>(std::round(length / 0.34f)));
    for (int i = 0; i <= rafterCount; ++i) {
        float a = -half + length * i / rafterCount;
        frame.rod(point(a, 0.0f, curvedRoofHeight(a, 0.0f, half, span, crest, curvature, upturn) - kRoofThick - 0.03f),
                  point(a, s * span, curvedRoofHeight(a, span, half, span, crest, curvature, upturn) - kRoofThick - 0.02f),
                  0.045f, C_WOOD_OLD, 6);
    }
}

// Yin-yang tiles oriented along the curved roof normal with deterministic per-tile jitter.
template<typename PointFn>
void buildCurvedTiles(Mesh& tiles, PointFn point, float length, float span, float crest,
                      float curvature, float upturn, float s, bool rot,
                      float old_tile_ratio, uint32_t baySeed) {
    const float half = length * 0.5f;
    const int rows = std::max(4, static_cast<int>(std::round(length / 0.166f)));
    const float pitch = length / rows;
    const int courses = 10;

    for (int i = 0; i < rows; ++i) {
        float a = -half + (i + 0.5f) * pitch;
        for (int j = 0; j < courses; ++j) {
            float b0 = span * j / courses;
            float b1 = span * (j + 1) / courses + 0.018f;
            uint32_t cellId = baySeed * 10007u + static_cast<uint32_t>(i) * 97u +
                              static_cast<uint32_t>(j) * 13u + (s > 0.0f ? 1u : 2u);
            float hRand = static_cast<float>(hashBlockId(cellId) & 0xffffu) / 65535.0f;
            float mRand = static_cast<float>(hashBlockId(cellId ^ 0x5a5a5a5au) & 0xffffu) / 65535.0f;

            bool is_old = hRand < old_tile_ratio;
            Color tile_base = is_old ? (mRand < 0.28f ? C_TILE_MOSS : C_TILE_OLD) : C_TILE_NEW;
            Color tile_col = blockJitter(tile_base, cellId);

            for (bool cap : {false, true}) {
                uint32_t tileId = cellId * 3u + (cap ? 1u : 0u);
                float jHeight = (static_cast<float>(hashBlockId(tileId) & 0xffu) / 255.0f - 0.5f) * 0.008f;
                float jTilt = (static_cast<float>((hashBlockId(tileId) >> 8) & 0xffu) / 255.0f - 0.5f) * 0.024f;

                float mid = a + (cap ? pitch * 0.5f : 0.0f);
                float radius = pitch * (cap ? 0.23f : 0.52f);
                float lift = (cap ? 0.038f : 0.022f) + jHeight;

                std::vector<std::vector<Vec3>> stations;
                for (const auto& step_info : {std::make_pair(b0, 0.014f + jTilt * 0.15f),
                                              std::make_pair(b1, 0.0f)}) {
                    float b = step_info.first;
                    float step = step_info.second;
                    Vec3 nSurf = curvedRoofNormal(mid, b, half, span, crest, curvature, upturn, s, rot);
                    std::vector<Vec3> ring;
                    ring.reserve(5);
                    for (int k = 0; k < 5; ++k) {
                        float ang = kPi * k / 4.0f;
                        float ax = mid - radius * std::cos(ang);
                        float rise = radius * std::sin(ang) * (cap ? 1.0f : -0.41f);
                        Vec3 basePt = point(ax, s * b, curvedRoofHeight(ax, b, half, span, crest, curvature, upturn));
                        ring.push_back(basePt + nSurf * (lift + rise + step));
                    }
                    stations.push_back(std::move(ring));
                }

                for (int k = 0; k < 4; ++k) {
                    std::vector<Vec3> pts = {stations[0][k], stations[0][k + 1], stations[1][k + 1], stations[1][k]};
                    if ((s == 1.0f && !rot) || (s == -1.0f && rot)) {
                        std::reverse(pts.begin(), pts.end());
                    }
                    tiles.face(pts, cap ? tint(tile_col, 1.09f) : tile_col);
                }
                const auto& lip = stations[1];
                const float lipDrop = (j == courses - 1) ? 0.042f : 0.026f;
                for (int k = 0; k < 4; ++k) {
                    Vec3 p = lip[k], q = lip[k + 1];
                    tiles.face({p, q, {q.x, q.y - lipDrop, q.z}, {p.x, p.y - lipDrop, p.z}},
                               tint(tile_col, 0.80f));
                }

                // Small ceramic eave medallion at the tip of each cap tile (matches reference photo).
                if (cap && j == courses - 1) {
                    Vec3 tipCenter = (lip[1] + lip[3]) * 0.5f;
                    tipCenter.y -= 0.016f;
                    Vec3 outDir = rot ? Vec3(s, 0.0f, 0.0f) : Vec3(0.0f, 0.0f, s);
                    Vec3 rightDir = rot ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(1.0f, 0.0f, 0.0f);
                    Vec3 upDir(0.0f, 1.0f, 0.0f);
                    auto emitDisc = [&](float r, float offset, const Color& c) {
                        std::vector<Vec3> dpts;
                        dpts.reserve(8);
                        for (int m = 0; m < 8; ++m) {
                            float ang = kTau * m / 8.0f;
                            dpts.push_back(tipCenter + outDir * offset +
                                           rightDir * (r * std::cos(ang)) +
                                           upDir * (r * std::sin(ang)));
                        }
                        if ((s == -1.0f && !rot) || (s == 1.0f && rot)) {
                            std::reverse(dpts.begin(), dpts.end());
                        }
                        tiles.face(dpts, c);
                    };
                    emitDisc(0.036f, 0.004f, Color(172, 165, 148));
                    emitDisc(0.024f, 0.007f, C_COBALT);
                    emitDisc(0.011f, 0.009f, C_PORCELAIN);
                }
            }
        }
    }
}

// Weathered mortar ridge crest with pierced lattice frieze, end finials, and compact Bezier clouds.
template<typename PointFn, typename CrownFn>
void buildBezierCrest(Mesh& glaze, PointFn point, float half, CrownFn crown, bool central, bool rot) {
    const Color kMortarBase(152, 144, 128);
    const Color kMortarLight(174, 166, 148);
    const Color kMortarDark(98, 92, 82);
    const Color kLatticeClay(118, 76, 58);

    const int ridgeSegs = 28;
    const float ridgeH = central ? 0.28f : 0.23f;

    // Horizontal mortar base beam, upper coping, and recessed dark backing.
    for (int i = 0; i < ridgeSegs; ++i) {
        float a0 = -half + 2.0f * half * i / ridgeSegs;
        float a1 = -half + 2.0f * half * (i + 1) / ridgeSegs;
        Color segCol = blockJitter(kMortarBase, static_cast<uint32_t>(i + 17));
        Color topCol = blockJitter(kMortarLight, static_cast<uint32_t>(i + 91));

        glaze.rod(point(a0, 0.0f, crown(a0)), point(a1, 0.0f, crown(a1)), 0.095f, segCol, 8);
        glaze.rod(point(a0, 0.0f, crown(a0) + ridgeH), point(a1, 0.0f, crown(a1) + ridgeH), 0.048f, topCol, 8);
        for (float depth : {-0.034f, 0.034f}) {
            std::vector<Vec3> back = {
                point(a0, depth, crown(a0) + 0.03f),
                point(a1, depth, crown(a1) + 0.03f),
                point(a1, depth, crown(a1) + ridgeH - 0.02f),
                point(a0, depth, crown(a0) + ridgeH - 0.02f)
            };
            if ((depth < 0.0f && !rot) || (depth > 0.0f && rot)) {
                std::reverse(back.begin(), back.end());
            }
            glaze.face(back, kMortarDark);
        }
    }

    // Pierced circular/cross lattice frieze inside the crest frame (matches photo 2).
    const int latticeCount = std::max(8, static_cast<int>(std::round((half * 2.0f - 0.36f) / 0.14f)));
    const float latSpan = half * 2.0f - 0.36f;
    for (int i = 0; i < latticeCount; ++i) {
        float a = -latSpan * 0.5f + latSpan * (i + 0.5f) / latticeCount;
        float yMid = crown(a) + ridgeH * 0.50f;
        float rLat = ridgeH * 0.34f;
        Color cLat = blockJitter(kLatticeClay, static_cast<uint32_t>(i + 301));
        for (float depth : {-0.042f, 0.042f}) {
            glaze.rod(point(a - rLat, depth, yMid - rLat * 0.7f),
                      point(a + rLat, depth, yMid + rLat * 0.7f), 0.015f, cLat, 4);
            glaze.rod(point(a - rLat, depth, yMid + rLat * 0.7f),
                      point(a + rLat, depth, yMid - rLat * 0.7f), 0.015f, cLat, 4);
        }
    }

    // End square pilasters with small blue-and-white porcelain discs + central dividers.
    for (float x : {-half + 0.07f, half - 0.07f}) {
        float yBase = crown(x);
        glaze.rod(point(x, 0.0f, yBase - 0.02f), point(x, 0.0f, yBase + ridgeH + 0.16f), 0.075f, kMortarBase, 4);
        for (float side : {-1.0f, 1.0f}) {
            glaze.rod(point(x, side * 0.07f, yBase + ridgeH * 0.6f),
                      point(x, side * 0.085f, yBase + ridgeH * 0.6f), 0.055f, C_PORCELAIN, 12);
            glaze.rod(point(x, side * 0.075f, yBase + ridgeH * 0.6f),
                      point(x, side * 0.092f, yBase + ridgeH * 0.6f), 0.034f, C_COBALT, 12);
        }
    }
    for (float x : {-half * 0.52f, half * 0.52f}) {
        glaze.rod(point(x, 0.0f, crown(x)), point(x, 0.0f, crown(x) + ridgeH + 0.03f), 0.044f, kMortarLight, 6);
    }

    // Helper: extrude a weathered mortar cubic Bezier scroll.
    auto emitMortarBezier = [&](const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3,
                                float radius, const Color& col, int segs = 10) {
        std::vector<Vec3> pts;
        pts.reserve(segs + 1);
        for (int k = 0; k <= segs; ++k) {
            pts.push_back(cubicBezier(p0, p1, p2, p3, static_cast<float>(k) / segs));
        }
        glaze.path(pts, radius, col, 6);
    };

    // End upturned scroll finials (dau kim) curving inward at both ends of the ridge.
    for (float endSign : {-1.0f, 1.0f}) {
        float xEnd = endSign * (half - 0.09f);
        float y0 = crown(xEnd) + ridgeH + 0.02f;
        emitMortarBezier(
            point(xEnd, 0.0f, y0),
            point(xEnd + endSign * 0.10f, 0.0f, y0 + 0.28f),
            point(xEnd - endSign * 0.16f, 0.0f, y0 + 0.34f),
            point(xEnd - endSign * 0.24f, 0.0f, y0 + 0.16f),
            0.042f, kMortarLight, 10);
        emitMortarBezier(
            point(xEnd - endSign * 0.18f, 0.0f, y0 + 0.02f),
            point(xEnd - endSign * 0.36f, 0.0f, y0 + 0.24f),
            point(xEnd - endSign * 0.54f, 0.0f, y0 + 0.20f),
            point(xEnd - endSign * 0.62f, 0.0f, y0 + 0.06f),
            0.034f, kMortarBase, 8);
    }

    // Central medallion + symmetric Bezier cloud cluster (compact, weathered mortar).
    const float yCenter = crown(0.0f) + ridgeH + 0.04f;
    const float cScale = central ? 1.15f : 0.92f;
    for (const auto& item : {std::make_pair(0.115f * cScale, kMortarBase),
                             std::make_pair(0.088f * cScale, C_PORCELAIN),
                             std::make_pair(0.058f * cScale, C_COBALT),
                             std::make_pair(0.026f * cScale, C_PORCELAIN)}) {
        float r = item.first;
        float d = 0.135f - r * 0.6f;
        glaze.rod(point(0.0f, -d, yCenter + 0.13f * cScale),
                  point(0.0f, d, yCenter + 0.13f * cScale), r, item.second, 14);
    }
    for (float side : {-1.0f, 1.0f}) {
        emitMortarBezier(
            point(side * 0.08f * cScale, 0.0f, yCenter + 0.03f),
            point(side * 0.22f * cScale, 0.0f, yCenter + 0.26f * cScale),
            point(side * 0.44f * cScale, 0.0f, yCenter + 0.24f * cScale),
            point(side * 0.54f * cScale, 0.0f, yCenter + 0.11f * cScale),
            0.036f * cScale, kMortarLight, 9);
        emitMortarBezier(
            point(side * 0.05f * cScale, 0.0f, yCenter + 0.16f * cScale),
            point(side * 0.12f * cScale, 0.0f, yCenter + 0.30f * cScale),
            point(side * 0.26f * cScale, 0.0f, yCenter + 0.28f * cScale),
            point(side * 0.30f * cScale, 0.0f, yCenter + 0.16f * cScale),
            0.028f * cScale, kMortarBase, 8);
    }
}

// Phase 5 entry point: curved roof surface with thickness, yin-yang tiles, and Bezier crest.
inline void curvedRoof(Mesh& tiles, Mesh& glaze, Mesh& frame,
                       float cx, float cz, float width, float length, float crest,
                       float curvature, float upturn, bool rot, bool central,
                       float old_tile_ratio, uint32_t baySeed) {
    const float span = width * 0.5f;
    const float half = length * 0.5f;
    auto point = [&](float a, float b, float y) -> Vec3 {
        return rot ? Vec3(cx + b, y, cz + a) : Vec3(cx + a, y, cz + b);
    };

    for (float s : {-1.0f, 1.0f}) {
        buildRoofThicknessAndFraming(frame, point, length, span, crest, curvature, upturn, s, rot);
        buildCurvedTiles(tiles, point, length, span, crest, curvature, upturn, s, rot, old_tile_ratio, baySeed);
    }

    auto crown = [&](float a) -> float {
        float u = std::clamp(std::abs(a) / std::max(half, 1e-4f), 0.0f, 1.0f);
        return curvedRoofHeight(a, 0.0f, half, span, crest, curvature, upturn) +
               0.11f + 0.26f * upturn * std::pow(u, 4.0f);
    };
    buildBezierCrest(glaze, point, half, crown, central, rot);
}

// Two stone support pillars under the cantilevered back shrine (H08_Shrine)
// extending from the riverbed (-0.98m) up to the lifted shrine floor (1.17m + deckLift).
inline void buildShrineSupportPillars(Mesh& piers, float deckLift) {
    const float yBottom = -0.98f;
    const float yTop = 1.17f + deckLift + 0.03f; // 3cm embed into shrine floor
    const float yWater = -0.23f;

    auto pillarColor = [&](float y, uint32_t id) -> Color {
        float t = std::clamp((y - yWater) / 0.85f, 0.0f, 1.0f);
        Color base(
            static_cast<int>(C_STONE_WET.r + (C_STONE_DRY.r - C_STONE_WET.r) * t),
            static_cast<int>(C_STONE_WET.g + (C_STONE_DRY.g - C_STONE_WET.g) * t),
            static_cast<int>(C_STONE_WET.b + (C_STONE_DRY.b - C_STONE_WET.b) * t)
        );
        return blockJitter(base, id);
    };

    const float zPillar = -5.45f;
    for (int pIdx = 0; pIdx < 2; ++pIdx) {
        float xPillar = (pIdx == 0 ? -1.0f : 1.0f) * 1.72f;
        uint32_t seedBase = 8000u + static_cast<uint32_t>(pIdx) * 500u;

        // Core shaft + flared submerged stone footing.
        piers.box({xPillar, (yBottom + yTop) * 0.5f, zPillar},
                  {0.54f, yTop - yBottom, 0.54f}, C_STONE_WET);
        piers.box({xPillar, (yBottom + 0.05f) * 0.5f, zPillar},
                  {0.72f, 0.05f - yBottom, 0.72f}, pillarColor(-0.15f, seedBase + 1u));
        piers.box({xPillar, 0.18f, zPillar},
                  {0.64f, 0.28f, 0.64f}, pillarColor(0.18f, seedBase + 2u));

        // Stone courses up to the capital.
        const float courseH = 0.26f;
        int courses = static_cast<int>(std::floor((yTop - 0.14f - 0.30f) / courseH));
        for (int c = 0; c < courses; ++c) {
            float yc = 0.32f + (c + 0.5f) * courseH;
            float w = 0.58f + ((c % 2 == 0) ? 0.02f : -0.01f);
            piers.box({xPillar, yc, zPillar}, {w, courseH - 0.018f, w},
                      pillarColor(yc, seedBase + 10u + static_cast<uint32_t>(c)));
        }

        // Stone capital / corbel right under the shrine floor.
        piers.box({xPillar, yTop - 0.09f, zPillar},
                  {0.68f, 0.16f, 0.68f}, pillarColor(yTop, seedBase + 99u));
    }
}

// ----------------------------------------------------------------------------
// Scene Builder
// ----------------------------------------------------------------------------
std::map<std::string, Mesh> build_scene(const std::string& statue_layout,
                                        float deck_arch_cm,
                                        float old_tile_ratio,
                                        float weathering,
                                        const fs::path& pgmPath,
                                        unsigned int seed = 1719,
                                        bool enable_curved_roof = true) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    auto randUniform = [&](float a, float b) -> float { return a + (b - a) * dist(rng); };
    auto randChoice = [&](int a, int b) -> int { return dist(rng) < 0.5f ? a : b; };
    auto varied = [&](const Color& c, float k = 0.08f) -> Color {
        return tint(c, randUniform(1.0f - k, 1.0f + k));
    };

    float arch_m = deck_arch_cm / 100.0f;
    std::map<std::string, Mesh> scene;

    auto floor_y = [&](float x) -> float {
        return 1.16f + arch_m * std::max(0.0f, 1.0f - std::pow(x / 9.0f, 2.0f));
    };

    auto cornice = [&](Mesh& mesh, float x, float y, float z, float w, float d, const Color& color) {
        for (const auto& item : {std::make_tuple(0.09f, 0.0f, 0.02f),
                                 std::make_tuple(0.07f, 0.075f, 0.10f),
                                 std::make_tuple(0.055f, 0.135f, 0.16f)}) {
            float h = std::get<0>(item);
            float off = std::get<1>(item);
            float extra = std::get<2>(item);
            mesh.box({x, y + off, z}, {w + extra, h, d + extra}, color);
        }
    };

    // -------------------------------------------------------------------------
    // H01_Masonry: solid stone base with five arched openings (giai doan 2).
    // Thuat toan: (1) dung mot loi dac kin (tru + tuong lung + mat vong) bang
    // cac tru va dai tu giac bam theo duong cung; (2) op tung vien da day 7 cm
    // noi ra 3.5 cm khoi loi, cach nhau 1.8 cm nen mach voa doc thanh khe lom
    // ma khong can phep tru khoi (boolean); (3) vong voa (voussoir) chia cung
    // thanh cac vien hinh thang xoay theo phap tuyen nen mach toa tia.
    // -------------------------------------------------------------------------
    Mesh& piers = scene["H01_Masonry"];

    const float kWaterY = -0.23f;       // mat nuoc ENV_Water, khong doi
    const float kDeckLift = 1.30f;      // mot hang so duy nhat nang ca ket cau tren san
    const float kStoneBottom = -0.98f;  // 0.75 m duoi mat nuoc: chan khong lo lung
    const float kStoneFace = 1.70f;     // nua be day mat da
    const float kShellOut = 0.040f;     // da noi ra khoi loi (tranh nhap nhay)
    const float kShellThk = 0.08f;
    const float kMortar = 0.024f;       // mach voa 2.4 cm (>= 1.5 cm theo yeu cau)
    const Color C_MORTAR(56, 52, 46);
    const Color C_TERRACOTTA(152, 74, 47);
    const Color C_STONE_BASE(150, 136, 108);

    auto deckFloor = [&](float x) { return floor_y(x) + kDeckLift; };
    auto stoneTopAt = [&](float x) { return deckFloor(x) - 0.16f; };

    struct ArchBay { float x0, x1, rise; };
    // 5 cua vong nam trong long lach (be rong lach +-6.08 m); hai dau la mo da
    // lien khoi an vao bo.
    const ArchBay archBays[5] = {
        {-6.00f, -5.20f, 0.22f},
        {-4.15f, -2.85f, 0.34f},
        {-1.80f,  1.30f, 0.78f},
        { 2.35f,  4.20f, 0.46f},
        { 5.20f,  5.95f, 0.20f},
    };
    const float archSpring = 1.22f;

    // Cung tron 3 diem: ban kinh R = (w^2/4 + r^2) / (2r), tam nam duoi mat vong.
    auto archRadius = [&](const ArchBay& a) {
        const float w = a.x1 - a.x0;
        return (w * w * 0.25f + a.rise * a.rise) / (2.0f * a.rise);
    };
    auto archCenterY = [&](const ArchBay& a) {
        return archSpring + a.rise - archRadius(a);
    };
    auto archY = [&](const ArchBay& a, float x) {
        const float dx = x - 0.5f * (a.x0 + a.x1);
        const float R = archRadius(a);
        const float inner = R * R - dx * dx;
        return archCenterY(a) + (inner > 0.0f ? std::sqrt(inner) : 0.0f);
    };
    auto mixColor = [](const Color& a, const Color& b, float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        auto mix = [&](uint8_t x, uint8_t y) {
            return static_cast<int>(std::round(x + (y - x) * t));
        };
        return Color(mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b));
    };

    // slab(): day mot da giac phang tu z0 den z1 -> khoi dac kin 6 mat.
    auto slab = [&](const std::vector<Vec3>& poly, float z0, float z1,
                    const Color& color) {
        std::vector<Vec3> front, back;
        for (const Vec3& p : poly) {
            front.push_back({p.x, p.y, z1});
            back.push_back({p.x, p.y, z0});
        }
        piers.face(front, color);
        std::vector<Vec3> backRev(back.rbegin(), back.rend());
        piers.face(backRev, color);
        for (size_t i = 0; i < poly.size(); ++i) {
            const size_t j = (i + 1) % poly.size();
            piers.face({back[i], back[j], front[j], front[i]}, color);
        }
    };

    // --- Tru va mo da: khoi dac lien tu day duoi nuoc toi gio chi -----------
    const std::vector<std::pair<float, float>> pierBays = {
        {-9.00f, -6.00f}, {-5.20f, -4.15f}, {-2.85f, -1.80f},
        { 1.30f,  2.35f}, { 4.20f,  5.20f}, { 5.95f,  9.00f},
    };
    for (const auto& bay : pierBays) {
        const float cx = 0.5f * (bay.first + bay.second);
        const float top = stoneTopAt(cx);
        const float halfDepth = std::abs(cx) > 5.0f ? 1.80f : kStoneFace;
        piers.box({cx, 0.5f * (kStoneBottom + top), 0.0f},
                  {bay.second - bay.first, top - kStoneBottom, 2.0f * halfDepth},
                  C_MORTAR);
    }

    // --- Tuong lung + mat vong: dai tu giac bam sat duong cung ----------------
    for (const ArchBay& a : archBays) {
        const int segs = std::max(10, static_cast<int>(std::round((a.x1 - a.x0) / 0.09f)));
        std::vector<Vec3> arc;
        arc.reserve(segs + 1);
        for (int i = 0; i <= segs; ++i) {
            const float x = a.x0 + (a.x1 - a.x0) * static_cast<float>(i) / segs;
            arc.push_back({x, archY(a, x), 0.0f});
        }
        const float cy = archCenterY(a), cx = 0.5f * (a.x0 + a.x1);
        for (int i = 0; i < segs; ++i) {
            const Vec3 p0 = arc[i], p1 = arc[i + 1];
            const float t0 = stoneTopAt(p0.x), t1 = stoneTopAt(p1.x);
            // Dai tu giac dac kin (co mat ben) -> khong ho rao vao long tuong.
            slab({Vec3(p0.x, p0.y, 0.0f), Vec3(p1.x, p1.y, 0.0f),
                  Vec3(p1.x, t1, 0.0f), Vec3(p0.x, t0, 0.0f)},
                 -kStoneFace, kStoneFace, C_MORTAR);
            // Mat duoi vong (soffit), lui vao 3 mm de khong trung mat voi
            // day cua dai tu giac, phap tuyen huong vao long vong.
            const Vec3 n0 = unit(Vec3(p0.x - cx, p0.y - cy, 0.0f)) * -1.0f;
            const Vec3 n1 = unit(Vec3(p1.x - cx, p1.y - cy, 0.0f)) * -1.0f;
            const Vec3 s0 = p0 + n0 * 0.003f;
            const Vec3 s1 = p1 + n1 * 0.003f;
            piers.face({{s0.x, s0.y, -kStoneFace}, {s1.x, s1.y, -kStoneFace},
                        {s1.x, s1.y, kStoneFace}, {s0.x, s0.y, kStoneFace}},
                       C_MORTAR, {n0, n1, n1, n0});
        }

        // --- Vong voa: vien hinh thang xoay theo phap tuyen cung -------------
        const int voussoirs = std::max(7, static_cast<int>(std::round((a.x1 - a.x0) / 0.22f)));
        for (int i = 0; i < voussoirs; ++i) {
            const float t0 = static_cast<float>(i) / voussoirs;
            const float t1 = static_cast<float>(i + 1) / voussoirs;
            const float jt = 0.055f / voussoirs;  // khe toa tia ~2.5 cm
            const float x0 = a.x0 + (a.x1 - a.x0) * std::min(1.0f, t0 + jt);
            const float x1 = a.x0 + (a.x1 - a.x0) * std::max(0.0f, t1 - jt);
            const Vec3 p0{x0, archY(a, x0), 0.0f};
            const Vec3 p1{x1, archY(a, x1), 0.0f};
            const Vec3 r0 = unit(Vec3(p0.x - cx, p0.y - cy, 0.0f));
            const Vec3 r1 = unit(Vec3(p1.x - cx, p1.y - cy, 0.0f));
            const float depth = 0.30f + randUniform(0.0f, 0.05f);
            // Mep trong cua vien voa lui ra 8 mm de khong trung mat voi mat
            // duoi vong (soffit) -> tranh nhap nhay (z-fighting).
            const float inset = 0.008f;
            const std::vector<Vec3> poly = {
                Vec3(p0.x + r0.x * inset, p0.y + r0.y * inset, 0.0f),
                Vec3(p1.x + r1.x * inset, p1.y + r1.y * inset, 0.0f),
                Vec3(p1.x + r1.x * depth, p1.y + r1.y * depth, 0.0f),
                Vec3(p0.x + r0.x * depth, p0.y + r0.y * depth, 0.0f)};
            const Color c = varied(Color(166, 152, 124), 0.13f);
            for (float sz : {-1.0f, 1.0f}) {
                const float za = sz * (kStoneFace + kShellOut - 0.004f);
                const float zb = sz * (kStoneFace + kShellOut - 0.004f + kShellThk);
                slab(poly, std::min(za, zb), std::max(za, zb), c);
            }
        }
    }

    // --- Op da: tung vien mot, so le mach, mach voa lom --------------------
    // Voi moi lop, tinh khoang x con dac (tru + vai vong) bang cach tru cac
    // cung vong khoi [x0,x1] theo nua day cung tai cao do dinh lop. Nho vay
    // mep da bam sat duong cung, khong co vien tho ra vao long vong.
    const float rowH = 0.26f;
    for (float sz : {-1.0f, 1.0f}) {
        int row = 0;
        for (float y0 = kStoneBottom + 0.05f; y0 < stoneTopAt(0.0f);
             y0 += rowH, ++row) {
            const float y1 = y0 + rowH - kMortar;
            const float ym = 0.5f * (y0 + y1);
            std::vector<std::pair<float, float>> blocked;
            for (const ArchBay& a : archBays) {
                const float cy = archCenterY(a);
                const float R = archRadius(a);
                const float cx = 0.5f * (a.x0 + a.x1);
                if (y1 <= cy) { blocked.push_back({a.x0, a.x1}); continue; }
                const float dh = y1 - cy;
                const float half = dh < R ? std::sqrt(R * R - dh * dh) : 0.0f;
                const float b0 = std::max(a.x0, cx - half);
                const float b1 = std::min(a.x1, cx + half);
                if (b1 > b0) blocked.push_back({b0, b1});
            }
            std::sort(blocked.begin(), blocked.end());
            std::vector<std::pair<float, float>> spans = {{-9.0f, 9.0f}};
            for (const auto& b : blocked) {
                std::vector<std::pair<float, float>> next;
                for (const auto& s : spans) {
                    if (b.second <= s.first || b.first >= s.second) {
                        next.push_back(s);
                        continue;
                    }
                    if (b.first > s.first) next.push_back({s.first, b.first - kMortar});
                    if (b.second < s.second) next.push_back({b.second + kMortar, s.second});
                }
                spans.swap(next);
            }
            for (const auto& span : spans) {
                float x = span.first;
                while (x < span.second - 0.10f) {
                    const float len = std::min(randUniform(0.34f, 0.58f),
                                               span.second - x);
                    const float x0 = x;
                    const float x1 = x + len;
                    const float xm = 0.5f * (x0 + x1);
                    if (len > 0.10f && ym < stoneTopAt(xm) - 0.02f) {
                        // Tung vien da nhan sac do rieng: hash tren (lop, x, mat)
                        // nen moi vien lech +-8 %, tai lap duoc giua cac lan build.
                        const uint32_t blockId =
                            static_cast<uint32_t>(row) * 8191u ^
                            static_cast<uint32_t>(
                                static_cast<int32_t>(std::lround(x0 * 100.0f)) * 131) ^
                            (sz > 0.0f ? 17u : 0u);
                        // Van rut mot so ngau nhien nhu ban cu de chieu dai
                        // vien (va do lech z) giu nguyen bo cuc Giai doan 2.
                        (void)randUniform(1.0f - 0.12f, 1.0f + 0.12f);
                        Color c = blockJitter(C_STONE_BASE, blockId);
                        const float hAboveWater = ym - kWaterY;
                        if (hAboveWater < 0.35f)
                            c = mixColor(c, C_STONE_WET,
                                         0.55f + 0.20f * randUniform(0.0f, 1.0f));
                        else if (hAboveWater < 0.95f)
                            c = mixColor(c, C_STONE_WET, 0.25f);
                        const float zc = sz * (kStoneFace + kShellOut - 0.005f +
                                               randUniform(0.0f, 0.006f) +
                                               kShellThk * 0.5f);
                        piers.box({0.5f * (x0 + x1), ym, zc},
                                  {x1 - x0, y1 - y0, kShellThk}, c);
                    }
                    x += len;
                }
            }
        }
    }

    // --- Gio chi 3 lop bam theo do vong cua san -----------------------------
    const float corniceLayers[3][3] = {
        {0.10f, -0.11f, 0.09f}, {0.08f, 0.00f, 0.16f}, {0.06f, 0.08f, 0.22f}};
    for (int i = 0; i < 18; ++i) {
        const float x0 = -9.0f + i, x1 = x0 + 1.0f;
        const float top = stoneTopAt(0.5f * (x0 + x1));
        for (const auto& layer : corniceLayers) {
            const float yb = top + layer[1];
            const Color c = varied(C_STONE_DRY, 0.03f);
            for (float sz : {-1.0f, 1.0f}) {
                const float za = sz * kStoneFace;
                const float zb = sz * (kStoneFace + layer[2]);
                slab({Vec3(x0, yb, 0.0f), Vec3(x1, yb, 0.0f),
                      Vec3(x1, yb + layer[0], 0.0f), Vec3(x0, yb + layer[0], 0.0f)},
                     std::min(za, zb), std::max(za, zb), c);
            }
        }
        // Mat tren gio chi (dong kin khoi loi).
        piers.face({{x0, top, 1.80f}, {x1, top, 1.80f},
                    {x1, top, -1.80f}, {x0, top, -1.80f}},
                   C_MORTAR, {Vec3(0, 1, 0), Vec3(0, 1, 0), Vec3(0, 1, 0), Vec3(0, 1, 0)});
    }

    // --- Dai gom do cham luoi duoi gio chi (gian giua) ----------------------
    {
        const float yb = stoneTopAt(0.0f) - 0.40f;
        const float zc = 1.70f + kShellOut + kShellThk + 0.02f;
        int cell = 0;
        for (float x = -2.80f; x < 2.30f; x += 0.155f, ++cell) {
            const Color c = (cell % 2 == 0) ? varied(C_TERRACOTTA, 0.05f)
                                            : tint(C_TERRACOTTA, 0.62f);
            for (float sz : {-1.0f, 1.0f}) {
                piers.box({x + 0.0775f, yb + 0.10f, sz * zc},
                          {0.135f, 0.20f, 0.04f}, c);
                piers.box({x + 0.0775f, yb + 0.30f, sz * zc},
                          {0.135f, 0.06f, 0.045f}, tint(C_TERRACOTTA, 1.05f));
            }
        }
    }

    // --- Mat san tuong hai ben (gia lap mat cat ngang cua san) -------------
    for (int i = 0; i < 95; ++i) {
        float x = -9.0f + (i + 0.5f) * 18.0f / 95.0f;
        float y = deckFloor(x);
        for (float side : {-1.0f, 1.0f}) {
            Color wall_color = varied(i % 4 == 0 ? C_WALL_GRAY : C_WALL_WHITE, 0.02f);
            piers.box({x, y - 0.25f, side * 1.46f}, {18.0f / 95.0f + 0.002f, 0.36f, 0.35f}, wall_color);
            piers.box({x, y + 0.04f, side * 1.46f}, {18.0f / 95.0f + 0.002f, 0.08f, 0.38f}, varied(C_STONE_DRY, 0.04f));
        }
    }

    // --- Bac thang hai dau, ha tu san moi xuong mat bo (1.15 m) --------------
    for (float s : {-1.0f, 1.0f}) {
        for (int st = 0; st < 8; ++st) {
            const float step_x = s * (9.02f + st * 0.30f);
            const float step_top = deckFloor(9.0f) - (st + 1) * 0.165f;
            piers.box({step_x, step_top - 0.09f, 0.0f}, {0.30f, 0.18f, 2.80f},
                      varied(C_STONE_DRY, 0.05f));
        }
    }

    // Bo buc tuong do roi o x=10.70, z=3.40 de mo thong loi di dau cau +X
    // va bo sung tuong ben cua 2 gian cong trong H05_Portals giong anh tham chieu.

    // -------------------------------------------------------------------------
    // H02_Deck: Arched timber deck planks & under-deck joists
    // -------------------------------------------------------------------------
    Mesh& deck = scene["H02_Deck"];
    int num_planks = 95;
    for (int i = 0; i < num_planks; ++i) {
        float x = -9.0f + (i + 0.5f) * 18.0f / num_planks;
        float y = floor_y(x);
        bool is_fresh = dist(rng) > (1.0f - weathering * 0.5f);
        Color c_plank = varied(is_fresh ? C_WOOD_NEW : C_WOOD_OLD, 0.06f);
        deck_plank(deck, x, y, 18.0f / num_planks - 0.004f, c_plank);
        if (i % 3 == 0) {
            deck.box({x, y - 0.16f, -1.0f}, {18.0f / num_planks * 3.1f, 0.14f, 0.18f}, C_WOOD_DARK);
            deck.box({x, y - 0.16f, 1.0f}, {18.0f / num_planks * 3.1f, 0.14f, 0.18f}, C_WOOD_DARK);
            deck.box({x, y - 0.18f, 0.0f}, {18.0f / num_planks * 3.1f, 0.16f, 0.22f}, C_WOOD_DARK);
        }
    }

    // -------------------------------------------------------------------------
    // H03_Timber: 7-bay timber frame, 8 bents, chamfered posts, rafters & trusses
    // -------------------------------------------------------------------------
    Mesh& timber = scene["H03_Timber"];
    float xs[8];
    for (int i = 0; i < 8; ++i) xs[i] = -9.0f + i * 18.0f / 7.0f;

    for (int i = 0; i < 8; ++i) {
        float x = xs[i];
        float y = floor_y(x);
        for (float sign : {-1.0f, 1.0f}) {
            float z = sign * 1.42f;
            bool col_fresh = ((i == 1 || i == 6) && sign < 0) || (i == 4 && sign > 0);
            Color col_color = col_fresh ? C_WOOD_NEW : C_WOOD_OLD;
            timber.box({x, y + 0.068f, z}, {0.32f, 0.14f, 0.32f}, C_STONE_DRY);
            timber.rod({x, y + 0.12f, z}, {x, y + 2.49f, z}, 0.114f, col_color, 12, 0.100f);
            const std::pair<float, float> brackets[3] = {{0.29f, 0.10f}, {0.44f, 0.09f}, {0.59f, 0.085f}};
            for (int j = 0; j < 3; ++j) {
                timber.box({x, y + 2.17f + j * 0.08f, z}, {brackets[j].first, brackets[j].second, 0.26f}, varied(C_WOOD_OLD, 0.05f));
            }
            for (float s : {-1.0f, 1.0f}) {
                timber.rod({x, y + 1.94f, z}, {x + s * 0.46f, y + 2.42f, z}, 0.063f, C_WOOD_OLD, 4);
            }
        }
        bool beam_fresh = (i % 3 == 1);
        timber.box({x, y + 2.48f, 0}, {0.17f, 0.17f, 3.48f}, beam_fresh ? C_WOOD_NEW : C_WOOD_OLD);
        if (i == 5 || i == 6) {
            for (float s : {-1.0f, 1.0f}) {
                timber.box({x, y + 2.48f, s * 1.78f}, {0.10f, 0.085f, 0.12f}, tint(C_WOOD_OLD, 1.15f));
                timber.box({x, y + 2.23f, s * 1.42f}, {0.28f, 0.11f, 0.33f}, C_WOOD_OLD);
                timber.rod({x - 0.078f, y + 2.23f, s * 1.42f}, {x + 0.15f, y + 2.23f, s * 1.42f}, 0.024f, C_WOOD_NEW, 12);
            }
        }
        if (i > 0 && i < 7) {
            for (float sign : {-1.0f, 1.0f}) {
                timber.rod({x, y + 2.49f, sign * 1.55f}, {x, y + 3.10f, 0}, 0.092f, C_WOOD_OLD, 4);
            }
        }
        if (i < 7) {
            float nx = xs[i + 1];
            float ny = floor_y(nx);
            for (float s : {-1.0f, 1.0f}) {
                float z = 1.44f * s;
                timber.rod({x, y + 2.38f, z}, {nx, ny + 2.38f, z}, 0.112f, C_WOOD_OLD, 4);
                if (i > 0 && i < 6) {
                    timber.rod({x, y + 2.85f, z * 0.5f}, {nx, ny + 2.85f, z * 0.5f}, 0.088f, C_WOOD_OLD, 4);
                }
            }
            if (i > 0 && i < 6) {
                timber.rod({x, y + 3.12f, 0}, {nx, ny + 3.12f, 0}, 0.095f, C_WOOD_OLD, 6);
            }
        }
    }

    // -------------------------------------------------------------------------
    // H04_Rails: Handrails & turned balusters
    // -------------------------------------------------------------------------
    Mesh& rail = scene["H04_Rails"];
    for (int i = 0; i < 7; ++i) {
        float x = xs[i];
        float y = floor_y(x);
        float nx = xs[i + 1];
        float ny = floor_y(nx);
        for (float s : {-1.0f, 1.0f}) {
            float z = 1.44f * s;
            if (s < 0 && -2.2f < x && x < 1.8f) continue;
            for (const auto& item : {std::make_pair(0.17f, 0.065f), std::make_pair(0.68f, 0.070f), std::make_pair(0.85f, 0.072f)}) {
                rail.rod({x, y + item.first, z}, {nx, ny + item.first, z}, item.second, varied(C_WOOD_OLD, 0.04f), 10);
            }
            for (int j = 1; j <= 12; ++j) {
                float xx = x + (nx - x) * j / 13.0f;
                float yy = floor_y(xx);
                rail.rod({xx, yy + 0.17f, z}, {xx, yy + 0.68f, z}, 0.034f, varied(C_WOOD_DARK, 0.08f), 6);
            }
        }
    }

    // -------------------------------------------------------------------------
    // H05_Portals: Portal pavilions, Buddha's hand & pomegranate reliefs, guardian animals
    // -------------------------------------------------------------------------
    Mesh& gate = scene["H05_Portals"];
    for (float s : {-1.0f, 1.0f}) {
        float x = s * 7.72f;
        for (float side : {-1.0f, 1.0f}) {
            float z = side * 1.50f;
            // GĐ 2: bo 4 tam tuong ho vo phang lo lung o day; tuong do nay
            // duoc dung lien khoi da trong H01_Masonry.
            // Tuong hoi voi do 2 ben gian cong dau cau: cao cham mep mai va dung o x=+-8.725 de khong de mat tru cong
            gate.box({s * 7.588f, 2.53f, side * 1.50f}, {2.275f, 2.66f, 0.20f}, C_LIME_RED);
            cornice(gate, s * 7.588f, 1.24f, side * 1.50f, 2.275f, 0.20f, tint(C_LIME_RED, 0.86f));
            gate.box({s * 7.588f, 3.84f, side * 1.55f}, {2.32f, 0.09f, 0.28f}, C_WALL_WHITE);
            // Hai tru cong mat truoc (chua loi di rong o giua, cao cham mep mai)
            gate.box({s * 8.92f, 2.495f, side * 1.13f}, {0.39f, 2.73f, 0.92f}, C_LIME_RED);
            cornice(gate, s * 8.92f, 1.24f, side * 1.13f, 0.39f, 0.92f, tint(C_LIME_RED, 0.86f));

            float stele_x = s * 7.95f;
            gate.box({stele_x, 2.15f, z - side * 0.12f}, {0.85f, 1.18f, 0.06f}, varied(C_STONE_DRY, 0.06f));
            gate.box({stele_x, 2.76f, z - side * 0.12f}, {0.90f, 0.14f, 0.08f}, tint(C_STONE_DRY, 1.08f));

            if (s > 0) {
                float fx = s * 9.16f;
                float fz = side * 1.13f;
                gate.rod({fx, 2.18f, fz}, {fx, 2.42f, fz}, 0.065f, C_GOLD, 8, 0.040f);
                for (float f_ang : {-0.35f, -0.15f, 0.0f, 0.15f, 0.35f}) {
                    gate.rod({fx, 2.38f, fz}, {fx, 2.56f + std::cos(f_ang) * 0.08f, fz + f_ang * 0.22f}, 0.022f, C_GOLD, 6, 0.010f);
                }
            } else {
                float fx = s * 9.16f;
                float fz = side * 1.13f;
                for (float p_off : {-0.09f, 0.09f}) {
                    gate.rod({fx, 2.32f, fz + p_off}, {fx, 2.46f, fz + p_off}, 0.075f, C_LIME_RED, 8, 0.055f);
                    gate.rod({fx, 2.46f, fz + p_off}, {fx, 2.53f, fz + p_off}, 0.025f, C_GOLD, 6, 0.040f);
                }
            }
        }
        gate.box({s * 8.92f, 3.77f, 0}, {0.46f, 0.18f, 3.26f}, tint(C_LIME_RED, 0.91f));

        float sx = s * 7.44f;
        float sy = floor_y(sx);
        for (float side : {-1.0f, 1.0f}) {
            float sz = side * 1.14f;
            gate.box({sx, sy + 0.12f, sz}, {0.34f, 0.24f, 0.34f}, C_STONE_DRY);
            gate.box({sx, sy + 0.25f, sz}, {0.37f, 0.04f, 0.37f}, tint(C_STONE_DRY, 1.08f));
            float inward = -s;
            float ibx = sx + inward * 0.16f;
            gate.rod({ibx, sy + 0.27f, sz}, {ibx, sy + 0.35f, sz}, 0.045f, Color(140, 125, 95), 8, 0.055f);

            bool is_monkey = (statue_layout == "west_monkey_east_dog") ? (s < 0) : (s > 0);
            if (is_monkey) {
                gate.box({sx, sy + 0.34f, sz}, {0.24f, 0.14f, 0.26f}, C_WOOD_DARK);
                gate.rod({sx, sy + 0.34f, sz}, {sx, sy + 0.60f, sz}, 0.105f, Color(85, 55, 40), 8, 0.088f);
                gate.rod({sx, sy + 0.60f, sz}, {sx, sy + 0.74f, sz}, 0.082f, Color(95, 60, 42), 8, 0.062f);
                gate.box({sx + inward * 0.08f, sy + 0.66f, sz}, {0.09f, 0.06f, 0.08f}, tint(Color(95, 60, 42), 0.9f));
                gate.rod({sx, sy + 0.70f, sz - 0.07f}, {sx, sy + 0.70f, sz + 0.07f}, 0.026f, C_WOOD_DARK, 6);
                gate.rod({sx + 0.03f, sy + 0.50f, sz - 0.08f}, {sx + inward * 0.08f, sy + 0.44f, sz}, 0.033f, C_WOOD_DARK, 6);
                gate.rod({sx + 0.03f, sy + 0.50f, sz + 0.08f}, {sx + inward * 0.08f, sy + 0.44f, sz}, 0.033f, C_WOOD_DARK, 6);
                gate.rod({sx + inward * 0.10f, sy + 0.41f, sz}, {sx + inward * 0.10f, sy + 0.48f, sz}, 0.038f, Color(198, 142, 68), 6, 0.012f);
            } else {
                gate.box({sx, sy + 0.34f, sz}, {0.26f, 0.15f, 0.26f}, C_WOOD_DARK);
                gate.rod({sx - inward * 0.02f, sy + 0.35f, sz}, {sx + inward * 0.04f, sy + 0.62f, sz}, 0.108f, Color(85, 55, 40), 8, 0.086f);
                for (float sgn : {-1.0f, 1.0f}) {
                    gate.rod({sx + inward * 0.08f, sy + 0.27f, sz + sgn * 0.06f},
                             {sx + inward * 0.06f, sy + 0.50f, sz + sgn * 0.06f}, 0.032f, C_WOOD_DARK, 6);
                }
                gate.rod({sx + inward * 0.04f, sy + 0.62f, sz}, {sx + inward * 0.08f, sy + 0.75f, sz}, 0.078f, Color(95, 60, 42), 8, 0.058f);
                gate.box({sx + inward * 0.14f, sy + 0.68f, sz}, {0.09f, 0.06f, 0.07f}, tint(Color(95, 60, 42), 0.88f));
                for (float sgn : {-1.0f, 1.0f}) {
                    gate.rod({sx + inward * 0.03f, sy + 0.74f, sz + sgn * 0.05f},
                             {sx + inward * 0.02f, sy + 0.82f, sz + sgn * 0.06f}, 0.022f, C_WOOD_DARK, 4, 0.008f);
                }
                gate.rod({sx - inward * 0.10f, sy + 0.30f, sz}, {sx - inward * 0.08f, sy + 0.48f, sz + 0.09f}, 0.025f, C_WOOD_DARK, 5, 0.012f);
            }
        }
    }

    // -------------------------------------------------------------------------
    // H06_RoofTiles & H07_Ceramics: True 3D yin-yang tiles and porcelain ridge crests
    // -------------------------------------------------------------------------
    Mesh& tiles = scene["H06_RoofTiles"];
    Mesh& glaze = scene["H07_Ceramics"];
    Mesh& frame = scene["H03_Timber"];

    auto emitTopFace = [](Mesh& m, std::vector<Vec3> pts, const Color& c) {
        if (pts.size() >= 3 && cross(pts[1] - pts[0], pts[2] - pts[0]).y < 0.0f) {
            std::reverse(pts.begin(), pts.end());
        }
        m.face(pts, c);
    };

    auto emitTilePair = [&](float uMid, float v0, float v1, float pitch,
                            const auto& mapPt, const auto& evalH) {
        bool is_old = dist(rng) < old_tile_ratio;
        Color tile_base = is_old ? (dist(rng) < 0.25f ? C_TILE_MOSS : C_TILE_OLD) : C_TILE_NEW;
        Color tile_col = varied(tile_base, 0.045f);
        for (bool cap : {false, true}) {
            float mid = uMid + (cap ? pitch * 0.5f : 0.0f);
            float radius = pitch * (cap ? 0.23f : 0.52f);
            float lift = cap ? 0.035f : 0.02f;
            std::vector<std::vector<Vec3>> stations;
            for (const auto& step_info : {std::make_pair(v0, 0.012f), std::make_pair(v1, 0.0f)}) {
                float v = step_info.first;
                float step = step_info.second;
                std::vector<Vec3> ring;
                for (int k = 0; k < 5; ++k) {
                    float ang = kPi * k / 4.0f;
                    float u = mid - radius * std::cos(ang);
                    float rise = radius * std::sin(ang) * (cap ? 1.0f : -0.41f);
                    ring.push_back(mapPt(u, v, evalH(u, v) + lift + rise + step));
                }
                stations.push_back(ring);
            }
            for (int k = 0; k < 4; ++k) {
                emitTopFace(tiles, {stations[0][k], stations[0][k + 1], stations[1][k + 1], stations[1][k]},
                            cap ? tint(tile_col, 1.09f) : tile_col);
            }
            const auto& lip = stations[1];
            for (int k = 0; k < 4; ++k) {
                Vec3 p = lip[k], q = lip[k + 1];
                tiles.face({p, q, {q.x, q.y - 0.023f, q.z}, {p.x, p.y - 0.023f, p.z}}, tint(tile_col, 0.82f));
            }
        }
    };

    auto build_roof = [&](float cx, float cz, float length, float span, float crest, bool rot = false, bool central = false) {
        auto point = [&](float a, float b, float y) -> Vec3 {
            return rot ? Vec3(cx + b, y, cz + a) : Vec3(cx + a, y, cz + b);
        };
        float half = length * 0.5f;
        auto height = [&](float a, float b) -> float {
            float t = std::abs(b) / span;
            return crest - 1.14f * (1.30f * t - 0.30f * t * t) + 0.115f * std::pow(std::abs(a) / half, 6.0f);
        };

        for (float s : {-1.0f, 1.0f}) {
            for (int i = 0; i < 6; ++i) {
                float a = -half + length * i / 6.0f;
                float aa = a + length / 6.0f;
                frame.face({point(a, 0, height(a, 0) - 0.09f),
                            point(aa, 0, height(aa, 0) - 0.09f),
                            point(aa, s * span, height(aa, span) - 0.09f),
                            point(a, s * span, height(a, span) - 0.09f)}, C_WOOD_DARK);
            }

            int rows = std::max(4, static_cast<int>(std::round(length / 0.166f)));
            float pitch = length / rows;
            int courses = 9;
            for (int i = 0; i < rows; ++i) {
                float a = -half + (i + 0.5f) * pitch;
                for (int j = 0; j < courses; ++j) {
                    float b0 = s * span * j / courses;
                    float b1 = s * (span * (j + 1) / courses + 0.016f);
                    emitTilePair(a, b0, b1, pitch, point, height);
                }
                if (i % 2 == 0) {
                    Vec3 pos = point(a, s * span, height(a, span) - 0.018f);
                    frame.rod(point(a, 0, height(a, 0) - 0.15f), pos, 0.047f, varied(C_WOOD_OLD), 8);
                }
            }

            for (int i = 0; i < 12; ++i) {
                float a = -half + length * i / 12.0f;
                float aa = a + length / 12.0f;
                frame.rod(point(a, s * span, height(a, span) - 0.096f),
                          point(aa, s * span, height(aa, span) - 0.096f), 0.068f, C_WOOD_OLD, 4);
            }
        }

        auto crown = [&](float a) -> float {
            return height(a, 0) + 0.11f + 0.22f * std::pow(std::abs(a) / half, 8.0f);
        };

        for (int i = 0; i < 30; ++i) {
            float a = -half + length * i / 30.0f;
            float aa = a + length / 30.0f;
            for (const auto& item : {std::make_tuple(0.0f, 0.115f, C_PORCELAIN),
                                     std::make_tuple(0.095f, 0.055f, C_COBALT),
                                     std::make_tuple(-0.075f, 0.04f, C_LIME_RED)}) {
                float h = std::get<0>(item), r = std::get<1>(item);
                Color c = std::get<2>(item);
                glaze.rod(point(a, 0, crown(a) + h), point(aa, 0, crown(aa) + h), r, c, 8);
            }
        }

        if (central) {
            central_crest(glaze, point, half, crown);
            return;
        }

        for (float anchor : {-half + 0.25f, 0.0f, half - 0.25f}) {
            float y = crown(anchor) + 0.13f;
            for (float side : {-1.0f, 1.0f}) {
                for (float scale : {1.0f, 0.66f}) {
                    std::vector<Vec3> pts;
                    for (int i = 0; i < 16; ++i) {
                        float t = i / 15.0f;
                        float a = anchor + side * scale * (0.03f + 0.51f * t);
                        float h = y + scale * (0.06f + 0.26f * std::sin(t * kPi * 1.35f) + 0.19f * t);
                        pts.push_back(point(a, 0, h));
                    }
                    glaze.path(pts, 0.045f * scale, C_PORCELAIN);
                    std::vector<Vec3> raisedPts;
                    for (const auto& pt : pts) raisedPts.push_back({pt.x, pt.y + 0.026f, pt.z});
                    glaze.path(raisedPts, 0.027f * scale, C_COBALT);
                }
                for (int j = 0; j < 3; ++j) {
                    float a = anchor + side * (0.07f + j * 0.13f);
                    glaze.rod(point(a, 0, y + 0.10f), point(a + side * 0.095f, 0, y + 0.32f - j * 0.055f),
                              0.046f, C_COBALT, 6, 0.009f);
                }
            }
            for (const auto& item : {std::make_pair(0.115f, C_PORCELAIN),
                                     std::make_pair(0.080f, C_COBALT),
                                     std::make_pair(0.043f, C_PORCELAIN)}) {
                float r = item.first;
                Color c = item.second;
                float depth = 0.16f - r;
                glaze.rod(point(anchor, depth, y + 0.20f), point(anchor, depth + 0.03f, y + 0.20f), r, c, 16);
            }
        }
    };

    // Mai 4 mai doc (tu dien) cong am duong + bo chay cheo goc cho 2 dau cau & phan sau mieu
    auto build_hipped_roof = [&](float cx, float cz, float spanA, float spanB,
                                 float ridgeHalfNeg, float ridgeHalfPos,
                                 float crest, float drop, bool rot = true) {
        auto point = [&](float a, float b, float y) -> Vec3 {
            return rot ? Vec3(cx + b, y, cz + a) : Vec3(cx + a, y, cz + b);
        };
        auto height = [&](float a, float b) -> float {
            float u = std::abs(b) / spanB;
            float v = 0.0f;
            if (a < -ridgeHalfNeg) {
                v = (-ridgeHalfNeg - a) / std::max(0.01f, spanA - ridgeHalfNeg);
            } else if (a > ridgeHalfPos) {
                v = (a - ridgeHalfPos) / std::max(0.01f, spanA - ridgeHalfPos);
            }
            float t = std::clamp(std::max(u, v), 0.0f, 1.0f);
            return crest - drop * (1.30f * t - 0.30f * t * t) + 0.06f * std::pow(std::abs(a) / spanA, 4.0f);
        };

        // 2 mai ben chinh (doc theo +-B) cat hinh thang theo duong bo chay
        for (float s : {-1.0f, 1.0f}) {
            for (int m = 0; m < 8; ++m) {
                float u0 = m / 8.0f, u1 = (m + 1) / 8.0f;
                float b0 = s * spanB * u0, b1 = s * spanB * u1;
                float aLo0 = -ridgeHalfNeg - (spanA - ridgeHalfNeg) * u0;
                float aHi0 =  ridgeHalfPos + (spanA - ridgeHalfPos) * u0;
                float aLo1 = -ridgeHalfNeg - (spanA - ridgeHalfNeg) * u1;
                float aHi1 =  ridgeHalfPos + (spanA - ridgeHalfPos) * u1;
                emitTopFace(frame, {point(aLo0, b0, height(aLo0, b0) - 0.09f),
                                    point(aHi0, b0, height(aHi0, b0) - 0.09f),
                                    point(aHi1, b1, height(aHi1, b1) - 0.09f),
                                    point(aLo1, b1, height(aLo1, b1) - 0.09f)}, C_WOOD_DARK);
            }

            int rows = std::max(4, static_cast<int>(std::round(2.0f * spanA / 0.166f)));
            float pitch = 2.0f * spanA / rows;
            int courses = 9;
            for (int j = 0; j < courses; ++j) {
                float uMid = (j + 0.5f) / courses;
                float aMin = -ridgeHalfNeg - (spanA - ridgeHalfNeg) * uMid;
                float aMax =  ridgeHalfPos + (spanA - ridgeHalfPos) * uMid;
                float b0 = s * spanB * j / courses;
                float b1 = s * (spanB * (j + 1) / courses + 0.016f);
                for (int i = 0; i < rows; ++i) {
                    float a = -spanA + (i + 0.5f) * pitch;
                    if (a >= aMin - 0.03f && a <= aMax + 0.03f) {
                        emitTilePair(a, b0, b1, pitch, point, height);
                    }
                }
            }
            for (int i = 0; i < 12; ++i) {
                float a = -spanA + 2.0f * spanA * i / 12.0f;
                float aa = a + 2.0f * spanA / 12.0f;
                frame.rod(point(a, s * spanB, height(a, spanB) - 0.096f),
                          point(aa, s * spanB, height(aa, spanB) - 0.096f), 0.068f, C_WOOD_OLD, 4);
            }
        }

        // 2 mai hoi tam giac (doc theo +-A) va bo chay cheo goc
        auto mapEndPt = [&](float u, float v, float y) -> Vec3 { return point(v, u, y); };
        auto evalEndH = [&](float u, float v) -> float { return height(v, u); };
        for (float e : {-1.0f, 1.0f}) {
            float rHalf = (e < 0.0f) ? ridgeHalfNeg : ridgeHalfPos;
            float hipLen = spanA - rHalf;
            if (hipLen < 0.05f) continue;

            for (int m = 0; m < 8; ++m) {
                float v0 = m / 8.0f, v1 = (m + 1) / 8.0f;
                float a0 = e * (rHalf + hipLen * v0), a1 = e * (rHalf + hipLen * v1);
                float b0 = spanB * v0, b1 = spanB * v1;
                emitTopFace(frame, {point(a0, -b0, height(a0, -b0) - 0.09f),
                                    point(a0,  b0, height(a0,  b0) - 0.09f),
                                    point(a1,  b1, height(a1,  b1) - 0.09f),
                                    point(a1, -b1, height(a1, -b1) - 0.09f)}, C_WOOD_DARK);
            }

            int cols = std::max(4, static_cast<int>(std::round(2.0f * spanB / 0.166f)));
            float pitchB = 2.0f * spanB / cols;
            int coursesEnd = std::max(4, static_cast<int>(std::round(hipLen / 0.21f)));
            for (int j = 0; j < coursesEnd; ++j) {
                float vMid = (j + 0.5f) / coursesEnd;
                float bLimit = spanB * vMid;
                float a0 = e * (rHalf + hipLen * j / coursesEnd);
                float a1 = e * (rHalf + hipLen * (j + 1) / coursesEnd + 0.016f);
                for (int i = 0; i < cols; ++i) {
                    float b = -spanB + (i + 0.5f) * pitchB;
                    if (std::abs(b) <= bLimit + 0.03f) {
                        emitTilePair(b, a0, a1, pitchB, mapEndPt, evalEndH);
                    }
                }
            }
            for (int i = 0; i < 10; ++i) {
                float b = -spanB + 2.0f * spanB * i / 10.0f;
                float bb = b + 2.0f * spanB / 10.0f;
                frame.rod(point(e * spanA, b, height(e * spanA, b) - 0.096f),
                          point(e * spanA, bb, height(e * spanA, bb) - 0.096f), 0.068f, C_WOOD_OLD, 4);
            }

            // Bo chay cheo tu 2 dau bo noc xuong 4 goc mai + dao mai venh nhe
            for (float sb : {-1.0f, 1.0f}) {
                const int segs = 10;
                for (int i = 0; i < segs; ++i) {
                    float t0 = i / static_cast<float>(segs), t1 = (i + 1) / static_cast<float>(segs);
                    float a0 = e * (rHalf + hipLen * t0), b0 = sb * spanB * t0;
                    float a1 = e * (rHalf + hipLen * t1), b1 = sb * spanB * t1;
                    float y0 = height(a0, b0) + 0.075f + 0.07f * std::pow(t0, 6.0f);
                    float y1 = height(a1, b1) + 0.075f + 0.07f * std::pow(t1, 6.0f);
                    glaze.rod(point(a0, b0, y0), point(a1, b1, y1), 0.068f, C_PORCELAIN, 8);
                    glaze.rod(point(a0, b0, y0 + 0.055f), point(a1, b1, y1 + 0.055f), 0.032f, C_COBALT, 6);
                }
                Vec3 tip = point(e * spanA, sb * spanB, height(e * spanA, sb * spanB) + 0.145f);
                glaze.rod(tip, point(e * (spanA + 0.10f), sb * (spanB + 0.10f), tip.y + 0.11f), 0.045f, C_PORCELAIN, 6, 0.015f);
            }
        }

        // Bo noc tren dinh
        float ridgeLen = ridgeHalfNeg + ridgeHalfPos;
        float maxHalf = std::max(0.5f, std::max(ridgeHalfNeg, ridgeHalfPos));
        auto crown = [&](float a) -> float {
            float edge = (a < 0.0f) ? (-a / maxHalf) : (a / maxHalf);
            return height(a, 0) + 0.095f + 0.14f * std::pow(std::min(1.0f, edge), 6.0f);
        };
        const int rSegs = std::max(12, static_cast<int>(std::round(ridgeLen / 0.14f)));
        for (int i = 0; i < rSegs; ++i) {
            float a = -ridgeHalfNeg + ridgeLen * i / rSegs;
            float aa = -ridgeHalfNeg + ridgeLen * (i + 1) / rSegs;
            for (const auto& item : {std::make_tuple(0.0f, 0.095f, C_PORCELAIN),
                                     std::make_tuple(0.080f, 0.046f, C_COBALT),
                                     std::make_tuple(-0.060f, 0.035f, C_LIME_RED)}) {
                float h = std::get<0>(item), r = std::get<1>(item);
                Color c = std::get<2>(item);
                glaze.rod(point(a, 0, crown(a) + h), point(aa, 0, crown(aa) + h), r, c, 8);
            }
        }
        // Hoa van nho o giua & 2 dau bo noc (gon va dung ty le anh that)
        float midAnchor = 0.5f * (ridgeHalfPos - ridgeHalfNeg);
        for (float anchor : {-ridgeHalfNeg + 0.12f, midAnchor, ridgeHalfPos - 0.12f}) {
            float y = crown(anchor) + 0.10f;
            for (float side : {-1.0f, 1.0f}) {
                std::vector<Vec3> pts;
                for (int i = 0; i < 12; ++i) {
                    float t = i / 11.0f;
                    float a = anchor + side * (0.02f + 0.30f * t);
                    float h = y + 0.04f + 0.15f * std::sin(t * kPi * 1.35f) + 0.11f * t;
                    pts.push_back(point(a, 0, h));
                }
                glaze.path(pts, 0.030f, C_PORCELAIN);
                std::vector<Vec3> raisedPts;
                for (const auto& pt : pts) raisedPts.push_back({pt.x, pt.y + 0.018f, pt.z});
                glaze.path(raisedPts, 0.018f, C_COBALT);
            }
            glaze.rod(point(anchor, 0.08f, y + 0.13f), point(anchor, 0.11f, y + 0.13f), 0.075f, C_PORCELAIN, 14);
            glaze.rod(point(anchor, 0.10f, y + 0.13f), point(anchor, 0.12f, y + 0.13f), 0.048f, C_COBALT, 14);
        }
    };

    if (enable_curved_roof) {
        // Phase 5: curved roof with thickness, normal-aligned tiles, and Bezier ridge crest.
        curvedRoof(tiles, glaze, frame, 0, 0, 4.32f, 4.6f, 5.26f, 0.42f, 0.18f, false, true, old_tile_ratio, 1u);
        uint32_t bayIdx = 2u;
        for (float side : {-1.0f, 1.0f}) {
            curvedRoof(tiles, glaze, frame, side * 4.43f, 0, 4.22f, 4.26f, 5.06f, 0.40f, 0.15f, false, false, old_tile_ratio, bayIdx++);
            curvedRoof(tiles, glaze, frame, side * 7.89f, 0, 3.06f, 4.65f, 4.86f, 0.36f, 0.14f, true, false, old_tile_ratio, bayIdx++);
        }
        curvedRoof(tiles, glaze, frame, 0, -3.91f, 4.76f, 5.48f, 5.32f, 0.40f, 0.15f, true, false, old_tile_ratio, bayIdx);
    } else {
        build_roof(0, 0, 4.6f, 2.16f, 5.24f, false, true);
        for (float side : {-1.0f, 1.0f}) {
            build_roof(side * 4.43f, 0, 4.26f, 2.11f, 5.05f);
            build_hipped_roof(side * 7.89f, 0, 2.11f, 1.56f, 1.05f, 1.05f, 4.92f, 1.01f, true);
        }
        build_hipped_roof(0, -3.91f, 2.74f, 2.38f, 1.55f, 2.74f, 5.30f, 1.14f, true);
    }

    // -------------------------------------------------------------------------
    // H08_Shrine: Bac De Tran Vu Shrine, screen & authentic shallow interior
    // -------------------------------------------------------------------------
    Mesh& wall = scene["H08_Shrine"];
    wall.box({0, 1.34f, -3.65f}, {4.25f, 0.34f, 4.75f}, C_WOOD_OLD);
    wall.box({0, 2.70f, -5.93f}, {4.22f, 2.62f, 0.16f}, C_LIME_RED);
    for (float s : {-1.0f, 1.0f}) {
        wall.box({s * 2.05f, 2.70f, -3.80f}, {0.14f, 2.62f, 4.44f}, C_LIME_RED);
        wall.box({s * 1.44f, 2.14f, -1.56f}, {1.18f, 1.29f, 0.10f}, C_WOOD_OLD);
        for (int i = 0; i < 8; ++i) {
            wall.box({s * (0.87f + i * 0.158f), 3.12f, -1.55f}, {0.038f, 0.71f, 0.065f}, varied(C_WOOD_OLD));
        }
        for (float y : {1.58f, 2.70f, 3.49f}) {
            wall.box({s * 1.48f, y, -1.54f}, {1.28f, 0.09f, 0.15f}, C_WOOD_DARK);
        }
        wall.box({s * 0.80f, 2.62f, -1.53f}, {0.14f, 2.20f, 0.17f}, C_WOOD_OLD);
    }
    wall.box({0, 3.51f, -1.54f}, {4.28f, 0.13f, 0.22f}, C_WOOD_OLD);
    wall.box({0, 3.29f, -1.41f}, {1.78f, 0.27f, 0.27f}, C_WOOD_OLD);
    wall.box({0, 3.42f, -1.40f}, {1.88f, 0.046f, 0.31f}, tint(C_WOOD_OLD, 1.08f));
    for (float s : {-1.0f, 1.0f}) {
        wall.box({s * 0.48f, 3.64f, -1.42f}, {0.085f, 0.42f, 0.19f}, C_WOOD_DARK);
    }

    wall.box({0, 1.95f, -4.50f}, {1.80f, 0.80f, 0.85f}, Color(145, 38, 30));
    wall.box({0, 2.37f, -4.50f}, {1.92f, 0.08f, 0.95f}, C_WOOD_DARK);
    for (float panel_x : {-0.55f, 0.0f, 0.55f}) {
        wall.box({panel_x, 1.98f, -4.065f}, {0.48f, 0.49f, 0.034f}, Color(110, 48, 33));
        wall.box({panel_x, 1.98f, -4.043f}, {0.42f, 0.42f, 0.018f}, Color(150, 66, 41));
    }
    wall.box({0, 2.28f, -4.052f}, {1.85f, 0.047f, 0.08f}, tint(C_GOLD, 0.77f));
    wall.rod({0, 2.42f, -4.35f}, {0, 2.62f, -4.35f}, 0.085f, Color(155, 138, 92), 10, 0.095f);
    for (float cs : {-0.55f, 0.55f}) {
        wall.rod({cs, 2.42f, -4.40f}, {cs, 2.70f, -4.40f}, 0.030f, Color(155, 138, 92), 6, 0.015f);
        wall.rod({cs, 2.70f, -4.40f}, {cs, 2.78f, -4.40f}, 0.018f, Color(245, 185, 75), 4, 0.005f);
    }

    float statue_y = 2.42f;
    wall.box({0, statue_y + 0.06f, -4.68f}, {0.42f, 0.12f, 0.35f}, C_STONE_DRY);
    wall.box({0, statue_y + 0.14f, -4.68f}, {0.28f, 0.08f, 0.28f}, Color(42, 42, 40));
    wall.rod({0, statue_y + 0.18f, -4.68f}, {0, statue_y + 0.45f, -4.68f}, 0.12f, Color(52, 48, 62), 8, 0.095f);
    wall.rod({0, statue_y + 0.45f, -4.68f}, {0, statue_y + 0.58f, -4.68f}, 0.065f, Color(175, 52, 42), 8, 0.045f);
    wall.box({0, statue_y + 0.59f, -4.68f}, {0.09f, 0.06f, 0.09f}, C_GOLD);
    wall.rod({0.14f, statue_y + 0.28f, -4.62f}, {0.14f, statue_y + 0.52f, -4.62f}, 0.014f, Color(180, 180, 185), 4);

    // -------------------------------------------------------------------------
    // H09_Plaque: Plaque (145 x 59 cm) "Lai Vien Kieu" (來遠橋) & Chau An Seal
    // -------------------------------------------------------------------------
    Mesh& board = scene["H09_Plaque"];
    float cy = 3.78f, pz = -1.30f;
    board.box({0, cy, pz}, {1.45f, 0.59f, 0.075f}, C_SEAL_RED);
    for (float side : {-1.0f, 1.0f}) {
        board.box({0, cy + side * 0.265f, pz + 0.043f}, {1.45f, 0.055f, 0.045f}, C_GOLD);
        board.box({side * 0.697f, cy, pz + 0.043f}, {0.055f, 0.51f, 0.045f}, C_GOLD);
        for (int j = 0; j < 38; ++j) {
            float bx = -0.66f + j * 1.32f / 37.0f;
            board.rod({bx, cy + side * 0.265f + 0.014f * std::sin(j * 0.7f), pz + 0.069f},
                      {bx + 0.024f, cy + side * 0.265f + 0.014f * std::sin((j + 1) * 0.7f), pz + 0.069f},
                      0.007f, C_GOLD, 5);
        }
    }
    plaque_letters(board, cy, pz, C_GOLD, pgmPath);

    for (float seal_y : {cy - 0.07f, cy - 0.155f}) {
        board.box({-0.55f, seal_y, pz + 0.042f}, {0.084f, 0.080f, 0.009f}, tint(C_GOLD, 0.83f));
        board.box({-0.55f, seal_y, pz + 0.047f}, {0.066f, 0.061f, 0.005f}, Color(143, 85, 48));
    }
    board.rod({0.572f, cy + 0.07f, pz + 0.042f}, {0.572f, cy + 0.07f, pz + 0.048f}, 0.029f, tint(C_GOLD, 0.82f), 20);

    // -------------------------------------------------------------------------
    // H10_DoorEyes: Authentic 4-chrysanthemum Yin-Yang Door Eyes (Đôi mắt cửa)
    // -------------------------------------------------------------------------
    Mesh& eyes = scene["H10_DoorEyes"];
    for (float s : {-1.0f, 1.0f}) {
        float ex = s * 0.56f;
        float yy = 3.28f;
        for (const auto& item : {std::make_tuple(0.126f, 0.045f, C_WOOD_OLD),
                                 std::make_tuple(0.110f, 0.073f, C_EYE_RED),
                                 std::make_tuple(0.082f, 0.092f, C_GOLD),
                                 std::make_tuple(0.064f, 0.103f, C_WOOD_DARK),
                                 std::make_tuple(0.034f, 0.115f, C_GOLD)}) {
            float r = std::get<0>(item), d = std::get<1>(item);
            Color c = std::get<2>(item);
            eyes.rod({ex, yy, pz + d - 0.023f}, {ex, yy, pz + d}, r, c, 20);
        }
        for (int j = 0; j < 4; ++j) {
            float a = j * kPi / 2.0f + kPi / 4.0f;
            eyes.rod({ex + 0.088f * std::cos(a), yy + 0.088f * std::sin(a), pz + 0.068f},
                     {ex + 0.088f * std::cos(a), yy + 0.088f * std::sin(a), pz + 0.088f}, 0.014f, C_GOLD, 8);
        }
    }

    // -------------------------------------------------------------------------
    // ENV: Quays, Old Town, Water & Foliage
    // -------------------------------------------------------------------------
    Mesh& bank = scene["ENV_Quays"];
    Mesh& town = scene["ENV_OldTown"];
    Mesh& water = scene["ENV_Water"];

    water.face({{-32, -0.23f, -48}, {-32, -0.23f, 48}, {32, -0.23f, 48}, {32, -0.23f, -48}}, Color(62, 108, 98));

    for (float s : {-1.0f, 1.0f}) {
        bank.box({s * 18, 0.37f, 0}, {23.8f, 1.56f, 84.0f}, Color(154, 146, 124));
        for (int j = 0; j < 4; ++j) {
            for (int k = 0; k < 70; ++k) {
                float zz = -42.0f + k * 1.22f + (j % 2) * 0.60f;
                const uint32_t faceId =
                    static_cast<uint32_t>(j) * 4099u ^
                    static_cast<uint32_t>(k) * 131u ^
                    (s > 0.0f ? 7u : 0u) ^ 0x51u;
                (void)randUniform(1.0f - 0.08f, 1.0f + 0.08f);
                bank.box({s * 6.08f, -0.2f + j * 0.37f, zz}, {0.16f, 0.362f, 1.215f},
                         blockJitter(C_STONE_DRY, faceId));
            }
        }
        for (int k = 0; k < 107; ++k) {
            float zz = -40.0f + k * 0.75f;
            const uint32_t slabId =
                static_cast<uint32_t>(k) * 257u ^ (s > 0.0f ? 3u : 0u) ^ 0x2b1u;
            (void)randUniform(1.0f - 0.08f, 1.0f + 0.08f);
            bank.box({s * 6.60f, 1.15f, zz}, {1.17f, 0.092f, 0.735f},
                     blockJitter(Color(181, 171, 150), slabId));
        }
    }

    // Bo cau thang duoi song (landing) vi anh tham chieu khong co cau thang nay.
    bank.box({0, 1.01f, 19.1f}, {15.4f, 0.31f, 5.6f}, Color(164, 157, 136));
    for (int k = 0; k < 22; ++k) {
        bank.box({-7.55f + 0.72f * k, 1.165f, 16.42f}, {0.707f, 0.09f, 0.30f}, varied(C_WALL_WHITE));
    }

    const Color facade_colors[4] = {
        Color(198, 163, 103), Color(183, 148, 97), Color(201, 181, 135), Color(169, 147, 106)
    };
    const Color C_HOUSE_YELLOW(226, 178, 58);

    // Mieu phu nho ben trai mieu chinh (-X/-Z, ngay sat goc kenh trong anh chup tu tren cao)
    {
        float ax = -7.6f, az = -4.2f, aw = 2.2f, ad = 2.2f, ah = 2.0f;
        town.box({ax, 1.15f + ah * 0.5f, az}, {aw, ah, ad}, Color(210, 198, 168));
        for (float s : {-1.0f, 1.0f}) {
            town.face({{ax - aw * 0.60f, 1.15f + ah, az + s * ad * 0.60f},
                       {ax + aw * 0.60f, 1.15f + ah, az + s * ad * 0.60f},
                       {ax + aw * 0.60f, 1.15f + ah + 0.75f, az},
                       {ax - aw * 0.60f, 1.15f + ah + 0.75f, az}}, Color(138, 89, 64));
        }
    }

    // Dau cau ben phai (+X): truc duong rong doc theo bo kenh (x = 6.5..14.5),
    // day nha pho nam phia dong con duong (x >= 15.0) quay mat ve phia kenh (turn=true, facing=-1).
    add_shophouse(town, 16.0f,  5.4f, -1.0f, 5.6f, 4.2f, C_HOUSE_YELLOW, true);
    add_shophouse(town, 16.5f, 11.4f, -1.0f, 5.6f, 4.8f, C_HOUSE_YELLOW, true);
    add_shophouse(town, 22.8f,  6.2f, -1.0f, 6.0f, 4.0f, facade_colors[0], true);

    add_shophouse(town, 16.2f,  -6.4f, -1.0f, 6.2f, 5.0f, C_HOUSE_YELLOW, true);
    add_shophouse(town, 16.2f, -12.6f, -1.0f, 5.6f, 4.0f, facade_colors[2], true);
    add_shophouse(town, 16.2f, -18.5f, -1.0f, 5.6f, 4.3f, facade_colors[1], true);
    add_shophouse(town, 22.8f,  -7.2f, -1.0f, 5.8f, 4.1f, facade_colors[3], true);

    // Dau cau ben trai (-X): con duong di thang ra tu dau cau (z = -2.4..+2.4),
    // hai day nha sat duong o ca hai phia (+Z va -Z) va sat bo kenh (|x| >= 7.1).
    add_shophouse(town, -10.5f,  3.6f, -1.0f, 6.4f, 4.6f, C_HOUSE_YELLOW, false);
    add_shophouse(town, -16.6f,  3.6f, -1.0f, 5.4f, 3.8f, facade_colors[0], false);
    add_shophouse(town, -22.2f,  3.6f, -1.0f, 5.4f, 4.2f, facade_colors[2], false);
    add_shophouse(town, -11.8f, 11.8f,  1.0f, 5.4f, 3.8f, facade_colors[1], true);

    add_shophouse(town, -13.5f,  -3.6f, 1.0f, 6.0f, 4.5f, facade_colors[2], false);
    add_shophouse(town, -19.4f,  -3.6f, 1.0f, 5.4f, 3.9f, facade_colors[0], false);
    add_shophouse(town, -13.5f, -14.2f, 1.0f, 6.0f, 4.8f, C_HOUSE_YELLOW, false);
    add_shophouse(town, -19.6f, -14.2f, 1.0f, 5.6f, 4.0f, facade_colors[3], false);
    add_shophouse(town, -13.8f, -21.0f, 1.0f, 5.6f, 4.1f, facade_colors[1], false);

    Mesh& trees = scene["ENV_Foliage"];
    auto add_tree = [&](float tx, float tz, float th, float canopyR) {
        if (std::abs(tx) < 7.2f) return; // Bao ve tuyet doi: khong bao gio moc cay duoi long kenh
        trees.rod({tx, 1.0f, tz}, {tx, th, tz}, 0.14f, C_WOOD_DARK, 7, 0.07f);
        for (int k = 0; k < 160; ++k) {
            float a = dist(rng) * kTau;
            float elev = randUniform(-1.0f, 1.0f);
            float radius = std::pow(dist(rng), 1.0f / 3.0f) * canopyR;
            float dx = radius * std::sqrt(std::max(0.0f, 1.0f - elev * elev)) * std::cos(a);
            float dz = radius * std::sqrt(std::max(0.0f, 1.0f - elev * elev)) * std::sin(a);
            float xx = tx + dx;
            float zz = tz + dz;
            float yy = th + elev * radius * 0.79f;
            float d = randUniform(0.12f, 0.43f);
            Color shade = varied(Color(76 + static_cast<int>(13 * elev), 104 + static_cast<int>(16 * elev), 68), 0.18f);
            trees.face({{xx - d, yy, zz}, {xx, yy + 0.18f, zz - d},
                        {xx + d, yy + 0.04f, zz}, {xx, yy - 0.10f, zz + d}}, shade);
        }
    };
    // Cay xanh phan bo chinh xac theo anh tham chieu, nam tren bo ke & via he (|x| >= 7.6)
    add_tree( 7.6f, -4.6f, 5.0f, 2.2f);   // cay lon sat goc phai mieu tho (+X/-Z)
    add_tree(12.6f, -4.8f, 5.0f, 2.1f);   // cay goc pho phia +X/-Z
    add_tree(13.6f,  4.6f, 4.8f, 2.1f);   // cay truoc nha vang +X/+Z
    add_tree(14.0f, 12.8f, 5.6f, 2.4f);   // cay lon goc duoi +X/+Z
    add_tree(-8.5f, 12.2f, 5.2f, 2.3f);   // cay lon bo trai tien canh (-X/+Z)
    for (float tz : {-9.5f, -15.5f, -21.5f}) {
        add_tree(-8.2f, tz, randUniform(3.8f, 4.4f), 1.4f);
    }
    for (float tz : {-12.0f, -18.5f, -24.5f}) {
        add_tree( 8.4f, tz, randUniform(4.0f, 4.6f), 1.5f);
    }

    // GĐ 2: chi dich theo truc y toan bo ket cau nam tren san, dung mot hang
    // so duy nhat. Hinh dang tung part khong doi, chi doi do cao.
    for (const char* node : {"H02_Deck", "H03_Timber", "H04_Rails",
                             "H05_Portals", "H06_RoofTiles", "H07_Ceramics",
                             "H08_Shrine", "H09_Plaque", "H10_DoorEyes"}) {
        Mesh& mesh = scene[node];
        for (size_t i = 1; i < mesh.pos.size(); i += 3) {
            mesh.pos[i] += kDeckLift;
        }
    }

    if (enable_curved_roof) {
        buildShrineSupportPillars(piers, kDeckLift);
    }

    return scene;
}

// ----------------------------------------------------------------------------
// Main
// ----------------------------------------------------------------------------
int main(int argc, char** argv) {
    std::string statue_layout = "west_monkey_east_dog";
    float deck_arch_cm = 34.0f;
    float old_tile_ratio = 0.30f;
    float weathering = 0.40f;
    bool enable_curved_roof = true;
    fs::path outPath;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--statue_layout" && i + 1 < argc) {
            statue_layout = argv[++i];
        } else if (arg == "--deck_arch_cm" && i + 1 < argc) {
            deck_arch_cm = std::stof(argv[++i]);
        } else if (arg == "--old_tile_ratio" && i + 1 < argc) {
            old_tile_ratio = std::stof(argv[++i]);
        } else if (arg == "--weathering" && i + 1 < argc) {
            weathering = std::stof(argv[++i]);
        } else if (arg == "--no-curved-roof") {
            enable_curved_roof = false;
        } else if (arg == "--output" && i + 1 < argc) {
            outPath = argv[++i];
        }
    }

    if (outPath.empty()) {
        outPath = "assets/maps/hoian/models/chua_cau.glb";
    }

    fs::path pgmPath = "assets/maps/hoian/textures/plaque-lettering.pgm";
    if (!fs::exists(pgmPath)) {
        pgmPath = "assets/maps/hoian/src/plaque-lettering.pgm";
    }

    std::cout << "Building Chua Cau 3D Model (C++ Procedural Builder):\n";
    std::cout << "  statue_layout:  " << statue_layout << "\n";
    std::cout << "  deck_arch_cm:   " << deck_arch_cm << " cm\n";
    std::cout << "  old_tile_ratio: " << old_tile_ratio << "\n";
    std::cout << "  weathering:     " << weathering << "\n";
    std::cout << "  curved_roof:    " << (enable_curved_roof ? "on" : "off") << "\n";
    std::cout << "  pgmPath:        " << pgmPath.string() << "\n";
    std::cout << "  output:         " << outPath.string() << "\n";

    try {
        auto scene = build_scene(statue_layout, deck_arch_cm, old_tile_ratio, weathering, pgmPath, 1719, enable_curved_roof);
        write_glb(scene, outPath);

        size_t triMonument = 0, triEnv = 0;
        int monumentCount = 0, envCount = 0;
        for (const auto& pair : scene) {
            size_t tris = pair.second.idx.size() / 3;
            if (!pair.first.empty() && pair.first[0] == 'H') {
                triMonument += tris;
                monumentCount++;
            } else {
                triEnv += tris;
                envCount++;
            }
        }
        std::cout << "Build complete:\n";
        for (const auto& pair : scene) {
            std::cout << "  " << pair.first << ": " << pair.second.idx.size() / 3
                      << " triangles\n";
        }
        std::cout << "  Monument parts: " << monumentCount << " nodes, " << triMonument << " triangles\n";
        std::cout << "  Environment:    " << envCount << " nodes, " << triEnv << " triangles\n";
        std::cout << "  Total:          " << scene.size() << " nodes, " << (triMonument + triEnv) << " triangles\n";
    } catch (const std::exception& e) {
        std::cerr << "Error building model: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
