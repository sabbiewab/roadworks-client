#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <gl/GL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace minimap {

struct Vertex {
    float x, z;
    uint8_t r, g, b, a;
};

constexpr int kFillLayers = 11;

constexpr int kOrder[kFillLayers] = {10, 9, 8, 0, 1, 2, 3, 4, 5, 6, 7};
constexpr uint8_t kPalette[kFillLayers][3] = {
    {137, 137, 130}, {108, 121, 77}, {149, 137, 93}, {120, 112, 98}, {225, 228, 230}, {108, 121, 77},
    {149, 137, 93},  {149, 137, 93}, {47, 107, 121}, {40, 93, 105},  {33, 80, 88},
};
constexpr uint8_t kSea[3] = {28, 68, 76};
constexpr int kFieldLayer = 5;
constexpr int kRoadLayer = 0;
constexpr double kRoadWidth = 16.0;

struct Tile {
    int i = -1, j = -1;
    double cx = 0, cz = 0;
    std::wstring folder;
    std::vector<Vertex> layer[kFillLayers];
    std::vector<Vertex> field;
    std::vector<float> outline;
};

inline bool read_file(const std::wstring& path, std::vector<uint8_t>& out)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (64ll << 20);
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        ok = ReadFile(f, out.data(), static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size();
    }
    CloseHandle(f);
    return ok;
}

inline void mark_roads(const uint8_t* verts, size_t nv, const uint8_t* indices, size_t ni, std::vector<uint8_t>& road)
{
    size_t triangles = ni / 3;
    road.assign(triangles, 0);
    if (!triangles) return;
    std::vector<double> px(nv), pz(nv);
    std::vector<int> canon(nv), parent(nv);
    std::map<std::pair<long long, long long>, int> seen;
    for (size_t v = 0; v < nv; ++v) {
        float p[3];
        memcpy(p, verts + v * 12, 12);
        px[v] = p[0];
        pz[v] = p[2];
        auto key = std::make_pair(std::llround(double(p[0]) * 100.0), std::llround(double(p[2]) * 100.0));
        auto found = seen.emplace(key, static_cast<int>(v));
        canon[v] = found.first->second;
        parent[v] = static_cast<int>(v);
    }
    auto root = [&](int a) {
        while (parent[a] != a) {
            parent[a] = parent[parent[a]];
            a = parent[a];
        }
        return a;
    };
    std::vector<int> tri(triangles * 3);
    for (size_t t = 0; t < triangles; ++t) {
        uint16_t idx[3];
        memcpy(idx, indices + t * 6, 6);
        for (int k = 0; k < 3; ++k) tri[t * 3 + k] = canon[idx[k]];
        parent[root(tri[t * 3])] = root(tri[t * 3 + 1]);
        parent[root(tri[t * 3 + 1])] = root(tri[t * 3 + 2]);
    }
    std::vector<double> area(nv, 0.0), edge(nv, 0.0);
    std::map<std::pair<int, int>, int> edges;
    for (size_t t = 0; t < triangles; ++t) {
        int a = tri[t * 3], b = tri[t * 3 + 1], c = tri[t * 3 + 2];
        area[root(a)] += std::fabs((px[b] - px[a]) * (pz[c] - pz[a]) - (px[c] - px[a]) * (pz[b] - pz[a])) / 2.0;
        const int pairs[3][2] = {{a, b}, {b, c}, {c, a}};
        for (const auto& e : pairs)
            if (e[0] != e[1]) ++edges[std::make_pair(std::min(e[0], e[1]), std::max(e[0], e[1]))];
    }
    for (const auto& e : edges)
        if (e.second == 1) edge[root(e.first.first)] += std::hypot(px[e.first.first] - px[e.first.second], pz[e.first.first] - pz[e.first.second]);
    for (size_t t = 0; t < triangles; ++t) {
        int r = root(tri[t * 3]);
        road[t] = edge[r] > 0 && 2.0 * area[r] / edge[r] < kRoadWidth;
    }
}

inline bool parse_tile(const std::vector<uint8_t>& d, double cx, double cz, Tile& tile)
{
    size_t off = 0;
    auto u16 = [&](uint16_t& v) {
        if (off + 2 > d.size()) return false;
        memcpy(&v, d.data() + off, 2);
        off += 2;
        return true;
    };
    tile.cx = cx;
    tile.cz = cz;
    for (int layer = 0; layer < kFillLayers; ++layer) {
        uint16_t nv = 0, ni = 0;
        if (!u16(nv)) return false;
        size_t verts = off;
        if (verts + size_t(nv) * 12 > d.size()) return false;
        off += size_t(nv) * 12;
        if (!u16(ni)) return false;
        if (off + size_t(ni) * 2 > d.size()) return false;
        std::vector<Vertex>& out = tile.layer[layer];
        out.reserve(ni);
        for (size_t i = 0; i + 2 < ni; i += 3) {
            uint16_t idx[3];
            memcpy(idx, d.data() + off + i * 2, 6);
            if (idx[0] >= nv || idx[1] >= nv || idx[2] >= nv) return false;
        }
        for (size_t v = 0; v < nv; ++v) {
            float p[3];
            memcpy(p, d.data() + verts + v * 12, 12);
            if (!std::isfinite(p[0]) || !std::isfinite(p[2]) || std::fabs(p[0]) > 1e5f || std::fabs(p[2]) > 1e5f) return false;
        }
        std::vector<uint8_t> road;
        if (layer == kFieldLayer) mark_roads(d.data() + verts, nv, d.data() + off, ni, road);
        for (size_t i = 0; i + 2 < ni; i += 3) {
            uint16_t idx[3];
            memcpy(idx, d.data() + off + i * 2, 6);
            bool whole = layer == kFieldLayer && !road[i / 3];
            const uint8_t* colour = kPalette[layer == kFieldLayer ? kRoadLayer : layer];
            for (uint16_t k : idx) {
                float p[3];
                memcpy(p, d.data() + verts + size_t(k) * 12, 12);
                (whole ? tile.field : out).push_back(Vertex{static_cast<float>(cx + p[0]), static_cast<float>(cz + p[2]), colour[0], colour[1], colour[2], 255});
            }
        }
        off += size_t(ni) * 2;
    }
    uint16_t points = 0;
    if (!u16(points) || off + size_t(points) * 20 > d.size()) return true;
    tile.outline.reserve(size_t(points) * 2);
    for (size_t i = 0; i + 1 < points; i += 2) {
        float a[5], b[5];
        memcpy(a, d.data() + off + i * 20, 20);
        memcpy(b, d.data() + off + (i + 1) * 20, 20);
        if (!std::isfinite(a[0]) || !std::isfinite(a[2]) || !std::isfinite(b[0]) || !std::isfinite(b[2])) continue;
        if (std::fabs(a[0]) > 1e5f || std::fabs(a[2]) > 1e5f || std::fabs(b[0]) > 1e5f || std::fabs(b[2]) > 1e5f) continue;
        tile.outline.insert(tile.outline.end(), {static_cast<float>(cx + a[0]), static_cast<float>(cz + a[2]), static_cast<float>(cx + b[0]), static_cast<float>(cz + b[2])});
    }
    return true;
}

