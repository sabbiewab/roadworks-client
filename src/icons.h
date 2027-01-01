#pragma once

#include <windows.h>

#include <gl/GL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace icons {

using Shape = bool (*)(double, double);

inline bool knife(double x, double y)
{
    double dx = x - 32.0, dy = y - 32.0;
    double u = (dx - dy) * 0.70710678, v = (dx + dy) * 0.70710678;
    if (u >= -8.0 && u <= -4.5 && std::fabs(v) <= 10.5) return true;
    if (u < -8.0) {
        double t = std::clamp(u, -31.0, -8.0);
        return (u - t) * (u - t) + v * v <= 4.6 * 4.6;
    }
    if (u > 34.0) return false;
    double top = u <= 18.0 ? -5.5 : -5.5 + 11.0 * std::pow((u - 18.0) / 16.0, 1.7);
    if (v < top || v > 5.5) return false;
    return !(u >= 0.0 && u <= 17.0 && v >= -2.6 && v <= -1.0);
}

inline bool wheat(double x, double y)
{
    double dx = x - 32.0, dy = y - 32.0;
    double u = (dx - dy) * 0.70710678, v = (dx + dy) * 0.70710678;
    if (u >= -31.0 && u <= 22.0 && std::fabs(v) <= 1.5) return true;
    auto grain = [&](double cu, double cv, double angle, double ru, double rv) {
        double c = std::cos(angle), s = std::sin(angle);
        double a = (u - cu) * c + (v - cv) * s, b = -(u - cu) * s + (v - cv) * c;
        return (a / ru) * (a / ru) + (b / rv) * (b / rv) <= 1.0;
    };
    if (grain(27.0, 0.0, 0.0, 6.5, 3.3)) return true;
    for (int k = 0; k < 4; ++k)
        for (double side : {-1.0, 1.0})
            if (grain(-7.0 + k * 9.0, side * 6.6, side * 0.75, 6.0, 3.0)) return true;
    return false;
}

inline bool cone(double x, double y)
{
    if (y >= 51.0 && y <= 57.0 && x >= 9.0 && x <= 55.0) return true;
    if (y < 8.0 || y > 51.0) return false;
    if (std::fabs(x - 32.0) > 3.5 + (y - 8.0) / 43.0 * 13.5) return false;
    return !((y >= 21.0 && y <= 26.5) || (y >= 35.0 && y <= 40.5));
}

inline bool beer(double x, double y)
{
    double side = std::fabs(x - 32.0);
    if (y >= 3.0 && y <= 5.5) return x >= 29.0 && x <= 39.0;
    if (y >= 7.0 && y <= 10.0) return side <= 12.5;
    if (y < 11.5 || y > 61.0) return false;
    if (y < 17.0) return side <= 12.5 + (y - 11.5) * 0.8;
    if (y > 56.0) return side <= 16.9 - (y - 56.0) * 0.9;
    if (y >= 24.0 && y <= 26.5) return false;
    if (y >= 47.5 && y <= 50.0) return false;
    return side <= 16.9;
}

inline bool pack(double x, double y)
{
    double side = std::fabs(x - 32.0);
    if (y >= 4.0 && y <= 22.0 && side <= 19.0) return y <= 9.0 || side >= 14.0;
    if (y >= 41.5 && y <= 60.0) return side <= 29.0;
    if (y < 17.5 || y > 39.0) return false;
    double can = std::fabs(std::fmod(x - 3.0, 19.6667) - 9.3333);
    if (x < 3.0 || x > 61.0) return false;
    if (y < 20.5) return can <= 5.5;
    return can <= 8.3 && y >= 22.5;
}

inline bool meter(double x, double y)
{
    double side = std::fabs(x - 32.0);
    if (y >= 2.0 && y <= 13.0) return side <= 3.0;
    if (y >= 15.0 && y <= 40.0) return side <= 15.0 && !(side <= 10.5 && y >= 19.0 && y <= 30.0) && !(y >= 33.0 && y <= 37.0 && side >= 4.0 && side <= 9.5);
    return y > 40.0 && y <= 62.0 && side <= 8.5;
}

inline int cover(Shape shape, int px, int py, int w, int h)
{
    int hit = 0;
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
            if (shape((px + (i + 0.5) / 4.0) * 64.0 / w, 64.0 - (py + (j + 0.5) / 4.0) * 64.0 / h)) ++hit;
    return hit * 255 / 16;
}

