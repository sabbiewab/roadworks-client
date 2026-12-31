#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <gl/GL.h>

#include <cstdint>
#include <cstdio>
#include <vector>

struct GlWindow {
    HWND hwnd = nullptr;
    HDC dc = nullptr;
    HGLRC rc = nullptr;
    bool core = false;

    bool create(int width, int height, bool want_core)
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"rwc_test";
        wc.style = CS_OWNDC;
        RegisterClassW(&wc);
        hwnd = CreateWindowExW(0, L"rwc_test", L"rwc test", WS_POPUP, 0, 0, width, height, nullptr, nullptr, wc.hInstance, nullptr);
        if (!hwnd) return false;
        dc = GetDC(hwnd);
        PIXELFORMATDESCRIPTOR pfd{};
        pfd.nSize = sizeof(pfd);
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 32;
        pfd.cDepthBits = 24;
        int format = ChoosePixelFormat(dc, &pfd);
        if (!format || !SetPixelFormat(dc, format, &pfd)) return false;
        rc = wglCreateContext(dc);
        if (!rc || !wglMakeCurrent(dc, rc)) return false;
        if (want_core) {
            using CreateFn = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
            auto make = reinterpret_cast<CreateFn>(wglGetProcAddress("wglCreateContextAttribsARB"));
            if (make) {
                const int attribs[] = {0x2091, 3, 0x2092, 3, 0x9126, 0x0001, 0};
                if (HGLRC modern = make(dc, nullptr, attribs)) {
                    wglMakeCurrent(nullptr, nullptr);
                    wglDeleteContext(rc);
                    rc = modern;
                    wglMakeCurrent(dc, rc);
                    core = true;
                }
            }
        }
        return true;
    }
};

inline bool write_bmp(const char* path, int width, int height, const std::vector<uint8_t>& rgba)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return false;
    int row = (width * 3 + 3) & ~3;
    uint32_t size = 54 + static_cast<uint32_t>(row) * height;
    uint8_t head[54] = {'B', 'M'};
    auto put = [&](int at, uint32_t v) { memcpy(head + at, &v, 4); };
    put(2, size);
    put(10, 54);
    put(14, 40);
    put(18, static_cast<uint32_t>(width));
    put(22, static_cast<uint32_t>(height));
    head[26] = 1;
    head[28] = 24;
    put(34, static_cast<uint32_t>(row) * height);
    fwrite(head, 1, 54, f);
    std::vector<uint8_t> line(row);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const uint8_t* p = &rgba[(size_t(y) * width + x) * 4];
            line[x * 3] = p[2];
            line[x * 3 + 1] = p[1];
            line[x * 3 + 2] = p[0];
        }
        fwrite(line.data(), 1, row, f);
    }
    fclose(f);
    return true;
}