inline int load_tiles_from(const std::wstring& folder, std::vector<Tile>& tiles, bool only_missing = false)
{
    size_t had = tiles.size();
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((folder + L"\\volcanic_*_map_geometry.bin").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int count = 0;
    do {
        int i = -1, j = -1;
        if (swscanf_s(fd.cFileName, L"volcanic_%d_%d_map_geometry.bin", &i, &j) != 2 || i < 0 || j < 0 || i > 99 || j > 99) continue;
        if (only_missing) {
            bool have = false;
            for (size_t k = 0; k < had && !have; ++k) have = tiles[k].i == i && tiles[k].j == j;
            if (have) continue;
        }
        std::vector<uint8_t> data;
        Tile tile;
        tile.i = i;
        tile.j = j;
        tile.folder = folder;
        if (!read_file(folder + L"\\" + fd.cFileName, data) || !parse_tile(data, -28000.0 + 1000.0 * i, -25000.0 + 1000.0 * j, tile)) continue;
        tiles.push_back(std::move(tile));
        ++count;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return count;
}

inline int load_session_tiles(const std::wstring& stormworks_data, std::vector<Tile>& tiles, std::wstring* from = nullptr)
{
    std::wstring base = stormworks_data + L"\\working\\mods_temp";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((base + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int count = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        std::wstring folder = base + L"\\" + fd.cFileName + L"\\data\\tiles";
        int n = load_tiles_from(folder, tiles);
        if (n > 0 && from && from->empty()) *from = folder;
        count += n;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return count;
}

inline void build_vertices(const std::vector<Tile>& tiles, std::vector<Vertex>& out)
{
    out.clear();
    for (int layer : kOrder)
        for (const Tile& t : tiles) out.insert(out.end(), t.layer[layer].begin(), t.layer[layer].end());
}

using GLchar = char;
using GLsizeiptr = ptrdiff_t;

struct Gl {
    GLuint(WINAPI* CreateShader)(GLenum) = nullptr;
    void(WINAPI* ShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*) = nullptr;
    void(WINAPI* CompileShader)(GLuint) = nullptr;
    void(WINAPI* GetShaderiv)(GLuint, GLenum, GLint*) = nullptr;
    void(WINAPI* GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*) = nullptr;
    void(WINAPI* DeleteShader)(GLuint) = nullptr;
    GLuint(WINAPI* CreateProgram)() = nullptr;
    void(WINAPI* AttachShader)(GLuint, GLuint) = nullptr;
    void(WINAPI* LinkProgram)(GLuint) = nullptr;
    void(WINAPI* GetProgramiv)(GLuint, GLenum, GLint*) = nullptr;
    void(WINAPI* GetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*) = nullptr;
    void(WINAPI* UseProgram)(GLuint) = nullptr;
    GLboolean(WINAPI* IsProgram)(GLuint) = nullptr;
    GLint(WINAPI* GetUniformLocation)(GLuint, const GLchar*) = nullptr;
    void(WINAPI* Uniform1i)(GLint, GLint) = nullptr;
    void(WINAPI* Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat) = nullptr;
    void(WINAPI* GenVertexArrays)(GLsizei, GLuint*) = nullptr;
    void(WINAPI* BindVertexArray)(GLuint) = nullptr;
    void(WINAPI* GenBuffers)(GLsizei, GLuint*) = nullptr;
    void(WINAPI* BindBuffer)(GLenum, GLuint) = nullptr;
    void(WINAPI* BufferData)(GLenum, GLsizeiptr, const void*, GLenum) = nullptr;
    void(WINAPI* EnableVertexAttribArray)(GLuint) = nullptr;
    void(WINAPI* VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) = nullptr;
    void(WINAPI* GenFramebuffers)(GLsizei, GLuint*) = nullptr;
    void(WINAPI* BindFramebuffer)(GLenum, GLuint) = nullptr;
    void(WINAPI* FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint) = nullptr;
    GLenum(WINAPI* CheckFramebufferStatus)(GLenum) = nullptr;
    void(WINAPI* ActiveTexture)(GLenum) = nullptr;
    void(WINAPI* BindSampler)(GLuint, GLuint) = nullptr;
    void(WINAPI* BlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum) = nullptr;
    void(WINAPI* BlendEquationSeparate)(GLenum, GLenum) = nullptr;

    bool load()
    {
        bool ok = true;
        auto get = [&](const char* name, void* out) {
            PROC p = wglGetProcAddress(name);

            if (reinterpret_cast<uintptr_t>(p) <= 3 || reinterpret_cast<intptr_t>(p) == -1) {
                ok = false;
                p = nullptr;
            }
            *static_cast<PROC*>(out) = p;
        };
        get("glCreateShader", &CreateShader);
        get("glShaderSource", &ShaderSource);
        get("glCompileShader", &CompileShader);
        get("glGetShaderiv", &GetShaderiv);
        get("glGetShaderInfoLog", &GetShaderInfoLog);
        get("glDeleteShader", &DeleteShader);
        get("glCreateProgram", &CreateProgram);
        get("glAttachShader", &AttachShader);
        get("glLinkProgram", &LinkProgram);
        get("glGetProgramiv", &GetProgramiv);
        get("glGetProgramInfoLog", &GetProgramInfoLog);
        get("glUseProgram", &UseProgram);
        get("glIsProgram", &IsProgram);
        get("glGetUniformLocation", &GetUniformLocation);
        get("glUniform1i", &Uniform1i);
        get("glUniform4f", &Uniform4f);
        get("glGenVertexArrays", &GenVertexArrays);
        get("glBindVertexArray", &BindVertexArray);
        get("glGenBuffers", &GenBuffers);
        get("glBindBuffer", &BindBuffer);
        get("glBufferData", &BufferData);
        get("glEnableVertexAttribArray", &EnableVertexAttribArray);
        get("glVertexAttribPointer", &VertexAttribPointer);
        get("glGenFramebuffers", &GenFramebuffers);
        get("glBindFramebuffer", &BindFramebuffer);
        get("glFramebufferTexture2D", &FramebufferTexture2D);
        get("glCheckFramebufferStatus", &CheckFramebufferStatus);
        get("glActiveTexture", &ActiveTexture);
        get("glBindSampler", &BindSampler);
        get("glBlendFuncSeparate", &BlendFuncSeparate);
        get("glBlendEquationSeparate", &BlendEquationSeparate);
        return ok;
    }
};

enum : GLenum {
    kArrayBuffer = 0x8892, kStaticDraw = 0x88E4, kStreamDraw = 0x88E0, kFragmentShader = 0x8B30, kVertexShader = 0x8B31,
    kCompileStatus = 0x8B81, kLinkStatus = 0x8B82, kCurrentProgram = 0x8B8D, kVertexArrayBinding = 0x85B5,
    kArrayBufferBinding = 0x8894, kDrawFramebufferBinding = 0x8CA6, kReadFramebufferBinding = 0x8CAA,
    kReadFramebuffer = 0x8CA8, kDrawFramebuffer = 0x8CA9, kFramebuffer = 0x8D40, kFramebufferSrgb = 0x8DB9,
    kBlendSrcRgb = 0x80C9, kBlendDstRgb = 0x80C8, kBlendSrcAlpha = 0x80CB, kBlendDstAlpha = 0x80CA,
    kBlendEquationRgb = 0x8009, kBlendEquationAlpha = 0x883D, kFuncAdd = 0x8006, kActiveTexture = 0x84E0,
    kTexture0 = 0x84C0, kSamplerBinding = 0x8919, kColorAttachment0 = 0x8CE0, kFramebufferComplete = 0x8CD5,
    kClampToEdge = 0x812F, kRgba8 = 0x8058, kClipOrigin = 0x935C, kLowerLeft = 0x8CA1, kUpperLeft = 0x8CA2,
    kRasterizerDiscard = 0x8C89, kSampleAlphaToCoverage = 0x809E, kPixelUnpackBuffer = 0x88EC,
    kPixelUnpackBufferBinding = 0x88EF,
};

constexpr int kMaxMarks = 4;
constexpr int kMaxGoals = 7;
constexpr int kRingSlots = kMaxMarks + kMaxGoals;

struct Mark {
    double x = 0, z = 0;
    uint8_t r = 255, g = 255, b = 255;
};

struct Blip {
    double x = 0, z = 0;
    uint8_t r = 255, g = 255, b = 255;
    bool party = false;
};

struct Line {
    std::vector<float> xz, half;
    double tx = 0, tz = 0;
    uint8_t r = 255, g = 255, b = 255;
    bool loose = false;
    bool plain = false;
    bool own = false;
};

constexpr double kRouteWidth = 7.0;

inline double zoom_for_speed(double metres_per_second) { return std::clamp(1.0 + (metres_per_second - 5.0) / 45.0, 1.0, 2.0); }

inline bool map_view_ok(const double* m, int width, int height)
{
    for (int i = 0; i < 16; ++i)
        if (!std::isfinite(m[i])) return false;
    if (m[3] != 0.0 || m[7] != 0.0 || m[11] != 0.0 || m[15] != 1.0) return false;
    if (m[0] < 1e-6 || m[0] > 0.2 || m[9] < 1e-6 || m[9] > 0.4) return false;
    if (std::fabs(m[1]) > m[9] * 1e-3 || std::fabs(m[5]) > m[9] * 1e-3 || std::fabs(m[4]) > m[0] * 1e-3 || std::fabs(m[8]) > m[0] * 1e-3) return false;
    double shape = (m[9] / m[0]) / (static_cast<double>(width) / static_cast<double>(height));
    return shape > 0.97 && shape < 1.03;
}

struct View {
    Mark marks[kMaxMarks];
    int mark_count = 0;
    Mark goals[kMaxGoals];
    int goal_count = 0;
    const std::vector<Line>* lines = nullptr;
    const std::vector<Blip>* blips = nullptr;
    double x = 0, z = 0;
    double heading = 0;
    double range_m = 300;
    bool rotate = false;
    int corner = 0;
    double size = 0.22;
    double margin_x = 0.02, margin_y = 0.02;
    double opacity = 1.0;
    GLuint target = 0;
};

class Renderer {
public:
    using LogFn = void (*)(const char*);
    LogFn log = nullptr;

    bool failed() const { return failed_; }
    size_t vertex_count() const { return map_count_; }

    void set_map(std::vector<Vertex> vertices)
    {
        master_ = std::move(vertices);
        dirty_ = true;
    }

    static void map_shapes(std::vector<Vertex>& out, const std::vector<Line>& lines, const Mark* marks, int mark_count, double px, double pz, const double* m,
                           int width, int height)
    {
        double sx = width * 0.5, sy = height * 0.5;
        for (const Line& line : lines) {
            bool wanted = line.loose || line.own;
            for (int i = 0; i < mark_count; ++i) wanted = wanted || (std::fabs(marks[i].x - line.tx) < 1.0 && std::fabs(marks[i].z - line.tz) < 1.0);
            size_t n = line.xz.size() / 2;
            if (!wanted || n < 2) continue;
            size_t first = 0;
            double best = 1e30;
            for (size_t i = 0; !line.loose && i < n && i < 60; ++i) {
                double d = std::hypot(line.xz[i * 2] - px, line.xz[i * 2 + 1] - pz);
                if (d < best) best = d, first = i;
            }
            std::vector<double> p, wide;
            for (size_t i = std::min(first, n - 2); i < n; ++i) {
                double x = line.xz[i * 2], z = line.xz[i * 2 + 1];
                p.push_back((x * m[0] + z * m[8] + m[12]) * sx);
                p.push_back((x * m[1] + z * m[9] + m[13]) * sy);
                wide.push_back(std::max((i < line.half.size() ? line.half[i] : kRouteWidth * 0.5) * m[0] * sx, 1.5));
            }
            strip(out, p, wide, std::hypot(sx, sy) * 1.2, line.r, line.g, line.b);
        }
    }

    void overlay(int width, int height, std::vector<Vertex>& shapes, bool in_place = false)
    {
        if (failed_ || shapes.empty() || width < 64 || height < 64) return;
        if (ready_ && !alive()) forget();
        if (!ready_ && !init()) {
            failed_ = true;
            return;
        }
        for (Vertex& v : shapes) {
            v.x = static_cast<float>(v.x / (width * 0.5));
            v.z = static_cast<float>(v.z / (height * 0.5));
        }
        Saved saved;
        save(saved);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_STENCIL_TEST);
        glDisable(kFramebufferSrgb);
        glDisable(kRasterizerDiscard);
        glDisable(kSampleAlphaToCoverage);
        glDisable(GL_BLEND);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_FALSE);
        if (!in_place) {
            gl_.BindFramebuffer(kFramebuffer, 0);
            glViewport(0, 0, width, height);
        }
        gl_.UseProgram(map_prog_);
        gl_.Uniform4f(u_scale_, 1.0f, 1.0f, 1.0f, flip_);
        gl_.BindVertexArray(dyn_vao_);
        gl_.BindBuffer(kArrayBuffer, dyn_vbo_);
        gl_.BufferData(kArrayBuffer, static_cast<GLsizeiptr>(shapes.size() * sizeof(Vertex)), shapes.data(), kStreamDraw);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(shapes.size()));
        restore(saved);
    }

    void sway(int width, int height, double strength, double seconds)
    {
        if (failed_ || sway_failed_ || width < 64 || height < 64) return;
        if (ready_ && !alive()) forget();
        if (!ready_ && !init()) {
            failed_ = true;
            return;
        }
        Saved saved;
        save(saved);
        if (!sway_prog_) {
            sway_prog_ = link(
                "#version 330 core\n"
                "void main(){ vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0); gl_Position = vec4(p, 0.0, 1.0); }\n",
                "#version 330 core\n"
                "uniform sampler2D u_screen;\n"
                "uniform vec4 u_sway;\n"
                "out vec4 o;\n"
                "vec3 at(vec2 p){ return texture(u_screen, clamp(p, vec2(0.001), vec2(0.999))).rgb; }\n"
                "void main(){\n"
                "  float s = u_sway.z, t = u_sway.w;\n"
                "  vec2 uv = gl_FragCoord.xy / u_sway.xy;\n"
                "  vec2 c = uv - 0.5;\n"
                "  float wide = u_sway.x / u_sway.y, roll = sin(t * 0.55) * 0.05 * s;\n"
                "  c.x *= wide;\n"
                "  c = mat2(cos(roll), sin(roll), -sin(roll), cos(roll)) * c;\n"
                "  c.x /= wide;\n"
                "  c *= 1.0 - s * (0.09 + 0.02 * sin(t * 0.9));\n"
                "  c += vec2(sin(t * 0.8) * 0.014, sin(t * 0.63 + 1.0) * 0.010) * s;\n"
                "  c += vec2(sin(uv.y * 7.0 + t * 1.3), cos(uv.x * 6.0 + t * 1.1)) * 0.007 * s;\n"
                "  vec2 p = c + 0.5;\n"
                "  vec2 two = vec2(cos(t * 0.7), 0.35 * sin(t * 0.9)) * 0.016 * s;\n"
                "  vec2 soft = vec2(0.0022 / wide, 0.0022) * s;\n"
                "  vec3 seen = vec3(0.0);\n"
                "  for (int i = 0; i < 4; ++i) {\n"
                "    vec2 near_by = soft * vec2((i & 1) == 0 ? -1.0 : 1.0, (i & 2) == 0 ? -1.0 : 1.0);\n"
                "    seen += at(p + two + near_by) * 0.14 + at(p - two + near_by) * 0.11;\n"
                "  }\n"
                "  seen *= 1.0 - 0.9 * s * dot(uv - 0.5, uv - 0.5);\n"
                "  o = vec4(mix(at(p), seen, min(1.0, s * 3.0)), 1.0);\n"
                "}\n");
            glGenTextures(1, &sway_tex_);
            if (sway_prog_) {
                u_sway_ = gl_.GetUniformLocation(sway_prog_, "u_sway");
                gl_.UseProgram(sway_prog_);
                gl_.Uniform1i(gl_.GetUniformLocation(sway_prog_, "u_screen"), 0);
            }
        }
        if (!sway_prog_ || !sway_tex_) {
            sway_failed_ = true;
            restore(saved);
            return;
        }
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}
        gl_.BindFramebuffer(kFramebuffer, 0);
        gl_.ActiveTexture(kTexture0);
        gl_.BindSampler(0, 0);
        glBindTexture(GL_TEXTURE_2D, sway_tex_);
        if (width != sway_w_ || height != sway_h_) {
            GLint unpack = 0;
            glGetIntegerv(kPixelUnpackBufferBinding, &unpack);
            if (unpack) gl_.BindBuffer(kPixelUnpackBuffer, 0);
            glTexImage2D(GL_TEXTURE_2D, 0, kRgba8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kClampToEdge);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kClampToEdge);
            if (unpack) gl_.BindBuffer(kPixelUnpackBuffer, static_cast<GLuint>(unpack));
            sway_w_ = width;
            sway_h_ = height;
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
        if (glGetError() != GL_NO_ERROR) {
            sway_failed_ = true;
            say("the screen could not be read, so beer does not change it");
            restore(saved);
            return;
        }
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_STENCIL_TEST);
        glDisable(kFramebufferSrgb);
        glDisable(kRasterizerDiscard);
        glDisable(kSampleAlphaToCoverage);
        glDisable(GL_BLEND);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_FALSE);
        glViewport(0, 0, width, height);
        gl_.UseProgram(sway_prog_);
        gl_.Uniform4f(u_sway_, static_cast<float>(width), static_cast<float>(height), static_cast<float>(std::clamp(strength, 0.0, 1.0)), static_cast<float>(seconds));
        gl_.BindVertexArray(dyn_vao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        restore(saved);
    }

    void draw(int width, int height, const View& view)
    {
        if (failed_ || width < 64 || height < 64) return;
        if (ready_ && !alive()) forget();
        if (!ready_ && !init()) {
            failed_ = true;
            return;
        }
        Saved saved;
        save(saved);

        if (dirty_) {
            gl_.BindVertexArray(map_vao_);
            gl_.BindBuffer(kArrayBuffer, map_vbo_);
            gl_.BufferData(kArrayBuffer, static_cast<GLsizeiptr>(master_.size() * sizeof(Vertex)), master_.empty() ? nullptr : master_.data(), kStaticDraw);
            map_count_ = master_.size();
            dirty_ = false;
        }

        if (map_count_ > 0) {

            double radius = std::clamp(view.size, 0.05, 0.9) * height * 0.5;
            double border = std::max(2.0, std::round(radius * 0.035));
            double inner = radius - border;
            int tex = std::clamp(static_cast<int>(std::ceil(inner * 2.0 * kSuper)), 32, 4096);
            double cx = (view.corner == 1 || view.corner == 3) ? width - view.margin_x * height - radius : view.margin_x * height + radius;
            double cy = (view.corner == 2 || view.corner == 3) ? view.margin_y * height + radius : height - view.margin_y * height - radius;
            cx = std::round(cx);
            cy = std::round(cy);

            glDisable(GL_SCISSOR_TEST);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            glDisable(GL_STENCIL_TEST);
            glDisable(kFramebufferSrgb);
            glDisable(kRasterizerDiscard);
            glDisable(kSampleAlphaToCoverage);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glDepthMask(GL_FALSE);
            gl_.ActiveTexture(kTexture0);
            gl_.BindSampler(0, 0);

            ensure_target(tex);
            if (failed_) {
                restore(saved);
                return;
            }
            gl_.BindFramebuffer(kFramebuffer, fbo_);
            glViewport(0, 0, tex, tex);
            glDisable(GL_BLEND);
            glClearColor(kSea[0] / 255.0f, kSea[1] / 255.0f, kSea[2] / 255.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            gl_.UseProgram(map_prog_);
            double half = tex * 0.5;
            double px_per_m = half / std::max(view.range_m, 1.0);
            double c = view.rotate ? std::cos(view.heading) : 1.0, s = view.rotate ? std::sin(view.heading) : 0.0;
            gl_.Uniform4f(u_world_, static_cast<float>(view.x), static_cast<float>(view.z), static_cast<float>(c), static_cast<float>(s));
            gl_.Uniform4f(u_scale_, static_cast<float>(px_per_m), static_cast<float>(half), 0.0f, flip_);
            gl_.BindVertexArray(map_vao_);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(map_count_));

            std::vector<Vertex> shapes;
            float mark_dir[kMaxMarks][2] = {};
            bool routed[kMaxMarks] = {};
            int marks = std::clamp(view.mark_count, 0, kMaxMarks);
            if (view.lines)
                for (const Line& line : *view.lines) {
                    bool wanted = false;
                    for (int i = 0; i < marks; ++i) {
                        if (std::fabs(view.marks[i].x - line.tx) >= 1.0 || std::fabs(view.marks[i].z - line.tz) >= 1.0) continue;
                        wanted = true;
                        routed[i] = line.xz.size() >= 4;
                    }
                    if (wanted || ((line.loose || line.own) && !line.plain)) trail(shapes, line, view.x, view.z, c, s, px_per_m, half);
                }
            if (view.blips)
                for (const Blip& blip : *view.blips) {
                    double dx = blip.x - view.x, dz = blip.z - view.z;
                    double vx = (dx * c - dz * s) * px_per_m, vy = (dx * s + dz * c) * px_per_m;
                    if (std::hypot(vx, vy) >= half * 0.96) continue;
                    disc(shapes, vx, vy, half * 0.055, blip.r, blip.g, blip.b);
                }
            for (int i = 0; i < marks; ++i) {
                const Mark& m = view.marks[i];
                double dx = m.x - view.x, dz = m.z - view.z;
                double vx = dx * c - dz * s, vy = dx * s + dz * c;
                double dist = std::hypot(vx, vy);
                if (dist > 1e-6) {
                    mark_dir[i][0] = static_cast<float>(vx / dist);
                    mark_dir[i][1] = static_cast<float>(vy / dist);
                }
                if (dist * px_per_m < half * 0.9) dot(shapes, vx * px_per_m, vy * px_per_m, half * 0.055, m.r, m.g, m.b, 24, 24, 22);
            }
            float goal_dir[kMaxGoals][2] = {};
            int goals = std::clamp(view.goal_count, 0, kMaxGoals);
            for (int i = 0; i < goals; ++i) {
                const Mark& m = view.goals[i];
                double dx = m.x - view.x, dz = m.z - view.z;
                double vx = dx * c - dz * s, vy = dx * s + dz * c;
                double dist = std::hypot(vx, vy);
                if (dist > 1e-6) {
                    goal_dir[i][0] = static_cast<float>(vx / dist);
                    goal_dir[i][1] = static_cast<float>(vy / dist);
                }
                if (dist * px_per_m < half * 0.9) dot(shapes, vx * px_per_m, vy * px_per_m, half * 0.055, m.r, m.g, m.b, 24, 24, 22);
            }
            arrow(shapes, view.rotate ? 0.0 : view.heading, half * 0.13);
            if (view.rotate) north_mark(shapes, view.heading, half);
            gl_.Uniform4f(u_scale_, 1.0f, static_cast<float>(half), 1.0f, flip_);
            gl_.BindVertexArray(dyn_vao_);
            gl_.BindBuffer(kArrayBuffer, dyn_vbo_);
            gl_.BufferData(kArrayBuffer, static_cast<GLsizeiptr>(shapes.size() * sizeof(Vertex)), shapes.data(), kStreamDraw);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(shapes.size()));

            gl_.BindFramebuffer(kFramebuffer, view.target);
            glViewport(0, 0, width, height);
            glEnable(GL_BLEND);
            gl_.BlendEquationSeparate(kFuncAdd, kFuncAdd);
            gl_.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            gl_.UseProgram(disc_prog_);
            glBindTexture(GL_TEXTURE_2D, tex_);
            gl_.Uniform1i(u_map_, 0);
            gl_.Uniform4f(u_place_, static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(width), static_cast<float>(height));
            gl_.Uniform4f(u_size_, static_cast<float>(radius), static_cast<float>(border), flip_, static_cast<float>(std::clamp(view.opacity, 0.0, 1.0)));
            for (int i = 0; i < kRingSlots; ++i) {
                int goal = i - kMaxMarks;
                const float* dir = goal < 0 ? mark_dir[i] : goal_dir[goal];
                bool on = (goal < 0 ? i < marks && !routed[i] : goal < goals) && (dir[0] != 0 || dir[1] != 0);
                gl_.Uniform4f(u_mark_[i], dir[0], dir[1], 0.968f, on ? 1.0f : 0.0f);
                if (!on) continue;
                const Mark& m = goal < 0 ? view.marks[i] : view.goals[goal];
                gl_.Uniform4f(u_tint_[i], m.r / 255.0f, m.g / 255.0f, m.b / 255.0f, 1.0f);
            }
            float q = static_cast<float>(radius + 2.0);
            Vertex quad[6] = {{-q, -q, 0, 0, 0, 0}, {q, -q, 0, 0, 0, 0}, {q, q, 0, 0, 0, 0}, {-q, -q, 0, 0, 0, 0}, {q, q, 0, 0, 0, 0}, {-q, q, 0, 0, 0, 0}};
            gl_.BufferData(kArrayBuffer, sizeof(quad), quad, kStreamDraw);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }

        restore(saved);
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}
    }