struct Rgba {
    uint8_t r = 0, g = 0, b = 0, a = 0;
};

inline void colour565(uint16_t c, int* rgb)
{
    rgb[0] = (c >> 11) * 255 / 31;
    rgb[1] = ((c >> 5) & 63) * 255 / 63;
    rgb[2] = (c & 31) * 255 / 31;
}

inline void alpha_levels(int a0, int a1, int* out)
{
    out[0] = a0, out[1] = a1;
    if (a0 > a1) {
        for (int i = 1; i < 7; ++i) out[i + 1] = ((7 - i) * a0 + i * a1) / 7;
    } else {
        for (int i = 1; i < 5; ++i) out[i + 1] = ((5 - i) * a0 + i * a1) / 5;
        out[6] = 0, out[7] = 255;
    }
}

inline void decode_block(const uint8_t* b, Rgba* out)
{
    int levels[8];
    alpha_levels(b[0], b[1], levels);
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= static_cast<uint64_t>(b[2 + i]) << (8 * i);
    uint16_t c0 = static_cast<uint16_t>(b[8] | b[9] << 8), c1 = static_cast<uint16_t>(b[10] | b[11] << 8);
    int p[4][3];
    colour565(c0, p[0]);
    colour565(c1, p[1]);
    for (int k = 0; k < 3; ++k) p[2][k] = (2 * p[0][k] + p[1][k]) / 3, p[3][k] = (p[0][k] + 2 * p[1][k]) / 3;
    uint32_t index = static_cast<uint32_t>(b[12]) | static_cast<uint32_t>(b[13]) << 8 | static_cast<uint32_t>(b[14]) << 16 | static_cast<uint32_t>(b[15]) << 24;
    for (int i = 0; i < 16; ++i) {
        const int* c = p[(index >> (2 * i)) & 3];
        out[i].r = static_cast<uint8_t>(c[0]);
        out[i].g = static_cast<uint8_t>(c[1]);
        out[i].b = static_cast<uint8_t>(c[2]);
        out[i].a = static_cast<uint8_t>(levels[(bits >> (3 * i)) & 7]);
    }
}

inline uint16_t pack565(const Rgba& c) { return static_cast<uint16_t>((c.r * 31 + 127) / 255 << 11 | (c.g * 63 + 127) / 255 << 5 | (c.b * 31 + 127) / 255); }

inline void encode_block(const Rgba* px, uint8_t* out)
{
    int lo = 255, hi = 0;
    for (int i = 0; i < 16; ++i) lo = std::min<int>(lo, px[i].a), hi = std::max<int>(hi, px[i].a);
    memset(out, 0, 16);
    if (hi == 0) {
        out[1] = 5;
        out[8] = out[9] = 0xFF;
        return;
    }
    int levels[8];
    alpha_levels(hi, lo, levels);
    int count = hi > lo ? 8 : 1;
    uint64_t bits = 0;
    for (int i = 0; i < 16; ++i) {
        int best = 0;
        for (int k = 1; k < count; ++k)
            if (std::abs(levels[k] - px[i].a) < std::abs(levels[best] - px[i].a)) best = k;
        bits |= static_cast<uint64_t>(best) << (3 * i);
    }
    out[0] = static_cast<uint8_t>(hi), out[1] = static_cast<uint8_t>(lo);
    for (int i = 0; i < 6; ++i) out[2 + i] = static_cast<uint8_t>(bits >> (8 * i));

    int dark = -1, light = -1, dark_sum = 0, light_sum = 0;
    for (int i = 0; i < 16; ++i) {
        if (px[i].a == 0) continue;
        int sum = px[i].r * 2 + px[i].g * 4 + px[i].b;
        if (dark < 0 || sum < dark_sum) dark = i, dark_sum = sum;
        if (light < 0 || sum > light_sum) light = i, light_sum = sum;
    }
    uint16_t c0 = pack565(px[light]), c1 = pack565(px[dark]);
    if (c0 < c1) std::swap(c0, c1);
    int p[4][3];
    colour565(c0, p[0]);
    colour565(c1, p[1]);
    for (int k = 0; k < 3; ++k) p[2][k] = (2 * p[0][k] + p[1][k]) / 3, p[3][k] = (p[0][k] + 2 * p[1][k]) / 3;
    uint32_t index = 0;
    for (int i = 0; i < 16 && c0 != c1; ++i) {
        if (px[i].a == 0) continue;
        int best = 0, best_d = 1 << 30;
        for (int k = 0; k < 4; ++k) {
            int d = std::abs(p[k][0] - px[i].r) + std::abs(p[k][1] - px[i].g) + std::abs(p[k][2] - px[i].b);
            if (d < best_d) best = k, best_d = d;
        }
        index |= static_cast<uint32_t>(best) << (2 * i);
    }
    out[8] = static_cast<uint8_t>(c0), out[9] = static_cast<uint8_t>(c0 >> 8);
    out[10] = static_cast<uint8_t>(c1), out[11] = static_cast<uint8_t>(c1 >> 8);
    for (int i = 0; i < 4; ++i) out[12 + i] = static_cast<uint8_t>(index >> (8 * i));
}

