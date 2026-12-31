#include "gl_window.h"
#include "minimap.h"

#include <string>

using namespace minimap;

static void say(const char* text) { printf("  renderer: %s\n", text); }

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3) {
        printf("usage: minimap_test <tiles folder> <output folder> [core]\n");
        return 2;
    }
    bool want_core = argc > 3 && !wcscmp(argv[3], L"core");
    bool want_clip = argc > 3 && !wcscmp(argv[3], L"clip");
    std::vector<Tile> tiles;
    int count = load_tiles_from(argv[1], tiles);
    if (argc > 4) count += load_tiles_from(argv[4], tiles, true);
    std::vector<Vertex> vertices;
    build_vertices(tiles, vertices);
    printf("tiles %d, triangles %zu\n", count, vertices.size() / 3);
    if (count == 0) return 1;
    float minx = 1e9f, maxx = -1e9f, minz = 1e9f, maxz = -1e9f;
    for (const Vertex& v : vertices) {
        minx = std::min(minx, v.x), maxx = std::max(maxx, v.x), minz = std::min(minz, v.z), maxz = std::max(maxz, v.z);
    }
    printf("world x %.0f to %.0f, z %.0f to %.0f\n", minx, maxx, minz, maxz);

    const int W = 1920, H = 1080;
    GlWindow window;
    if (!window.create(W, H, want_core)) {
        printf("no OpenGL context\n");
        return 1;
    }
    printf("OpenGL %s, %s (%s)\n", reinterpret_cast<const char*>(glGetString(GL_VERSION)), reinterpret_cast<const char*>(glGetString(GL_RENDERER)),
           window.core ? "core profile" : "default profile");

    Gl gl;
    if (!gl.load()) {
        printf("driver lacks functions\n");
        return 1;
    }

    GLuint fbo = 0, tex = 0;
    gl.GenFramebuffers(1, &fbo);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, kRgba8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.BindFramebuffer(kFramebuffer, fbo);
    gl.FramebufferTexture2D(kFramebuffer, kColorAttachment0, GL_TEXTURE_2D, tex, 0);
    if (gl.CheckFramebufferStatus(kFramebuffer) != kFramebufferComplete) {
        printf("test framebuffer incomplete\n");
        return 1;
    }

    if (want_clip) {
        using ClipFn = void(WINAPI*)(GLenum, GLenum);
        auto clip = reinterpret_cast<ClipFn>(wglGetProcAddress("glClipControl"));
        if (!clip) {
            printf("no glClipControl\n");
            return 1;
        }
        clip(kUpperLeft, 0x935E);
    }
    Renderer renderer;
    renderer.log = &say;
    renderer.set_map(vertices);

    struct Case {
        const char* name;
        double x, z, heading_deg, range, size, opacity;
        bool rotate;
        int corner;
    };
    const Case cases[] = {
        {"north_up_200", -23112.5, -18856.5, -87.0, 200, 0.22, 1.0, false, 3},
        {"rotating_300", -23112.5, -18856.5, -87.0, 300, 0.22, 1.0, true, 3},
        {"north_up_1000", -24500.0, -17500.0, 45.0, 1000, 0.30, 1.0, false, 0},
        {"rotating_150_half", -24500.0, -17500.0, 135.0, 150, 0.40, 0.6, true, 1},
        {"whole_map", -24500.0, -17500.0, 0.0, 3000, 0.50, 1.0, false, 2},
        {"field_roads_700", -24736.0, -17445.0, 0.0, 700, 0.60, 1.0, false, 1},
        {"east_edge_1500", -19500.0, -18000.0, 0.0, 1500, 0.60, 1.0, false, 0},
    };
    int failures = 0;
    for (const Case& c : cases) {

        gl.BindFramebuffer(kFramebuffer, fbo);
        glViewport(0, 0, W, H);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.35f, 0.5f, 0.7f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, 0, W, H / 3);
        glClearColor(0.25f, 0.33f, 0.2f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glScissor(10, 20, 30, 40);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glViewport(1, 2, 3, 4);
        glClearColor(0.1f, 0.2f, 0.3f, 0.4f);
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}

        View v;
        v.x = c.x, v.z = c.z, v.heading = c.heading_deg * 3.14159265358979 / 180.0;
        v.range_m = c.range, v.size = c.size, v.opacity = c.opacity, v.rotate = c.rotate, v.corner = c.corner;
        if (!strcmp(c.name, "field_roads_700") || !strcmp(c.name, "rotating_300")) {
            v.mark_count = 3;
            v.marks[0] = Mark{c.x + 4000.0, c.z + 3000.0, 255, 170, 0};
            v.marks[1] = Mark{c.x - 300.0, c.z - 250.0, 60, 150, 255};
            v.marks[2] = Mark{c.x - 5000.0, c.z + 100.0, 230, 60, 60};
        }
        v.target = fbo;
        renderer.draw(W, H, v);

        GLenum err = glGetError();
        GLint viewport[4], draw_fbo = 0, program = 0, vao = 0, texture = 0;
        GLfloat clear[4];
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(kDrawFramebufferBinding, &draw_fbo);
        glGetIntegerv(kCurrentProgram, &program);
        glGetIntegerv(kVertexArrayBinding, &vao);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
        bool same = err == GL_NO_ERROR && viewport[0] == 1 && viewport[1] == 2 && viewport[2] == 3 && viewport[3] == 4 &&
                    draw_fbo == static_cast<GLint>(fbo) && program == 0 && vao == 0 && texture == static_cast<GLint>(tex) &&
                    glIsEnabled(GL_SCISSOR_TEST) && glIsEnabled(GL_DEPTH_TEST) && !glIsEnabled(GL_BLEND) && clear[3] > 0.39f && clear[3] < 0.41f;
        std::vector<uint8_t> pixels(size_t(W) * H * 4);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        char path[600];
        snprintf(path, sizeof(path), "%ls\\%s%s.bmp", argv[2], c.name, window.core ? "_core" : want_clip ? "_clip" : "");
        bool wrote = write_bmp(path, W, H, pixels);
        printf("%-20s failed=%d state kept=%d gl error=0x%x wrote=%d\n", c.name, renderer.failed() ? 1 : 0, same ? 1 : 0, err, wrote ? 1 : 0);
        if (!same || renderer.failed() || !wrote) ++failures;
    }
    if (!want_clip) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(window.rc);
        window.rc = wglCreateContext(window.dc);
        wglMakeCurrent(window.dc, window.rc);
        Gl fresh;
        fresh.load();
        GLuint fbo2 = 0, tex2 = 0;
        fresh.GenFramebuffers(1, &fbo2);
        glGenTextures(1, &tex2);
        glBindTexture(GL_TEXTURE_2D, tex2);
        glTexImage2D(GL_TEXTURE_2D, 0, kRgba8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        fresh.BindFramebuffer(kFramebuffer, fbo2);
        fresh.FramebufferTexture2D(kFramebuffer, kColorAttachment0, GL_TEXTURE_2D, tex2, 0);
        glViewport(0, 0, W, H);
        glClearColor(0.35f, 0.5f, 0.7f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        View v;
        v.x = -23112.5, v.z = -18856.5, v.corner = 3, v.target = fbo2;
        renderer.draw(W, H, v);
        uint8_t px[4] = {};
        glReadPixels(W - 150, 150, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        bool drawn = !renderer.failed() && !(std::abs(px[0] - 89) < 4 && std::abs(px[1] - 128) < 4 && std::abs(px[2] - 179) < 4);
        printf("after the window got a new OpenGL context: drawn again=%d (pixel %d %d %d)\n", drawn ? 1 : 0, px[0], px[1], px[2]);
        if (!drawn) ++failures;
    }
    printf(failures ? "FAILED: %d\n" : "all views drawn, state kept\n", failures);
    return failures ? 1 : 0;
}