private:
    static constexpr double kSuper = 2.0;

    struct Saved {
        GLint program = 0, vao = 0, array_buffer = 0, draw_fbo = 0, read_fbo = 0, active_texture = 0, texture = 0, sampler = 0;
        GLint viewport[4] = {}, blend_src_rgb = 0, blend_dst_rgb = 0, blend_src_a = 0, blend_dst_a = 0, blend_eq_rgb = 0, blend_eq_a = 0;
        GLfloat clear[4] = {};
        GLboolean color_mask[4] = {}, depth_mask = 0;
        GLboolean blend = 0, scissor = 0, depth = 0, cull = 0, stencil = 0, srgb = 0, discard = 0, a2c = 0;
    };

    void say(const char* text)
    {
        if (log) log(text);
    }

    bool alive()
    {
        bool ok = gl_.IsProgram(map_prog_) && gl_.IsProgram(disc_prog_) && gl_.GetUniformLocation(map_prog_, "u_world") == u_world_ &&
                  gl_.GetUniformLocation(map_prog_, "u_scale") == u_scale_ && gl_.GetUniformLocation(disc_prog_, "u_place") == u_place_ &&
                  gl_.GetUniformLocation(disc_prog_, "u_map") == u_map_;
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}
        return ok;
    }

    void forget()
    {
        ready_ = false;
        dirty_ = true;
        map_count_ = 0;
        tex_size_ = 0;
        sway_prog_ = sway_tex_ = 0;
        sway_w_ = sway_h_ = 0;
        map_prog_ = disc_prog_ = map_vao_ = map_vbo_ = dyn_vao_ = dyn_vbo_ = fbo_ = tex_ = 0;
    }

    void save(Saved& s)
    {
        glGetIntegerv(kCurrentProgram, &s.program);
        glGetIntegerv(kVertexArrayBinding, &s.vao);
        glGetIntegerv(kArrayBufferBinding, &s.array_buffer);
        glGetIntegerv(kDrawFramebufferBinding, &s.draw_fbo);
        glGetIntegerv(kReadFramebufferBinding, &s.read_fbo);
        glGetIntegerv(kActiveTexture, &s.active_texture);
        gl_.ActiveTexture(kTexture0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.texture);
        glGetIntegerv(kSamplerBinding, &s.sampler);
        glGetIntegerv(GL_VIEWPORT, s.viewport);
        glGetIntegerv(kBlendSrcRgb, &s.blend_src_rgb);
        glGetIntegerv(kBlendDstRgb, &s.blend_dst_rgb);
        glGetIntegerv(kBlendSrcAlpha, &s.blend_src_a);
        glGetIntegerv(kBlendDstAlpha, &s.blend_dst_a);
        glGetIntegerv(kBlendEquationRgb, &s.blend_eq_rgb);
        glGetIntegerv(kBlendEquationAlpha, &s.blend_eq_a);
        glGetFloatv(GL_COLOR_CLEAR_VALUE, s.clear);
        glGetBooleanv(GL_COLOR_WRITEMASK, s.color_mask);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &s.depth_mask);
        s.blend = glIsEnabled(GL_BLEND);
        s.scissor = glIsEnabled(GL_SCISSOR_TEST);
        s.depth = glIsEnabled(GL_DEPTH_TEST);
        s.cull = glIsEnabled(GL_CULL_FACE);
        s.stencil = glIsEnabled(GL_STENCIL_TEST);
        s.srgb = glIsEnabled(kFramebufferSrgb);
        s.discard = glIsEnabled(kRasterizerDiscard);
        s.a2c = glIsEnabled(kSampleAlphaToCoverage);
    }

    static void set(GLenum cap, GLboolean on)
    {
        if (on) glEnable(cap);
        else glDisable(cap);
    }

    void restore(const Saved& s)
    {
        gl_.BindFramebuffer(kDrawFramebuffer, static_cast<GLuint>(s.draw_fbo));
        gl_.BindFramebuffer(kReadFramebuffer, static_cast<GLuint>(s.read_fbo));
        glViewport(s.viewport[0], s.viewport[1], s.viewport[2], s.viewport[3]);
        gl_.UseProgram(static_cast<GLuint>(s.program));
        gl_.BindVertexArray(static_cast<GLuint>(s.vao));
        gl_.BindBuffer(kArrayBuffer, static_cast<GLuint>(s.array_buffer));
        gl_.ActiveTexture(kTexture0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(s.texture));
        gl_.BindSampler(0, static_cast<GLuint>(s.sampler));
        gl_.ActiveTexture(static_cast<GLenum>(s.active_texture));
        gl_.BlendEquationSeparate(static_cast<GLenum>(s.blend_eq_rgb), static_cast<GLenum>(s.blend_eq_a));
        gl_.BlendFuncSeparate(static_cast<GLenum>(s.blend_src_rgb), static_cast<GLenum>(s.blend_dst_rgb), static_cast<GLenum>(s.blend_src_a),
                              static_cast<GLenum>(s.blend_dst_a));
        glClearColor(s.clear[0], s.clear[1], s.clear[2], s.clear[3]);
        glColorMask(s.color_mask[0], s.color_mask[1], s.color_mask[2], s.color_mask[3]);
        glDepthMask(s.depth_mask);
        set(GL_BLEND, s.blend);
        set(GL_SCISSOR_TEST, s.scissor);
        set(GL_DEPTH_TEST, s.depth);
        set(GL_CULL_FACE, s.cull);
        set(GL_STENCIL_TEST, s.stencil);
        set(kFramebufferSrgb, s.srgb);
        set(kRasterizerDiscard, s.discard);
        set(kSampleAlphaToCoverage, s.a2c);
    }

    GLuint compile(GLenum type, const char* source)
    {
        GLuint sh = gl_.CreateShader(type);
        gl_.ShaderSource(sh, 1, &source, nullptr);
        gl_.CompileShader(sh);
        GLint ok = 0;
        gl_.GetShaderiv(sh, kCompileStatus, &ok);
        if (!ok) {
            char info[512] = "shader: ";
            gl_.GetShaderInfoLog(sh, 500, nullptr, info + 8);
            say(info);
            return 0;
        }
        return sh;
    }

    GLuint link(const char* vs, const char* fs)
    {
        GLuint v = compile(kVertexShader, vs), f = compile(kFragmentShader, fs);
        if (!v || !f) return 0;
        GLuint p = gl_.CreateProgram();
        gl_.AttachShader(p, v);
        gl_.AttachShader(p, f);
        gl_.LinkProgram(p);
        gl_.DeleteShader(v);
        gl_.DeleteShader(f);
        GLint ok = 0;
        gl_.GetProgramiv(p, kLinkStatus, &ok);
        if (!ok) {
            char info[512] = "program: ";
            gl_.GetProgramInfoLog(p, 500, nullptr, info + 9);
            say(info);
            return 0;
        }
        return p;
    }

    void make_vao(GLuint& vao, GLuint& vbo)
    {
        gl_.GenVertexArrays(1, &vao);
        gl_.GenBuffers(1, &vbo);
        gl_.BindVertexArray(vao);
        gl_.BindBuffer(kArrayBuffer, vbo);
        gl_.EnableVertexAttribArray(0);
        gl_.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
        gl_.EnableVertexAttribArray(1);
        gl_.VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), reinterpret_cast<const void*>(size_t(8)));
    }

    bool init()
    {
        if (!gl_.load()) {
            say("this OpenGL driver lacks a function the minimap needs");
            return false;
        }
        Saved saved;
        save(saved);

        static const char* map_vs =
            "#version 330 core\n"
            "layout(location=0) in vec2 a_pos;\n"
            "layout(location=1) in vec4 a_col;\n"
            "uniform vec4 u_world;\n"
            "uniform vec4 u_scale;\n"
            "out vec4 v_col;\n"
            "void main() {\n"
            "    vec2 p = a_pos;\n"
            "    if (u_scale.z < 0.5) {\n"
            "        vec2 d = a_pos - u_world.xy;\n"
            "        p = vec2(d.x * u_world.z - d.y * u_world.w, d.x * u_world.w + d.y * u_world.z) * u_scale.x;\n"
            "    }\n"
            "    gl_Position = vec4(p.x / u_scale.y, p.y / u_scale.y * u_scale.w, 0.0, 1.0);\n"
            "    v_col = a_col;\n"
            "}\n";
        static const char* map_fs =
            "#version 330 core\n"
            "in vec4 v_col;\n"
            "out vec4 o_col;\n"
            "void main() { o_col = vec4(v_col.rgb, 1.0); }\n";
        static const char* disc_vs =
            "#version 330 core\n"
            "layout(location=0) in vec2 a_pos;\n"
            "uniform vec4 u_place;\n"
            "uniform vec4 u_size;\n"
            "out vec2 v_px;\n"
            "void main() {\n"
            "    v_px = a_pos;\n"
            "    vec2 ndc = (u_place.xy + a_pos) / u_place.zw * 2.0 - 1.0;\n"
            "    gl_Position = vec4(ndc.x, ndc.y * u_size.z, 0.0, 1.0);\n"
            "}\n";
        static const char* disc_fs =
            "#version 330 core\n"
            "in vec2 v_px;\n"
            "uniform vec4 u_size;\n"
            "uniform sampler2D u_map;\n"
            "uniform vec4 u_mark[11];\n"
            "uniform vec4 u_tint[11];\n"
            "out vec4 o_col;\n"
            "void main() {\n"
            "    float r = length(v_px);\n"
            "    float outer = clamp(u_size.x + 0.5 - r, 0.0, 1.0);\n"
            "    if (outer <= 0.0) discard;\n"
            "    float inner_r = u_size.x - u_size.y;\n"
            "    vec3 map = texture(u_map, v_px / (2.0 * inner_r) + 0.5).rgb;\n"
            "    float inside = clamp(inner_r + 0.5 - r, 0.0, 1.0);\n"

            "    float line = clamp(1.0 - abs(r - inner_r - 0.75), 0.0, 1.0);\n"
            "    vec3 rim = mix(vec3(0.094, 0.094, 0.086), vec3(0.36, 0.36, 0.33), line * 0.6);\n"
            "    vec3 col = mix(rim, map, inside);\n"
            "    float band = clamp(r - inner_r + u_size.y * 1.6 + 0.5, 0.0, 1.0);\n"
            "    vec2 n = v_px / max(r, 0.001);\n"
            "    for (int i = 0; i < 11; ++i) {\n"
            "        float along = dot(n, u_mark[i].xy);\n"
            "        float edge = clamp((along - u_mark[i].z) * r * 4.0 + 0.5, 0.0, 1.0);\n"
            "        col = mix(col, u_tint[i].rgb, band * edge * u_mark[i].w);\n"
            "    }\n"
            "    o_col = vec4(col, outer * u_size.w);\n"
            "}\n";

        map_prog_ = link(map_vs, map_fs);
        disc_prog_ = link(disc_vs, disc_fs);
        bool ok = map_prog_ && disc_prog_;
        if (ok) {
            u_world_ = gl_.GetUniformLocation(map_prog_, "u_world");
            u_scale_ = gl_.GetUniformLocation(map_prog_, "u_scale");
            u_place_ = gl_.GetUniformLocation(disc_prog_, "u_place");
            u_size_ = gl_.GetUniformLocation(disc_prog_, "u_size");
            u_map_ = gl_.GetUniformLocation(disc_prog_, "u_map");
            for (int i = 0; i < kRingSlots; ++i) {
                char name[16];
                snprintf(name, sizeof(name), "u_mark[%d]", i);
                u_mark_[i] = gl_.GetUniformLocation(disc_prog_, name);
                snprintf(name, sizeof(name), "u_tint[%d]", i);
                u_tint_[i] = gl_.GetUniformLocation(disc_prog_, name);
            }
            make_vao(map_vao_, map_vbo_);
            make_vao(dyn_vao_, dyn_vbo_);
            gl_.GenFramebuffers(1, &fbo_);
            glGenTextures(1, &tex_);

            GLint origin = kLowerLeft;
            glGetIntegerv(kClipOrigin, &origin);
            flip_ = origin == static_cast<GLint>(kUpperLeft) ? -1.0f : 1.0f;
        }
        restore(saved);
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}
        ready_ = ok;
        if (!ok) say("the minimap's shaders did not build on this OpenGL");
        return ok;
    }

    void ensure_target(int size)
    {
        gl_.BindFramebuffer(kFramebuffer, fbo_);
        glBindTexture(GL_TEXTURE_2D, tex_);
        if (size != tex_size_) {

            GLint unpack = 0;
            glGetIntegerv(kPixelUnpackBufferBinding, &unpack);
            if (unpack) gl_.BindBuffer(kPixelUnpackBuffer, 0);
            glTexImage2D(GL_TEXTURE_2D, 0, kRgba8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kClampToEdge);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kClampToEdge);
            if (unpack) gl_.BindBuffer(kPixelUnpackBuffer, static_cast<GLuint>(unpack));
            gl_.FramebufferTexture2D(kFramebuffer, kColorAttachment0, GL_TEXTURE_2D, tex_, 0);
            tex_size_ = size;
            if (gl_.CheckFramebufferStatus(kFramebuffer) != kFramebufferComplete) {
                say("the minimap's off-screen picture could not be made");
                failed_ = true;
            }
        }
    }

    static void arrow(std::vector<Vertex>& out, double heading, double len)
    {
        const double shape[4][2] = {{0.0, 1.0}, {-0.62, -0.75}, {0.0, -0.38}, {0.62, -0.75}};
        double c = std::cos(heading), s = std::sin(heading);
        auto add = [&](double scale, uint8_t grey, double back) {
            Vertex v[4];
            for (int i = 0; i < 4; ++i) {
                double x = shape[i][0] * scale, y = (shape[i][1] - back) * scale;
                v[i] = Vertex{static_cast<float>((x * c + y * s) * len), static_cast<float>((-x * s + y * c) * len), grey, grey, grey, 255};
            }
            out.insert(out.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
        };
        add(1.42, 24, 0.04);
        add(1.0, 255, 0.0);
    }

    static void strip(std::vector<Vertex>& out, const std::vector<double>& p, const std::vector<double>& wide, double reach, uint8_t r, uint8_t g, uint8_t b)
    {
        for (size_t i = 0; i + 3 < p.size(); i += 2) {
            double ax = p[i], ay = p[i + 1], bx = p[i + 2], by = p[i + 3];
            if (std::hypot(ax, ay) > reach && std::hypot(bx, by) > reach) continue;
            double len = std::hypot(bx - ax, by - ay);
            if (len < 0.01) continue;
            double w = (wide[i / 2] + wide[i / 2 + 1]) * 0.5;
            double ux = (bx - ax) / len, uy = (by - ay) / len;
            ax -= ux * w * 0.4, ay -= uy * w * 0.4, bx += ux * w * 0.4, by += uy * w * 0.4;
            double nx = -uy * w, ny = ux * w;
            Vertex v[4] = {
                Vertex{static_cast<float>(ax + nx), static_cast<float>(ay + ny), r, g, b, 255},
                Vertex{static_cast<float>(ax - nx), static_cast<float>(ay - ny), r, g, b, 255},
                Vertex{static_cast<float>(bx - nx), static_cast<float>(by - ny), r, g, b, 255},
                Vertex{static_cast<float>(bx + nx), static_cast<float>(by + ny), r, g, b, 255},
            };
            out.insert(out.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
        }
    }

    static void trail(std::vector<Vertex>& out, const Line& line, double x, double z, double c, double s, double px_per_m, double half)
    {
        size_t n = line.xz.size() / 2;
        if (n < 2) return;
        size_t first = 0;
        double best = 1e30;
        for (size_t i = 0; !line.loose && i < n && i < 60; ++i) {
            double d = std::hypot(line.xz[i * 2] - x, line.xz[i * 2 + 1] - z);
            if (d < best) best = d, first = i;
        }
        std::vector<double> p, wide;
        for (size_t i = std::min(first, n - 2); i < n; ++i) {
            double dx = line.xz[i * 2] - x, dz = line.xz[i * 2 + 1] - z;
            p.push_back((dx * c - dz * s) * px_per_m);
            p.push_back((dx * s + dz * c) * px_per_m);
            wide.push_back(std::max((i < line.half.size() ? line.half[i] : kRouteWidth * 0.5) * px_per_m, 0.8));
        }
        strip(out, p, wide, half * 1.5, line.r, line.g, line.b);
    }

    static void disc(std::vector<Vertex>& out, double x, double y, double r, uint8_t red, uint8_t green, uint8_t blue)
    {
        const int steps = 20;
        for (int i = 0; i < steps; ++i) {
            double a0 = 6.283185307179586 * i / steps, a1 = 6.283185307179586 * (i + 1) / steps;
            out.push_back(Vertex{static_cast<float>(x), static_cast<float>(y), red, green, blue, 255});
            out.push_back(Vertex{static_cast<float>(x + std::cos(a0) * r), static_cast<float>(y + std::sin(a0) * r), red, green, blue, 255});
            out.push_back(Vertex{static_cast<float>(x + std::cos(a1) * r), static_cast<float>(y + std::sin(a1) * r), red, green, blue, 255});
        }
    }

    static void dot(std::vector<Vertex>& out, double x, double y, double radius, uint8_t dot_r, uint8_t dot_g, uint8_t dot_b, uint8_t rim_r,
                    uint8_t rim_g, uint8_t rim_b)
    {
        disc(out, x, y, radius * 1.35, rim_r, rim_g, rim_b);
        disc(out, x, y, radius, dot_r, dot_g, dot_b);
    }

    static void north_mark(std::vector<Vertex>& out, double heading, double half)
    {

        double a = -heading, c = std::cos(a), s = std::sin(a);
        auto at = [&](double along, double side) {
            return Vertex{static_cast<float>((side * c + along * s)), static_cast<float>((-side * s + along * c)), 214, 48, 40, 255};
        };
        double w = half * 0.07;
        out.insert(out.end(), {at(half, 0.0), at(half - 2.2 * w, -w), at(half - 2.2 * w, w)});
    }

    Gl gl_;
    bool ready_ = false, failed_ = false, dirty_ = false;
    std::vector<Vertex> master_;
    size_t map_count_ = 0;
    GLuint map_prog_ = 0, disc_prog_ = 0, map_vao_ = 0, map_vbo_ = 0, dyn_vao_ = 0, dyn_vbo_ = 0, fbo_ = 0, tex_ = 0;
    GLint u_world_ = -1, u_scale_ = -1, u_place_ = -1, u_size_ = -1, u_map_ = -1;
    GLint u_mark_[kRingSlots] = {}, u_tint_[kRingSlots] = {};
    int tex_size_ = 0;
    GLuint sway_prog_ = 0, sway_tex_ = 0;
    GLint u_sway_ = -1;
    int sway_w_ = 0, sway_h_ = 0;
    bool sway_failed_ = false;
    float flip_ = 1.0f;
};

}