inline bool read_file(const std::wstring& path, std::vector<uint8_t>& out, size_t most)
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
    out.clear();
    uint8_t chunk[65536];
    size_t n = 0;
    while ((n = fread(chunk, 1, sizeof(chunk), f)) > 0 && out.size() <= most) out.insert(out.end(), chunk, chunk + n);
    fclose(f);
    return !out.empty() && out.size() <= most;
}

struct Patch {
    int level = 0, bx = 0, by = 0, bw = 0, bh = 0;
    std::vector<uint8_t> ours, theirs;
};

struct Region {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    std::vector<uint8_t> mask;
};

struct Sheet {
    std::vector<uint8_t> file, list;
    int size = 0;
    std::vector<size_t> at;
    std::vector<uint32_t> bytes;
    std::vector<Region> regions;
    std::vector<Patch> patches;

    Rgba texel(int x, int y) const
    {
        Rgba block[16];
        decode_block(file.data() + at[0] + (static_cast<size_t>(y / 4) * (size / 4) + x / 4) * 16, block);
        return block[(y % 4) * 4 + x % 4];
    }

    bool open(const std::wstring& txtr, const std::wstring& xml)
    {
        if (!read_file(txtr, file, 64u << 20) || !read_file(xml, list, 1u << 20)) return false;
        if (file.size() < 0x20 || memcmp(file.data(), "TXTR", 4) != 0) return false;
        int width = file[0x0D] | file[0x0E] << 8, height = file[0x0F] | file[0x10] << 8, mips = file[0x11];
        if (width != height || width < 256 || width > 4096 || (width & (width - 1)) != 0 || mips < 1) return false;
        size = width;
        size_t o = 0x13;
        for (int level = 0; level < mips && (size >> level) >= 4; ++level) {
            if (o + 4 > file.size()) return false;
            uint32_t n = 0;
            memcpy(&n, file.data() + o, 4);
            uint32_t side = static_cast<uint32_t>(size >> level);
            if (n != side / 4 * (side / 4) * 16 || o + 4 + n > file.size()) return false;
            at.push_back(o + 4);
            bytes.push_back(n);
            o += 4 + n;
        }
        return !at.empty();
    }

    bool add(const char* name, Shape shape)
    {
        std::string text(list.begin(), list.end());
        size_t tag = text.find(std::string("name=\"") + name + "\"");
        if (tag == std::string::npos) return false;
        size_t close = text.find('>', tag);
        if (close == std::string::npos) return false;
        double value[4];
        const char* keys[4] = {" l=\"", " r=\"", " b=\"", " t=\""};
        for (int i = 0; i < 4; ++i) {
            size_t k = text.find(keys[i], tag);
            if (k == std::string::npos || k > close) return false;
            value[i] = atof(text.c_str() + k + 4);
            if (!(value[i] >= 0.0 && value[i] <= 1.0)) return false;
        }
        Region r;
        r.x0 = static_cast<int>(std::lround(value[0] * size)), r.x1 = static_cast<int>(std::lround(value[1] * size));
        r.y0 = static_cast<int>(std::lround(value[2] * size)), r.y1 = static_cast<int>(std::lround(value[3] * size));
        int w = r.x1 - r.x0, h = r.y1 - r.y0;
        if (w < 16 || h < 16 || w > 256 || h > 256 || r.x1 > size || r.y1 > size) return false;
        r.mask.resize(static_cast<size_t>(w) * h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) r.mask[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(cover(shape, x, y, w, h));
        regions.push_back(std::move(r));
        return true;
    }

    const Region* region_at(int x, int y) const
    {
        for (const Region& r : regions)
            if (x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1) return &r;
        return nullptr;
    }

    bool touches(int x, int y, int f) const
    {
        for (const Region& r : regions)
            if (x + f > r.x0 && x < r.x1 && y + f > r.y0 && y < r.y1) return true;
        return false;
    }

    bool build()
    {
        patches.clear();
        for (const Region& r : regions)
            for (int level = 0; level < static_cast<int>(at.size()) && level < 6 && ((r.x1 - r.x0) >> level) >= 2; ++level) {
                int f = 1 << level, side = size >> level;
                Patch p;
                p.level = level;
                p.bx = r.x0 / f / 4, p.by = r.y0 / f / 4;
                p.bw = std::min(((r.x1 + f - 1) / f + 3) / 4, side / 4) - p.bx;
                p.bh = std::min(((r.y1 + f - 1) / f + 3) / 4, side / 4) - p.by;
                if (p.bw <= 0 || p.bh <= 0) break;
                p.ours.resize(static_cast<size_t>(p.bw) * p.bh * 16);
                p.theirs.resize(p.ours.size());
                for (int j = 0; j < p.bh; ++j)
                    for (int i = 0; i < p.bw; ++i) {
                        const uint8_t* from = file.data() + at[level] + (static_cast<size_t>(p.by + j) * (side / 4) + p.bx + i) * 16;
                        memcpy(p.theirs.data() + (static_cast<size_t>(j) * p.bw + i) * 16, from, 16);
                        Rgba px[16];
                        decode_block(from, px);
                        bool touched = false;
                        for (int t = 0; t < 16; ++t) {
                            int tx = ((p.bx + i) * 4 + t % 4) * f, ty = ((p.by + j) * 4 + t / 4) * f;
                            if (!touches(tx, ty, f)) continue;
                            touched = true;
                            double red = 0, green = 0, blue = 0, alpha = 0;
                            for (int yy = ty; yy < ty + f; ++yy)
                                for (int xx = tx; xx < tx + f; ++xx) {
                                    const Region* in = region_at(xx, yy);
                                    Rgba c = in ? Rgba{255, 255, 255, in->mask[static_cast<size_t>(yy - in->y0) * (in->x1 - in->x0) + (xx - in->x0)]} : texel(xx, yy);
                                    red += c.r * c.a, green += c.g * c.a, blue += c.b * c.a, alpha += c.a;
                                }
                            if (alpha <= 0) px[t] = Rgba{255, 255, 255, 0};
                            else
                                px[t] = Rgba{static_cast<uint8_t>(std::lround(red / alpha)), static_cast<uint8_t>(std::lround(green / alpha)),
                                             static_cast<uint8_t>(std::lround(blue / alpha)), static_cast<uint8_t>(std::lround(alpha / (f * f)))};
                        }
                        uint8_t* ours = p.ours.data() + (static_cast<size_t>(j) * p.bw + i) * 16;
                        if (touched) encode_block(px, ours);
                        else memcpy(ours, from, 16);
                    }
                patches.push_back(std::move(p));
            }
        return !patches.empty();
    }
};

class Painter {
public:
    void (*say)(const char*) = nullptr;

    void add(const std::wstring& txtr, const std::wstring& xml, const char* what, std::initializer_list<std::pair<const char*, Shape>> regions, int only = 0)
    {
        Target t;
        t.what = what;
        t.only = only;
        t.ready = t.sheet.open(txtr, xml);
        for (const auto& r : regions) t.ready = t.ready && t.sheet.add(r.first, r.second);
        t.ready = t.ready && t.sheet.build();
        if (!t.ready) note("the game's file could not be read, so it stays the game's own: the %s", what);
        targets_.push_back(std::move(t));
    }

    bool painted() const
    {
        for (const Target& t : targets_)
            if (t.painted) return true;
        return false;
    }

    void frame(bool want, bool (*here)(int32_t) = nullptr)
    {
        if (dead_ || targets_.empty()) return;
        if (want && !wanted_) next_ = 1, rest_until_ = 0;
        wanted_ = want;
        bool missing = false, busy = false;
        for (const Target& t : targets_) missing = missing || (t.ready && !t.texture), busy = busy || t.painted || (t.texture && want);
        if (!want && !busy) return;
        if (!loaded_ && !load()) {
            dead_ = true;
            note("this graphics driver lacks what the icons need, so they stay as they are%s", "");
            return;
        }
        GLint texture = 0, pack = 0, unpack = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        glGetIntegerv(kPackBinding, &pack);
        glGetIntegerv(kUnpackBinding, &unpack);
        if (pack) BindBuffer_(kPackBuffer, 0);
        if (unpack) BindBuffer_(kUnpackBuffer, 0);
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}

        ULONGLONG now = GetTickCount64();
        for (Target& t : targets_) {
            if (!t.texture) continue;
            if (now - t.checked_ms > 10000 && !covered(t)) {
                t.checked_ms = now;
                if (!still_there(t)) {
                    t.texture = 0, t.painted = false;
                    continue;
                }
            }
            if (t.painted && !(want && shown(t, here))) paint(t, false);
        }
        for (Target& t : targets_)
            if (t.texture && !t.painted && want && shown(t, here)) paint(t, true);
        if (want && missing && now >= rest_until_) {
            bool fetched = false;
            for (int i = 0; i < 64 && !fetched; ++i) {
                fetched = look(next_);
                if (++next_ > kMostNames) {
                    next_ = 1;
                    rest_until_ = now + 15000;
                    if (!told_missing_) {
                        told_missing_ = true;
                        for (const Target& t : targets_)
                            if (t.ready && !t.texture) note("the game's sheet with the %s was not found among its pictures, looking again later", t.what);
                    }
                    break;
                }
            }
        }
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
        if (pack) BindBuffer_(kPackBuffer, static_cast<GLuint>(pack));
        if (unpack) BindBuffer_(kUnpackBuffer, static_cast<GLuint>(unpack));
    }

private:
    enum : GLenum {
        kDxt5 = 0x83F3, kDxt5Srgb = 0x8C4F, kCompressedSize = 0x86A0, kPackBuffer = 0x88EB, kUnpackBuffer = 0x88EC, kPackBinding = 0x88ED,
        kUnpackBinding = 0x88EF
    };
    static constexpr GLuint kMostNames = 16384;

    struct Target {
        Sheet sheet;
        const char* what = "";
        bool ready = false, painted = false;
        int only = 0;
        GLuint texture = 0;
        GLenum format = 0;
        ULONGLONG checked_ms = 0;
        bool told = false;
    };

    static bool shown(const Target& t, bool (*here)(int32_t)) { return t.only == 0 || (here && here(t.only)); }

    std::vector<Target> targets_;
    std::vector<uint8_t> scratch_;
    bool loaded_ = false, dead_ = false, told_missing_ = false, wanted_ = false;
    GLuint next_ = 1;
    ULONGLONG rest_until_ = 0;
    void(WINAPI* GetCompressedTexImage_)(GLenum, GLint, void*) = nullptr;
    void(WINAPI* CompressedTexSubImage2D_)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLsizei, const void*) = nullptr;
    void(WINAPI* BindBuffer_)(GLenum, GLuint) = nullptr;

    template <typename... A>
    void note(const char* format, A... a)
    {
        if (!say) return;
        char text[300];
        snprintf(text, sizeof(text), format, a...);
        say(text);
    }

    bool load()
    {
        auto get = [](const char* name) {
            PROC p = wglGetProcAddress(name);
            return reinterpret_cast<uintptr_t>(p) <= 3 || reinterpret_cast<intptr_t>(p) == -1 ? PROC(nullptr) : p;
        };
        GetCompressedTexImage_ = reinterpret_cast<decltype(GetCompressedTexImage_)>(get("glGetCompressedTexImage"));
        CompressedTexSubImage2D_ = reinterpret_cast<decltype(CompressedTexSubImage2D_)>(get("glCompressedTexSubImage2D"));
        BindBuffer_ = reinterpret_cast<decltype(BindBuffer_)>(get("glBindBuffer"));
        loaded_ = GetCompressedTexImage_ && CompressedTexSubImage2D_ && BindBuffer_;
        return loaded_;
    }

    bool bind(GLuint name, GLint& side, GLint& format, GLint& size)
    {
        if (!glIsTexture(name)) return false;
        glBindTexture(GL_TEXTURE_2D, name);
        if (glGetError() != GL_NO_ERROR) return false;
        GLint width = 0, height = 0;
        format = 0, size = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
        if (width != height || (format != static_cast<GLint>(kDxt5) && format != static_cast<GLint>(kDxt5Srgb))) return false;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, kCompressedSize, &size);
        side = width;
        return glGetError() == GL_NO_ERROR;
    }

    bool fetch(size_t size)
    {
        scratch_.assign(size + 64, 0);
        GetCompressedTexImage_(GL_TEXTURE_2D, 0, scratch_.data());
        return glGetError() == GL_NO_ERROR;
    }

    bool look(GLuint name)
    {
        GLint side = 0, format = 0, size = 0;
        if (!bind(name, side, format, size)) return false;
        bool wanted = false;
        for (const Target& t : targets_)
            wanted = wanted || (t.ready && !t.texture && t.sheet.size == side && t.sheet.bytes[0] == static_cast<uint32_t>(size));
        if (!wanted || !fetch(static_cast<size_t>(size))) return false;
        for (Target& t : targets_) {
            if (!t.ready || t.texture || t.sheet.size != side || t.sheet.bytes[0] != static_cast<uint32_t>(size)) continue;
            if (memcmp(scratch_.data(), t.sheet.file.data() + t.sheet.at[0], static_cast<size_t>(size)) != 0) continue;
            t.texture = name;
            t.format = static_cast<GLenum>(format);
            t.checked_ms = GetTickCount64();
            note("the game's sheet with the %s is found", t.what);
        }
        return true;
    }

    bool covered(const Target& t) const
    {
        for (const Target& o : targets_)
            if (&o != &t && o.painted && o.texture == t.texture && o.sheet.patches[0].bx == t.sheet.patches[0].bx && o.sheet.patches[0].by == t.sheet.patches[0].by) return true;
        return false;
    }

    bool still_there(Target& t)
    {
        GLint side = 0, format = 0, size = 0;
        if (!bind(t.texture, side, format, size) || side != t.sheet.size || static_cast<uint32_t>(size) != t.sheet.bytes[0]) return false;
        if (!fetch(static_cast<size_t>(size))) return false;
        const Patch& p = t.sheet.patches[0];
        bool ours = true, theirs = true;
        for (int j = 0; j < p.bh; ++j) {
            const uint8_t* row = scratch_.data() + (static_cast<size_t>(p.by + j) * (side / 4) + p.bx) * 16;
            size_t n = static_cast<size_t>(p.bw) * 16;
            ours = ours && memcmp(row, p.ours.data() + static_cast<size_t>(j) * n, n) == 0;
            theirs = theirs && memcmp(row, p.theirs.data() + static_cast<size_t>(j) * n, n) == 0;
        }
        if (!ours && !theirs) return false;
        t.painted = ours;
        return true;
    }

    void paint(Target& t, bool on)
    {
        glBindTexture(GL_TEXTURE_2D, t.texture);
        if (glGetError() != GL_NO_ERROR) {
            t.texture = 0, t.painted = false;
            return;
        }
        bool ok = true;
        for (const Patch& p : t.sheet.patches) {
            const std::vector<uint8_t>& data = on ? p.ours : p.theirs;
            CompressedTexSubImage2D_(GL_TEXTURE_2D, p.level, p.bx * 4, p.by * 4, p.bw * 4, p.bh * 4, t.format, static_cast<GLsizei>(data.size()), data.data());
            ok = ok && glGetError() == GL_NO_ERROR;
        }
        if (!ok && !t.painted && on) {
            note("the game's sheet did not take the change, so it stays the game's own: the %s", t.what);
            t.ready = false;
            for (const Patch& p : t.sheet.patches)
                CompressedTexSubImage2D_(GL_TEXTURE_2D, p.level, p.bx * 4, p.by * 4, p.bw * 4, p.bh * 4, t.format, static_cast<GLsizei>(p.theirs.size()), p.theirs.data());
            t.texture = 0;
            return;
        }
        t.painted = on;
        if (on && !t.told) {
            t.told = true;
            note("changed in the game's sheet: the %s", t.what);
        }
    }
};

}
