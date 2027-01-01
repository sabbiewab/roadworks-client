#pragma comment(lib, "winmm.lib")

#include "drink_pose.h"
#include "drunk.h"
#include "icons.h"
#include "minimap.h"
#include "route.h"
#include "swml_v4.h"

#include <intrin.h>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <cwchar>
#include <memory>
#include <mmsystem.h>

namespace {

#ifdef ROADWORKS_CLIENT_BETA
const char kVersion[] = "Roadworks Client Beta 0.4.31";
#else
const char kVersion[] = "Roadworks Client 0.4.31";
#endif

const swml_api* g_api = nullptr;
swml_mod* g_mod = nullptr;
const swml_api_v2* g_v2 = nullptr;
const swml_api_v3* g_v3 = nullptr;
const swml_api_v4* g_v4 = nullptr;

void slog(const char* fmt, ...)
{
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (g_api && g_api->log) g_api->log(g_mod, buf);
}

struct Lock {
    SRWLOCK& l;
    explicit Lock(SRWLOCK& lock) : l(lock) { AcquireSRWLockExclusive(&l); }
    ~Lock() { ReleaseSRWLockExclusive(&l); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

struct Settings {
    bool enabled = true;
    int corner = 1;
    double size = 16;
    double range = 200;
    bool rotate = false;
    bool speed_zoom = true;
    bool map_routes = true;
    double opacity = 80;
    double margin = 1.5;
    double margin_y = 5;
    bool hide_clock = true;
    bool items = true;
    double knife_volume = 60;
    bool server_temperature = true;
};

std::vector<std::wstring> g_settings_files;

bool read_setting(const wchar_t* section, const wchar_t* key, std::wstring& out)
{
    wchar_t buf[256];
    for (const std::wstring& file : g_settings_files) {
        if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        DWORD n = GetPrivateProfileStringW(section, key, L"\x01", buf, 256, file.c_str());
        if (n == 1 && buf[0] == 1) continue;
        out.assign(buf, n);
        while (!out.empty() && iswspace(out.back())) out.pop_back();
        while (!out.empty() && iswspace(out.front())) out.erase(out.begin());
        return true;
    }
    return false;
}

bool setting_bool(const wchar_t* section, const wchar_t* key, bool fallback)
{
    std::wstring v;
    if (!read_setting(section, key, v)) return fallback;
    if (v == L"1" || !_wcsicmp(v.c_str(), L"true") || !_wcsicmp(v.c_str(), L"on") || !_wcsicmp(v.c_str(), L"yes")) return true;
    if (v == L"0" || !_wcsicmp(v.c_str(), L"false") || !_wcsicmp(v.c_str(), L"off") || !_wcsicmp(v.c_str(), L"no")) return false;
    return fallback;
}

double setting_number(const wchar_t* section, const wchar_t* key, double fallback, double min, double max)
{
    std::wstring v;
    if (!read_setting(section, key, v)) return fallback;
    wchar_t* end = nullptr;
    double d = wcstod(v.c_str(), &end);
    if (end == v.c_str() || *end != 0 || !std::isfinite(d)) return fallback;
    return std::clamp(d, min, max);
}

int setting_corner(int fallback)
{
    std::wstring v;
    if (!read_setting(L"minimap", L"corner", v)) return fallback;
    const wchar_t* names[4] = {L"Top left", L"Top right", L"Bottom left", L"Bottom right"};
    for (int i = 0; i < 4; ++i)
        if (!_wcsicmp(v.c_str(), names[i])) return i;
    if (v.size() == 1 && v[0] >= L'0' && v[0] <= L'3') return v[0] - L'0';
    return fallback;
}

Settings read_settings()
{
    Settings s, d;
    s.enabled = setting_bool(L"minimap", L"enabled", d.enabled);
    s.corner = setting_corner(d.corner);
    s.size = setting_number(L"minimap", L"size", d.size, 10, 50);
    s.range = setting_number(L"minimap", L"range", d.range, 50, 3000);
    s.rotate = setting_bool(L"minimap", L"rotate", d.rotate);
    s.speed_zoom = setting_bool(L"minimap", L"speed_zoom", d.speed_zoom);
    s.map_routes = setting_bool(L"minimap", L"map_routes", d.map_routes);
    s.opacity = setting_number(L"minimap", L"opacity", d.opacity, 20, 100);
    s.margin = setting_number(L"minimap", L"margin", d.margin, 0, 20);
    s.margin_y = setting_number(L"minimap", L"margin_y", d.margin_y, 0, 40);
    s.hide_clock = setting_bool(L"hud", L"hide_clock", d.hide_clock);
    s.items = setting_bool(L"items", L"roadworks_items", d.items);
    s.knife_volume = setting_number(L"items", L"knife_volume", d.knife_volume, 0, 100);
    s.server_temperature = setting_bool(L"weather", L"server_temperature", d.server_temperature);
    return s;
}

struct Player {
    bool valid = false;
    bool map_open = false;
    bool photo = false;
    double x = 0, y = 0, z = 0, heading = 0;
    double speed = 0;
    double map_view[16] = {};
    bool pinned = false;
    double pin_x = 0, pin_z = 0;
    ULONGLONG seen_ms = 0;
};

SRWLOCK g_lock = SRWLOCK_INIT;
Settings g_settings;
Player g_player;
std::vector<minimap::Vertex> g_map;
unsigned g_map_version = 0;
std::atomic<bool> g_hide_clock{true};
std::atomic<bool> g_items{true};
std::atomic<ULONGLONG> g_core_seen_ms{0};
std::atomic<int> g_core_forced{-1};
std::atomic<int32_t> g_beer_item{0};
std::atomic<bool> g_pack_here{false}, g_meter_here{false};
constexpr int32_t kBeerFlare = 14, kBeerSmg = 38, kMeter = 32, kPack = 1014;

bool item_here(int32_t item)
{
    if (item == kPack) return g_pack_here.load(std::memory_order_relaxed);
    if (item == kMeter) return g_meter_here.load(std::memory_order_relaxed);
    return item == 0 || item == g_beer_item.load(std::memory_order_relaxed);
}

bool on_roadworks()
{
    int forced = g_core_forced.load(std::memory_order_relaxed);
    if (forced >= 0) return forced != 0;
    ULONGLONG at = g_core_seen_ms.load(std::memory_order_relaxed);
    return at && GetTickCount64() - at < 60000;
}
std::atomic<bool> g_server_temperature{true};

struct Pattern {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> mask;
};

Pattern parse_pattern(const char* text)
{
    Pattern p;
    for (const char* c = text; *c;) {
        if (*c == ' ') {
            ++c;
            continue;
        }
        if (c[0] == '?') {
            p.bytes.push_back(0);
            p.mask.push_back(0);
        } else {
            char pair[3] = {c[0], c[1], 0};
            p.bytes.push_back(static_cast<uint8_t>(strtoul(pair, nullptr, 16)));
            p.mask.push_back(1);
        }
        c += 2;
    }
    return p;
}

bool image_section(uintptr_t base, const char* name, const uint8_t*& begin, const uint8_t*& end)
{
    if (!base) return false;
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x1000) return false;
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) return false;
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (strncmp(reinterpret_cast<const char*>(sec->Name), name, 8) != 0) continue;
        if (!sec->VirtualAddress || sec->Misc.VirtualSize < 0x1000 || sec->Misc.VirtualSize > nt->OptionalHeader.SizeOfImage) return false;
        begin = reinterpret_cast<const uint8_t*>(base + sec->VirtualAddress);
        end = begin + sec->Misc.VirtualSize;
        return true;
    }
    return false;
}

bool code_section(uintptr_t base, const uint8_t*& begin, const uint8_t*& end) { return image_section(base, ".text", begin, end); }

std::vector<const uint8_t*> find_all(const uint8_t* begin, const uint8_t* end, const char* text)
{
    Pattern p = parse_pattern(text);
    std::vector<const uint8_t*> found;
    size_t n = p.bytes.size();
    if (n == 0 || begin >= end || static_cast<size_t>(end - begin) < n) return found;
    const uint8_t* last = end - n;
    for (const uint8_t* at = begin; at <= last; ++at) {
        at = static_cast<const uint8_t*>(memchr(at, p.bytes[0], static_cast<size_t>(last - at) + 1));
        if (!at) break;
        size_t i = 1;
        while (i < n && (!p.mask[i] || at[i] == p.bytes[i])) ++i;
        if (i == n) found.push_back(at);
    }
    return found;
}

const uint8_t* find_once(const uint8_t* begin, const uint8_t* end, const char* text)
{
    std::vector<const uint8_t*> found = find_all(begin, end, text);
    return found.size() == 1 ? found[0] : nullptr;
}

bool starts_with(const uint8_t* at, const uint8_t* end, const char* text)
{
    Pattern p = parse_pattern(text);
    size_t n = p.bytes.size();
    if (n == 0 || at >= end || static_cast<size_t>(end - at) < n) return false;
    for (size_t i = 0; i < n; ++i)
        if (p.mask[i] && at[i] != p.bytes[i]) return false;
    return true;
}

const uint8_t* call_after(const uint8_t* from, const uint8_t* to, const uint8_t* begin, const uint8_t* end, const char* lead)
{
    if (to > end) to = end;
    if (from < begin || from >= to) return nullptr;
    std::vector<const uint8_t*> found = find_all(from, to, lead);
    if (found.size() != 1) return nullptr;
    const uint8_t* at = found[0] + parse_pattern(lead).bytes.size();
    if (at + 4 > end) return nullptr;
    int32_t rel = 0;
    memcpy(&rel, at, 4);
    const uint8_t* target = at + 4 + rel;
    return target >= begin && target < end ? target : nullptr;
}

unsigned long long game_offset(const uint8_t* at) { return static_cast<unsigned long long>(at - reinterpret_cast<const uint8_t*>(g_api->game_base())); }

namespace item_names {
void tick();
}

namespace tipsy {
void look(uint8_t* state, bool free);
}

namespace hold {
void tick();
void lens(void* camera);
bool on_foot();
void sip_own(bool fresh, bool last);
void sip_near(const double* place, bool fresh);
}

namespace map_state {

const char kUpdatePattern[] =
    "48 8B C4 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 68 B8 48 81 EC 08 01 "
    "00 00 0F 29 70 A8 0F 29 78 98 44 0F 29 40 88 44 0F 29 88 78 FF FF FF 48 "
    "8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 B8 4D 8B E9 49 8B F8 4C 8B E2 4C 8B "
    "F1 48 8B 75 70 45 33 FF E8 ?? ?? ?? ?? 0F B6 48 50 41 88 8E 01 10 00 00 "
    "49 8B 86 20 0B 00 00 44 39 B8 8C 02 00 00 75 14 49 8B 86 88 00 00 00 44 "
    "38 B8 DC 00 00 00 74 04 32 C0 EB 02 B0 01 49 8B 8E 38 0B 00 00 45 38 BE "
    "34 0B 00 00 74 11 45 38 BE F8 04 00 00 ";

constexpr size_t kMapClosed = 0x4F8;
constexpr size_t kPlayerMatrix = 0x530;
constexpr size_t kMapView = 0x7A0;
constexpr size_t kCameraMatrix = 0x8;
const char kUpdateCall[] = "48 8D 8F ?? ?? ?? ?? 48 8D 87 ?? ?? ?? ?? 48 89 44 24 20 4D 8B CD 4D 8B C7 49 8B D6 E8";
const char kPhotoSync[] = "45 0F B6 96 ?? ?? ?? ?? 45 38 51 50 74 05 41 C6 41 51 01 45 88 51 50";
const char kPinCode[] = "41 0F 11 87 ?? ?? ?? ?? F2 0F 10 45 ?? F2 41 0F 11 87 ?? ?? ?? ?? 48 B8 00 00 00 00 00 00 14 40";
const char kPinnedCode[] = "41 C6 87 ?? ?? ?? ?? 01";
const char kDrawCall[] = "BA ?? ?? ?? ?? 41 B8 ?? ?? ?? ?? 38 9F F8 04 00 00 44 0F 44 C2 4C 03 C7 48 89 44 24 28 89 4C 24 20 4C 8B CE 48 8B 5C 24 48 48 8B D3 48 8B CF E8";
constexpr size_t kPinReach = 0x80;
constexpr size_t kStateMost = 0x1200;
size_t g_photo = 0;
size_t g_pin = 0, g_pinned = 0;
size_t g_open_view = 0;

using UpdateFn = void (*)(void*, void*, void*, void*, void*);
UpdateFn g_original = nullptr;
double g_speed_x = 0, g_speed_z = 0;
ULONGLONG g_speed_ms = 0;

bool sound(const double* m)
{
    bool ok = true;
    for (int i = 0; i < 16; ++i) ok = ok && std::isfinite(m[i]);
    ok = ok && m[3] == 0.0 && m[7] == 0.0 && m[11] == 0.0 && m[15] == 1.0;
    ok = ok && std::fabs(m[12]) < 1.0e6 && std::fabs(m[13]) < 1.0e6 && std::fabs(m[14]) < 1.0e6;
    for (int row = 0; ok && row < 3; ++row) {
        double len2 = m[row * 4] * m[row * 4] + m[row * 4 + 1] * m[row * 4 + 1] + m[row * 4 + 2] * m[row * 4 + 2];
        ok = len2 > 0.98 && len2 < 1.02;
    }
    return ok;
}

void capture(const uint8_t* state, const uint8_t* camera)
{
    double m[16], look[16], map_view[16];
    memcpy(m, state + kPlayerMatrix, sizeof(m));
    memcpy(map_view, state + kMapView, sizeof(map_view));
    bool closed = state[kMapClosed] != 0;
    bool photo = g_photo && state[g_photo] == 1;
    bool ok = sound(m);
    bool have_look = false;
    double pin[3] = {};
    bool pinned = g_pin && state[g_pinned] == 1;
    if (pinned) memcpy(pin, state + g_pin, sizeof(pin));
    pinned = pinned && std::isfinite(pin[0]) && std::isfinite(pin[2]) && std::fabs(pin[0]) < 1.0e5 && std::fabs(pin[2]) < 1.0e5;
    if (camera) {
        memcpy(look, camera + kCameraMatrix, sizeof(look));
        have_look = sound(look) && look[8] * look[8] + look[10] * look[10] > 0.04;
    }

    Lock lock(g_lock);
    g_player.seen_ms = GetTickCount64();
    g_player.valid = ok;
    g_player.map_open = !closed;
    g_player.photo = photo;
    memcpy(g_player.map_view, map_view, sizeof(map_view));
    g_player.pinned = pinned;
    g_player.pin_x = pin[0];
    g_player.pin_z = pin[2];
    if (!ok) return;
    g_player.x = m[12];
    g_player.y = m[13];
    g_player.z = m[14];
    ULONGLONG now = g_player.seen_ms;
    if (g_speed_ms == 0 || now - g_speed_ms > 2000) {
        g_speed_x = m[12], g_speed_z = m[14], g_speed_ms = now;
        g_player.speed = 0;
    } else if (now - g_speed_ms >= 200) {
        double v = std::hypot(m[12] - g_speed_x, m[14] - g_speed_z) * 1000.0 / static_cast<double>(now - g_speed_ms);
        if (v < 400.0) g_player.speed = v;
        g_speed_x = m[12], g_speed_z = m[14], g_speed_ms = now;
    }
    bool untouched = m[0] == 1.0 && m[5] == 1.0 && m[10] == 1.0;
    if (!untouched && m[8] * m[8] + m[10] * m[10] > 0.04) g_player.heading = std::atan2(m[8], m[10]);
    else if (untouched && have_look) g_player.heading = std::atan2(look[8], look[10]);
}

void hook(void* state, void* a, void* b, void* c, void* camera)
{
    g_original(state, a, b, c, camera);
    if (state) capture(static_cast<const uint8_t*>(state), static_cast<const uint8_t*>(camera));
    hold::lens(camera);
    if (state) tipsy::look(static_cast<uint8_t*>(state), static_cast<const uint8_t*>(state)[kMapClosed] != 0 && !(g_photo && static_cast<const uint8_t*>(state)[g_photo] == 1));
    hold::tick();
    item_names::tick();
}

using DrawFn = void (*)(void*, void*, void*, void*, uintptr_t, void*);
DrawFn g_draw = nullptr;

void over_map();

void draw_hook(void* state, void* ctx, void* view, void* d, uintptr_t mode, void* f)
{
    g_draw(state, ctx, view, d, mode, f);
    if (state && view == static_cast<uint8_t*>(state) + g_open_view && static_cast<const uint8_t*>(state)[kMapClosed] == 0) over_map();
}

void find_pin(const uint8_t* begin, const uint8_t* end)
{
    const uint8_t* store = find_once(begin, end, kPinCode);
    uint32_t place = 0, third = 0, flag = 0;
    if (store && static_cast<size_t>(store - begin) > kPinReach) {
        memcpy(&place, store + 4, sizeof(place));
        memcpy(&third, store + 18, sizeof(third));
        std::vector<const uint8_t*> set = find_all(store - kPinReach, store, kPinnedCode);
        if (set.size() == 1) memcpy(&flag, set[0] + 3, sizeof(flag));
    }
    if (flag == 0 || third != place + 16 || place + 24 > kStateMost || flag >= kStateMost) {
        slog("routes: the game's own map waypoint wasn't found, so no way is drawn to it");
        return;
    }
    g_pinned = flag;
    g_pin = place;
    slog("routes: a way is drawn to your own map waypoint too (+0x%x, +0x%x)", flag, place);
}

void find_draw(const uint8_t* begin, const uint8_t* end)
{
    const uint8_t* call = find_once(begin, end, kDrawCall);
    const uint8_t* target = nullptr;
    uint32_t open = 0;
    if (call) {
        size_t lead = parse_pattern(kDrawCall).bytes.size();
        int32_t rel = 0;
        memcpy(&rel, call + lead, sizeof(rel));
        target = call + lead + 4 + rel;
        memcpy(&open, call + 1, sizeof(open));
        if (target < begin || target >= end || open >= kStateMost) target = nullptr;
    }
    g_open_view = open;
    if (!target || !g_api->hook(g_mod, const_cast<uint8_t*>(target), reinterpret_cast<void*>(&draw_hook), reinterpret_cast<void**>(&g_draw), "map drawing") || !g_draw) {
        slog("routes: the game's map drawing wasn't found, so the ways on the big map lie over the chat");
        return;
    }
    slog("routes: the ways on the big map are drawn under the chat (map drawing at game+0x%llx)", game_offset(target));
}

bool setup(const uint8_t* begin, const uint8_t* end)
{
    const uint8_t* target = find_once(begin, end, kUpdatePattern);
    if (!target) {
        slog("minimap: the game's map code wasn't found, so this game version isn't supported yet");
        return false;
    }
    if (!g_api->hook(g_mod, const_cast<uint8_t*>(target), reinterpret_cast<void*>(&hook), reinterpret_cast<void**>(&g_original), "map update") ||
        !g_original) {
        slog("minimap: the hook on the game's map code failed");
        return false;
    }
    slog("minimap: the game's map code is at game+0x%llx", game_offset(target));
    uint32_t holder = 0, flag = 0;
    int calls = 0;
    for (const uint8_t* at : find_all(begin, end, kUpdateCall)) {
        int32_t rel = 0;
        memcpy(&rel, at + 29, sizeof(rel));
        if (at + 33 + rel != target) continue;
        memcpy(&holder, at + 3, sizeof(holder));
        ++calls;
    }
    const uint8_t* sync = find_once(begin, end, kPhotoSync);
    if (sync) memcpy(&flag, sync + 4, sizeof(flag));
    if (calls == 1 && sync && flag > holder && flag - holder < 0x4000) {
        g_photo = flag - holder;
        slog("minimap: hidden in photo mode (the game's photo mode mark is at +0x%zx)", g_photo);
    } else {
        slog("minimap: the game's photo mode mark wasn't found, so the minimap stays in photo mode");
    }
    find_pin(begin, end);
    find_draw(begin, end);
    return true;
}

}

namespace hello {

#ifdef ROADWORKS_CLIENT_BETA
const char kTopic[] = "roadworks_client_beta.hello";
const char kResult[] = "roadworks_client_beta.net.result";
#else
const char kTopic[] = "roadworks_client.hello";
const char kResult[] = "roadworks_client.net.result";
#endif
const uint8_t kFormat = 1;
const uint8_t kDrawsMapRoutes = 1;
const uint8_t kDrawsPartyRoutes = 2;
const ULONGLONG kAgainMs = 30000;
const ULONGLONG kRetryMs = 3000;

swml_peer g_told{};
uint8_t g_told_flags = 0xFF;
ULONGLONG g_told_ms = 0;
swml_handle g_operation = 0;
swml_handle g_handle = 0;
int g_said = 0;

void tell(const swml_peer& peer)
{
    g_core_seen_ms.store(GetTickCount64(), std::memory_order_relaxed);
    if (!g_v2 || !g_v2->network_send) return;
    bool map_routes = true;
    {
        Lock lock(g_lock);
        map_routes = g_settings.map_routes;
    }
    uint8_t flags = map_routes ? kDrawsMapRoutes | kDrawsPartyRoutes : 0;
    ULONGLONG now = GetTickCount64();
    if (memcmp(&peer, &g_told, sizeof(peer)) == 0 && flags == g_told_flags && now - g_told_ms < kAgainMs) return;
    uint8_t payload[2] = {kFormat, flags};
    swml_handle operation = 0;
    if (g_v2->network_send(g_mod, &peer, kTopic, payload, sizeof(payload), &operation) != SWML_OK) return;
    g_told = peer;
    g_told_flags = flags;
    g_told_ms = now;
    g_operation = operation;
}

void on_result(const swml_event* event, void*)
{
    if (!event || !event->data || event->data_size < sizeof(swml_network_result)) return;
    auto result = static_cast<const swml_network_result*>(event->data);
    if (result->operation != g_operation) return;
    if (result->result == SWML_OK) {
        if (g_said != 1) slog("hello: the server was told that this game draws the way to a job on the big map itself");
        g_said = 1;
        return;
    }
    if (g_said != 2) slog("hello: the message to the server could not be sent (%d), trying again", result->result);
    g_said = 2;
    ULONGLONG now = GetTickCount64();
    g_told_ms = now > kAgainMs - kRetryMs ? now - (kAgainMs - kRetryMs) : 0;
}

void setup()
{
    if (g_v2) g_v2->subscribe(g_mod, kResult, &on_result, nullptr, &g_handle);
}

}

namespace season {

const char kTopic[] = "roadworks_core.season";

const char kUpdatePattern[] =
    "48 89 5C 24 10 4C 89 4C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 81 EC "
    "80 00 00 00 0F 29 74 24 70 0F 29 7C 24 60 49 8B F9 49 8B D8 4C 8B EA 48 "
    "8B E9 45 69 50 18 8A 12 00 00 45 03 50 04 ";

const char kStorePattern[] =
    "F3 0F 59 05 ?? ?? ?? ?? F3 0F 5C 05 ?? ?? ?? ?? E8 ?? ?? ?? ?? F3 0F 10 "
    "3D ?? ?? ?? ?? F3 0F 59 C7 F3 0F 58 C7 F3 0F 11 85 B0 00 00 00 ";

const char kAirPattern[] =
    "48 8B C4 48 89 58 10 57 48 83 EC 50 F2 0F 10 02 41 0F B6 D8 F2 0F 10 4A "
    "10 4C 8D 40 08 F3 0F 10 99 AC 00 00 00 48 8B FA 66 0F 5A C0 48 8D 50 D8 "
    "66 0F 5A C9 F3 0F 11 40 08 F3 0F 10 81 B4 00 00 00 F3 0F 11 48 0C F3 0F "
    "10 89 B0 00 00 00 ";

const char kSamplePattern[] =
    "48 8B C4 53 56 57 41 56 48 81 EC D8 00 00 00 F2 41 0F 10 00 4D 8B F0 F2 "
    "41 0F 10 48 10 48 8B DA F3 0F 10 91 B4 00 00 00 48 8D 54 24 3C F3 0F 10 "
    "A1 B0 00 00 00 48 8B F9 F3 0F 10 99 AC 00 00 00 ";

constexpr size_t kSeason = 0xB0;
constexpr ULONGLONG kFreshMs = 30000;

std::atomic<uint32_t> g_bits{0};
std::atomic<ULONGLONG> g_received_ms{0};
std::atomic<bool> g_following{false};

using UpdateFn = uintptr_t (*)(void*, void*, void*, void*, void*, void*, void*, void*);
using AirFn = float (*)(void*, const double*, uint8_t);
using SampleFn = uintptr_t (*)(void*, void*, void*, uintptr_t);
UpdateFn g_update = nullptr;
AirFn g_air = nullptr;
SampleFn g_sample = nullptr;

inline void apply(void* weather)
{
    if (!weather || !g_server_temperature.load(std::memory_order_relaxed)) return;
    ULONGLONG at = g_received_ms.load(std::memory_order_relaxed);
    if (!at || GetTickCount64() - at > kFreshMs) return;
    uint32_t bits = g_bits.load(std::memory_order_relaxed);
    memcpy(static_cast<uint8_t*>(weather) + kSeason, &bits, sizeof(bits));
}

uintptr_t update_hook(void* weather, void* a, void* b, void* c, void* d, void* e, void* f, void* g)
{
    uintptr_t result = g_update(weather, a, b, c, d, e, f, g);
    apply(weather);
    return result;
}

float air_hook(void* weather, const double* position, uint8_t flag)
{
    apply(weather);
    return g_air(weather, position, flag);
}

uintptr_t sample_hook(void* weather, void* out, void* position, uintptr_t flag)
{
    apply(weather);
    return g_sample(weather, out, position, flag);
}

void on_message(const swml_event* event, void*)
{
    if (!event || !event->data || event->data_size < offsetof(swml_network_message, data)) return;
    const swml_network_message* message = static_cast<const swml_network_message*>(event->data);
    if (message->data_size < sizeof(float) || message->data_size > SWML_NET_MAX_PAYLOAD) return;
    if (offsetof(swml_network_message, data) + message->data_size > event->data_size) return;
    float value = 0;
    memcpy(&value, message->data, sizeof(value));
    if (!std::isfinite(value) || value < -3.0f || value > 3.0f) return;
    hello::tell(message->peer);
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    g_bits.store(bits, std::memory_order_relaxed);
    g_received_ms.store(GetTickCount64(), std::memory_order_relaxed);
    if (!g_following.exchange(true)) {
        float celsius = 0;
        if (message->data_size >= 2 * sizeof(float)) memcpy(&celsius, message->data + sizeof(float), sizeof(celsius));
        if (message->data_size >= 2 * sizeof(float) && std::isfinite(celsius)) slog("season: following the server, %.1f C in the play area", celsius);
        else slog("season: following the server");
    }
}

void check_fresh()
{
    ULONGLONG at = g_received_ms.load(std::memory_order_relaxed);
    if (at && GetTickCount64() - at > kFreshMs && g_following.exchange(false)) slog("season: the server sends no season any more, back to the game's own");
}

bool setup(const uint8_t* begin, const uint8_t* end)
{
    if (!g_v2) {
        slog("season: this SWML has no messages between server and players");
        return false;
    }
    const uint8_t* update = find_once(begin, end, kUpdatePattern);
    const uint8_t* store = find_once(begin, end, kStorePattern);
    const uint8_t* air = find_once(begin, end, kAirPattern);
    const uint8_t* sample = find_once(begin, end, kSamplePattern);
    if (!update || !store || !air || !sample || store < update || store > update + 0x400) {
        slog("season: the game's weather code wasn't found, so this game version isn't supported yet");
        return false;
    }
    swml_handle subscription = 0;
    swml_result r = g_v2->subscribe(g_mod, kTopic, &on_message, nullptr, &subscription);
    if (r != SWML_OK) {
        slog("season: could not listen for %s (%d)", kTopic, r);
        return false;
    }
    bool ok = g_api->hook(g_mod, const_cast<uint8_t*>(update), reinterpret_cast<void*>(&update_hook), reinterpret_cast<void**>(&g_update), "weather update") && g_update;
    ok = ok && g_api->hook(g_mod, const_cast<uint8_t*>(air), reinterpret_cast<void*>(&air_hook), reinterpret_cast<void**>(&g_air), "air temperature") && g_air;
    ok = ok && g_api->hook(g_mod, const_cast<uint8_t*>(sample), reinterpret_cast<void*>(&sample_hook), reinterpret_cast<void**>(&g_sample), "weather sample") && g_sample;
    if (!ok) {
        slog("season: a hook on the game's weather code failed");
        return false;
    }
    slog("season: the game's weather code is at game+0x%llx, game+0x%llx and game+0x%llx", game_offset(update), game_offset(air), game_offset(sample));
    return true;
}

}

namespace waypoints {

const char kTopic[] = "roadworks_core.waypoints";
const ULONGLONG kFreshMs = 10000;
const size_t kEach = 12;

swml_handle g_handle = 0;
SRWLOCK g_marks_lock = SRWLOCK_INIT;
minimap::Mark g_marks[minimap::kMaxMarks];
int g_count = 0;
ULONGLONG g_received_ms = 0;
std::atomic<bool> g_said{false};

void on_message(const swml_event* event, void*)
{
    if (!event || !event->data || event->data_size < offsetof(swml_network_message, data)) return;
    auto message = static_cast<const swml_network_message*>(event->data);
    if (message->data_size < 1 || message->data_size > SWML_NET_MAX_PAYLOAD) return;
    if (offsetof(swml_network_message, data) + message->data_size > event->data_size) return;
    size_t count = message->data[0];
    if (count > static_cast<size_t>(minimap::kMaxMarks) || message->data_size != 1 + count * kEach) return;
    minimap::Mark marks[minimap::kMaxMarks];
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* at = message->data + 1 + i * kEach;
        float x = 0, z = 0;
        memcpy(&x, at, 4);
        memcpy(&z, at + 4, 4);
        if (!std::isfinite(x) || !std::isfinite(z) || std::fabs(x) > 1e6f || std::fabs(z) > 1e6f) return;
        marks[i].x = x;
        marks[i].z = z;
        marks[i].r = at[8];
        marks[i].g = at[9];
        marks[i].b = at[10];
    }
    hello::tell(message->peer);
    {
        Lock lock(g_marks_lock);
        for (size_t i = 0; i < count; ++i) g_marks[i] = marks[i];
        g_count = static_cast<int>(count);
        g_received_ms = GetTickCount64();
    }
    if (count > 0 && !g_said.exchange(true)) slog("waypoints: the server sends where your job is");
}

int current(minimap::Mark* out)
{
    Lock lock(g_marks_lock);
    if (g_count == 0 || GetTickCount64() - g_received_ms > kFreshMs) return 0;
    for (int i = 0; i < g_count; ++i) out[i] = g_marks[i];
    return g_count;
}

bool setup()
{
    if (!g_v2) return false;
    swml_result r = g_v2->subscribe(g_mod, kTopic, &on_message, nullptr, &g_handle);
    if (r != SWML_OK) {
        slog("waypoints: could not listen for %s (%d)", kTopic, r);
        return false;
    }
    return true;
}

}

namespace minimap_choice {

int of(const Settings& s) { return !s.enabled ? 0 : (s.corner & 1) ? 2 : 1; }
const char* name(int c) { return c == 0 ? "Disabled" : c == 1 ? "Left" : "Right"; }

int current()
{
    Lock lock(g_lock);
    return of(g_settings);
}

int take(int next)
{
    Lock lock(g_lock);
    if (next != 0) g_settings.corner = (g_settings.corner & 2) | (next == 2 ? 1 : 0);
    g_settings.enabled = next != 0;
    return g_settings.corner;
}

bool can_save() { return g_v3 && g_v3->size >= offsetof(swml_api_v3, setting_write) + sizeof(void*) && g_v3->setting_write; }

swml_result save(int next, int corner)
{
    const wchar_t* names[4] = {L"Top left", L"Top right", L"Bottom left", L"Bottom right"};
    swml_result r = g_v3->setting_write(g_mod, L"minimap", L"enabled", next != 0 ? L"1" : L"0");
    if (r == SWML_OK && next != 0) r = g_v3->setting_write(g_mod, L"minimap", L"corner", names[corner & 3]);
    return r;
}

}

namespace game_rtti {

uintptr_t g_base = 0, g_linked = 0;
const uint8_t *g_text_b = nullptr, *g_text_e = nullptr, *g_rdata_b = nullptr, *g_rdata_e = nullptr, *g_data_b = nullptr, *g_data_e = nullptr;

bool setup(uintptr_t base)
{
    g_base = base;
    if (!image_section(base, ".text", g_text_b, g_text_e) || !image_section(base, ".rdata", g_rdata_b, g_rdata_e) ||
        !image_section(base, ".data", g_data_b, g_data_e))
        return false;
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    g_linked = static_cast<uintptr_t>(nt->OptionalHeader.ImageBase);
    return true;
}

uintptr_t here(uintptr_t stored) { return stored - g_linked + g_base; }

bool in_code(const uint8_t* at) { return at >= g_text_b && at < g_text_e; }

const uint8_t* vtable(const char* type)
{
    size_t n = strlen(type) + 1;
    if (static_cast<size_t>(g_data_e - g_data_b) < n + 16) return nullptr;
    const uint8_t* name = nullptr;
    int names = 0;
    const uint8_t* last = g_data_e - n;
    for (const uint8_t* at = g_data_b + 16; at <= last; ++at) {
        at = static_cast<const uint8_t*>(memchr(at, type[0], static_cast<size_t>(last - at) + 1));
        if (!at) break;
        if (memcmp(at, type, n) == 0) {
            name = at;
            ++names;
        }
    }
    if (names != 1) return nullptr;
    uint32_t descriptor = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(name) - 16 - g_base);
    const uint8_t* locator = nullptr;
    int locators = 0;
    for (const uint8_t* at = g_rdata_b; at + 24 <= g_rdata_e; at += 4) {
        uint32_t v[6];
        memcpy(v, at, sizeof(v));
        if (v[0] == 1 && v[1] == 0 && v[3] == descriptor && v[5] == static_cast<uint32_t>(reinterpret_cast<uintptr_t>(at) - g_base)) {
            locator = at;
            ++locators;
        }
    }
    if (locators != 1) return nullptr;
    const uint8_t* table = nullptr;
    int tables = 0;
    for (const uint8_t* at = g_rdata_b; at + 16 <= g_rdata_e; at += 8) {
        uintptr_t v = 0;
        memcpy(&v, at, sizeof(v));
        if (here(v) == reinterpret_cast<uintptr_t>(locator)) {
            table = at + 8;
            ++tables;
        }
    }
    return tables == 1 ? table : nullptr;
}

const char* class_of(const void* object)
{
    uintptr_t table = 0;
    memcpy(&table, object, sizeof(table));
    if ((table & 7) || table < reinterpret_cast<uintptr_t>(g_rdata_b) + 8 || table + 8 > reinterpret_cast<uintptr_t>(g_rdata_e)) return nullptr;
    uintptr_t locator = 0;
    memcpy(&locator, reinterpret_cast<const void*>(table - 8), sizeof(locator));
    locator = here(locator);
    if ((locator & 3) || locator < reinterpret_cast<uintptr_t>(g_rdata_b) || locator + 24 > reinterpret_cast<uintptr_t>(g_rdata_e)) return nullptr;
    uint32_t v[6];
    memcpy(v, reinterpret_cast<const void*>(locator), sizeof(v));
    if (v[0] != 1) return nullptr;
    const uint8_t* name = reinterpret_cast<const uint8_t*>(g_base + v[3]) + 16;
    if (name < g_data_b || name >= g_data_e) return nullptr;
    if (!memchr(name, 0, std::min<size_t>(static_cast<size_t>(g_data_e - name), 256))) return nullptr;
    return reinterpret_cast<const char*>(name);
}

}

namespace item_names {

struct Text {
    const char* key;
    char* data;
    uint32_t size;
    uint32_t room;
};

struct Copy {
    char* data;
    uint32_t size;
    uint32_t room;
};

struct Swap {
    const char* from;
    const char* to;
    const char* older;
    int32_t only = 0;
    bool shared = false;
    const uint8_t* key = nullptr;
    Text* text = nullptr;
    uint32_t id = 0;
    std::string kept;
    bool swapped = false;
    Copy* copy = nullptr;
    std::string copy_kept;
    bool copy_swapped = false;
};

Swap g_swaps[] = {
    {"C-4 Explosive", "Traffic Cone", "C4 Explosive"},
    {"Dog Whistle", "Knife", nullptr},
    {"[$[action_equipment_use]] Use whistle", "[$[action_equipment_use]] Use knife", nullptr},
    {"Uranium Ingot", "Wheat", nullptr},
    {"Flaregun Ammo", "Beer", nullptr, kBeerFlare},
    {"[$[action_equipment_use]] Reload flaregun", "[$[action_equipment_use]] Drink", nullptr, kBeerFlare},
    {"SMG Ammo", "Beer", nullptr, kBeerSmg},
    {"[$[action_equipment_use]] Reload", "[$[action_equipment_use]] Drink", nullptr, kBeerSmg, true},
    {"Flaregun Ammo", "Beer 6 Pack", nullptr, kPack},
    {"[$[action_equipment_use]] Reload flaregun", "[$[action_equipment_use]] Put down", nullptr, kPack},
    {"C-4 Detonator", "Breathalyzer", "C4 Detonator", kMeter},
    {"[$[action_equipment_use]] Detonate", "[$[action_equipment_use]] Test", nullptr, kMeter},
};
bool g_ready = false;
ULONGLONG g_tick_ms = 0;
int g_said = 0;

const uint8_t* find_text(const char* text)
{
    size_t n = strlen(text) + 1;
    const uint8_t *b = game_rtti::g_rdata_b, *e = game_rtti::g_rdata_e;
    if (!b || static_cast<size_t>(e - b) < n + 1) return nullptr;
    const uint8_t* found = nullptr;
    const uint8_t* last = e - n;
    for (const uint8_t* at = b + 1; at <= last; ++at) {
        at = static_cast<const uint8_t*>(memchr(at, text[0], static_cast<size_t>(last - at) + 1));
        if (!at) break;
        if (at[-1] != 0 || memcmp(at, text, n) != 0) continue;
        if (found) return nullptr;
        found = at;
    }
    return found;
}

const uint8_t* table_of(const uint8_t* getter)
{
    const uint8_t *b = game_rtti::g_text_b, *e = game_rtti::g_text_e;
    if (getter < b || getter + 0x180 > e) return nullptr;
    for (const uint8_t* at = getter; at < getter + 0x170; ++at) {
        if (at[0] != 0x48 || at[1] != 0x8D || at[2] != 0x05 || at[7] != 0x48 || at[8] != 0x83 || at[9] != 0xC4 || at[11] != 0x5B || at[12] != 0xC3) continue;
        int32_t rel = 0;
        memcpy(&rel, at + 3, 4);
        return at + 7 + rel;
    }
    return nullptr;
}

void setup()
{
    if (!game_rtti::setup(g_api->game_base())) return;
    int keys = 0;
    int all = 0;
    for (Swap& s : g_swaps) {
        if (s.shared) continue;
        ++all;
        s.key = find_text(s.from);
        if (s.key) ++keys;
    }
    const uint8_t *b = game_rtti::g_text_b, *e = game_rtti::g_text_e;
    int found = 0;
    for (const uint8_t* at = b + 5; keys && at + 20 < e; ++at) {
        at = static_cast<const uint8_t*>(memchr(at, 0x4C, static_cast<size_t>(e - 20 - at)));
        if (!at) break;
        if (at[1] != 0x8D || at[2] != 0x05 || at[7] != 0xBA || at[12] != 0x48 || at[13] != 0x8B || at[14] != 0xC8 || at[15] != 0xE8 || at[-5] != 0xE8) continue;
        int32_t rel = 0, call = 0;
        uint32_t id = 0;
        memcpy(&rel, at + 3, 4);
        memcpy(&id, at + 8, 4);
        memcpy(&call, at - 4, 4);
        const uint8_t* target = at + 7 + rel;
        for (Swap& s : g_swaps) {
            if (s.key != target || s.text || id > 0x10000) continue;
            const uint8_t* table = table_of(at + call);
            if (!table || table < game_rtti::g_data_b || table + (static_cast<size_t>(id) + 1) * sizeof(Text) > game_rtti::g_data_e) continue;
            s.text = reinterpret_cast<Text*>(const_cast<uint8_t*>(table) + static_cast<size_t>(id) * sizeof(Text));
            s.id = id;
            ++found;
        }
    }
    g_ready = found > 0;
    if (found == all) slog("names: the game's texts for the knife, beer, wheat and the traffic cone are found");
    else slog("names: %d of the game's %d texts for the knife, beer, wheat and the traffic cone are found, the others stay as they are", found, all);
    int copies = 0;
    static const uint8_t kName[] = {0x48, 0x8B, 0xD8, 0x8B, 0x50, 0x0C, 0x48, 0x8D, 0x0D};
    static const uint8_t kHint[] = {0x90, 0x48, 0x8B, 0xD0, 0x48, 0x8D, 0x0D};
    for (const uint8_t* at = b; found && at + 40 < e; ++at) {
        at = static_cast<const uint8_t*>(memchr(at, 0xBA, static_cast<size_t>(e - 40 - at)));
        if (!at) break;
        if (at[5] != 0x48 || at[6] != 0x8D) continue;
        uint32_t id = 0;
        memcpy(&id, at + 1, 4);
        for (Swap& s : g_swaps) {
            if (!s.text || s.copy || s.id != id) continue;
            for (const uint8_t* call = at + 8; call <= at + 10 && !s.copy; ++call) {
                if (*call != 0xE8) continue;
                const uint8_t* lea = nullptr;
                if (memcmp(call + 5, kName, sizeof(kName)) == 0) lea = call + 5 + sizeof(kName) - 3;
                else if (memcmp(call + 5, kHint, sizeof(kHint)) == 0) lea = call + 5 + sizeof(kHint) - 3;
                if (!lea) continue;
                int32_t rel = 0;
                memcpy(&rel, lea + 3, 4);
                const uint8_t* target = lea + 7 + rel;
                if (target < game_rtti::g_data_b || target + sizeof(Copy) > game_rtti::g_data_e || (reinterpret_cast<uintptr_t>(target) & 7) != 0) continue;
                s.copy = reinterpret_cast<Copy*>(const_cast<uint8_t*>(target));
                ++copies;
            }
        }
    }
    if (copies) slog("names: the game's item list is found too, %d of its texts", copies);
    else if (found) slog("names: the game's item list wasn't found, so an item in the hand keeps the game's own name");
}

void rows(uint8_t* table, size_t row)
{
    for (Swap& s : g_swaps)
        if (s.only == kBeerSmg || s.only == kMeter || s.only == kPack) s.copy = reinterpret_cast<Copy*>(table + row * static_cast<size_t>(s.only == kPack ? kBeerFlare : s.only) + (s.from[0] == '[' ? 0x20 : 0));
}

void apply(Swap& s, bool want)
{
    Text* t = s.text;
    if (!t || t->key != reinterpret_cast<const char*>(s.key) || !t->data || t->size > 4096 || t->room < t->size) return;
    size_t n = strlen(s.to);
    bool ours = t->size == n && memcmp(t->data, s.to, n) == 0;
    if (want) {
        if (ours) return;
        if (t->room < n + 1) return;
        s.kept.assign(t->data, t->size);
        memcpy(t->data, s.to, n + 1);
        t->size = static_cast<uint32_t>(n);
        s.swapped = true;
        if (g_said != 1) slog("names: the knife, beer, wheat and the traffic cone have their own names on this server");
        g_said = 1;
        return;
    }
    if (!s.swapped) return;
    s.swapped = false;
    if (!ours || t->room < s.kept.size() + 1) return;
    memcpy(t->data, s.kept.c_str(), s.kept.size() + 1);
    t->size = static_cast<uint32_t>(s.kept.size());
    if (g_said != 2) slog("names: back to the game's own item names");
    g_said = 2;
}

bool reads(const Copy* c, const char* text, size_t n)
{
    return text && c->size == n && memcmp(c->data, text, n) == 0;
}

bool sound(const Copy* c, const char* text)
{
    __try {
        return c->data && c->room <= 4096 && c->size < c->room && reads(c, text, strlen(text));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void apply_copy(Swap& s, bool want)
{
    Copy* c = s.copy;
    if (!c) return;
    if (want && s.older && !s.copy_swapped && !sound(c, s.to) && !sound(c, s.from) && !sound(c, s.older)) {
        Copy* name = c - 2;
        if (reinterpret_cast<const uint8_t*>(name) >= game_rtti::g_data_b && (sound(name, s.older) || sound(name, s.from))) {
            s.copy = c = name;
            slog("names: the traffic cone's name in the game's item list is one place before the one its code points at");
        }
    }
    if (!c->data || c->room > 4096 || c->size >= c->room) return;
    size_t n = strlen(s.to);
    bool ours = reads(c, s.to, n);
    if (want) {
        if (ours || c->room < n + 1) return;
        bool known = reads(c, s.from, strlen(s.from)) || (s.older && reads(c, s.older, strlen(s.older))) || (s.swapped && reads(c, s.kept.c_str(), s.kept.size()));
        if (!known) return;
        s.copy_kept.assign(c->data, c->size);
        memcpy(c->data, s.to, n + 1);
        c->size = static_cast<uint32_t>(n);
        s.copy_swapped = true;
        return;
    }
    if (!s.copy_swapped) return;
    s.copy_swapped = false;
    if (!ours || c->room < s.copy_kept.size() + 1) return;
    memcpy(c->data, s.copy_kept.c_str(), s.copy_kept.size() + 1);
    c->size = static_cast<uint32_t>(s.copy_kept.size());
}

void tick()
{
    if (!g_ready) return;
    ULONGLONG now = GetTickCount64();
    if (now - g_tick_ms < 500) return;
    g_tick_ms = now;
    bool want = g_items.load(std::memory_order_relaxed) && on_roadworks();
    for (bool ours : {false, true})
        for (Swap& s : g_swaps) {
            if ((want && item_here(s.only)) != ours) continue;
            apply(s, ours);
            apply_copy(s, ours);
        }
}

}

namespace knife {
void drink(bool fresh);
}

namespace beer {

const int32_t kRounds = 4;
const uint32_t kSlots = 11;
const double kFine = 1.0, kFull = 6.0, kMost = 12.0, kSoberMs = 60000.0;
const ULONGLONG kSipMs = 1000;
const ULONGLONG kTakenMs = 3000, kStackedMs = 1500;

struct Held {
    bool here = false, used = false;
    int32_t left = 0;
    ULONGLONG stacked_ms = 0;
};

Held g_held[kSlots];
SRWLOCK g_beer_lock = SRWLOCK_INIT;
double g_sips = 0;
ULONGLONG g_at_ms = 0, g_sip_ms = 0;
std::atomic<int> g_said{0};
std::atomic<double> g_level{0.0};
std::atomic<ULONGLONG> g_level_ms{0};

bool is(int32_t id) { return id != 0 && id == g_beer_item.load(std::memory_order_relaxed); }

double level() { return GetTickCount64() < g_level_ms.load(std::memory_order_relaxed) + 1500 ? g_level.load(std::memory_order_relaxed) : 0.0; }

double sober(ULONGLONG now)
{
    if (g_at_ms && now > g_at_ms) g_sips = std::max(0.0, g_sips - static_cast<double>(now - g_at_ms) / kSoberMs);
    g_at_ms = now;
    return g_sips;
}

void sip(ULONGLONG now, bool fresh, bool last)
{
    {
        Lock lock(g_beer_lock);
        if (g_sip_ms && now - g_sip_ms < kSipMs) return;
        sober(now);
        g_sip_ms = now;
        g_sips = std::min(kMost, g_sips + 1.0);
    }
    if (g_items.load(std::memory_order_relaxed) && on_roadworks()) {
        knife::drink(fresh);
        hold::sip_own(fresh, last);
    }
    if (g_said.exchange(1) == 0) slog("beer: a sip is counted");
}

void watch(uint32_t slot, int32_t id, int32_t left, bool used)
{
    if (slot >= kSlots) return;
    Held& was = g_held[slot];
    if (!is(id)) {
        was.here = false;
        was.stacked_ms = 0;
        return;
    }
    ULONGLONG now = GetTickCount64();
    if (was.here) {
        bool pressed = used && !was.used && was.left > 0;
        if (left > was.left) was.stacked_ms = now;
        bool settled = !was.stacked_ms || now - was.stacked_ms > kStackedMs;
        bool taken = left == was.left - 1 && was.left <= kRounds && settled;
        ULONGLONG last = 0;
        {
            Lock lock(g_beer_lock);
            last = g_sip_ms;
        }
        if (pressed || (taken && (!last || now - last > kTakenMs))) sip(now, was.left >= kRounds, was.left <= 1);
    }
    was.here = true;
    was.used = used;
    was.left = left;
}

void clear()
{
    Lock lock(g_beer_lock);
    g_sips = 0;
    g_sip_ms = 0;
}

double strength()
{
    Lock lock(g_beer_lock);
    return std::clamp((sober(GetTickCount64()) - kFine) / (kFull - kFine), 0.0, 1.0);
}

}

namespace item_icon {

struct Item {
    int32_t id;
    int32_t state;
    int32_t kind;
    uint8_t used;
};

struct Name {
    char* data;
    uint32_t len;
    uint32_t cap;
};

using SlotFn = void* (*)(void*, void*, uint32_t, const Item*);
using IconFn = Name* (*)(Name*, uint32_t, uint32_t);

const char kSlot[] =
    "48 8B C4 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 68 B8 48 81 EC 08 01 00 00 0F 29 70 A8 0F 29 78 98 44 0F 29 40 88 44 0F 29 88 78 FF FF FF 44 0F 29 "
    "90 68 FF FF FF 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 A8 4D 8B E9 41 8B F8 4C 8B FA";
const char kIconCall[] = "44 8B C7 41 8B 55 00 48 8D 4C 24 28 E8";
const char kIcon[] =
    "48 89 5C 24 10 48 89 6C 24 18 48 89 4C 24 08 56 57 41 56 48 83 EC 30 41 8B D8 8B F2 48 8B F9 33 ED 89 6C 24 20 B9 04 00 00 00 65 48 8B 04 25 58 00 00 00";
const int32_t kOreItem = 28;
const int32_t kCrop = 11;
const char kTile[] = "item_ap_ammo";

SlotFn g_slot = nullptr;
IconFn g_icon = nullptr;
std::atomic<const Item*> g_item{nullptr};
std::atomic<bool> g_said{false};

void* slot_hook(void* bar, void* owner, uint32_t slot, const Item* item)
{
    if (item && g_items.load(std::memory_order_relaxed) && on_roadworks()) beer::watch(slot, item->id, item->kind, beer::is(item->id) && item->used != 0);
    g_item.store(item, std::memory_order_relaxed);
    void* result = g_slot(bar, owner, slot, item);
    g_item.store(nullptr, std::memory_order_relaxed);
    return result;
}

Name* icon_hook(Name* out, uint32_t id, uint32_t slot)
{
    Name* name = g_icon(out, id, slot);
    const Item* item = g_item.load(std::memory_order_relaxed);
    if (!name || !item || static_cast<int32_t>(id) != kOreItem || item->id != kOreItem || item->kind != kCrop) return name;
    if (!g_items.load(std::memory_order_relaxed) || !on_roadworks()) return name;
    const uint32_t n = static_cast<uint32_t>(sizeof(kTile) - 1);
    if (!name->data || name->cap < n + 1) return name;
    memcpy(name->data, kTile, n + 1);
    name->len = n;
    if (!g_said.exchange(true)) slog("icons: wheat in your inventory shows its own icon");
    return name;
}

void setup(const uint8_t* begin, const uint8_t* end)
{
    const uint8_t* slot = find_once(begin, end, kSlot);
    const uint8_t* icon = slot ? call_after(slot, slot + 0x100, begin, end, kIconCall) : nullptr;
    if (!slot || !icon || !starts_with(icon, end, kIcon)) {
        slog("icons: the game's inventory code wasn't found, so wheat keeps the game's own icon in the inventory");
        return;
    }
    if (!g_api->hook(g_mod, const_cast<uint8_t*>(icon), reinterpret_cast<void*>(&icon_hook), reinterpret_cast<void**>(&g_icon), "item icon") || !g_icon) {
        slog("icons: the game's inventory code could not be reached, so wheat keeps the game's own icon in the inventory");
        return;
    }
    if (!g_api->hook(g_mod, const_cast<uint8_t*>(slot), reinterpret_cast<void*>(&slot_hook), reinterpret_cast<void**>(&g_slot), "inventory slot") || !g_slot)
        slog("icons: the game's inventory code could not be reached, so wheat keeps the game's own icon in the inventory");
}

}

namespace knife {

const char kTopic[] = "roadworks_core.stab";
const uint8_t kFormat = 1;
const size_t kSize = 29;
const ULONGLONG kStaleMs = 2000;
const size_t kMost = 8;
const char kSimulationType[] = ".?AUc_game_state_simulation@@";
const char kSceneType[] = ".?AUc_scene@@";
const char kBloodCode[] =
    "48 8B C4 48 89 58 08 48 89 78 10 55 48 8D 68 ?? 48 81 EC ?? ?? 00 00 0F 29 78 E8 44 0F 29 40 D8 44 0F 29 48 C8 44 0F 29 50 B8 44 0F 29 58 A8 44 "
    "0F 28 CA 48 8B F9 F3 0F 10 0D ?? ?? ?? ?? F3 44 0F 5C C9 0F 28 C3 F3 0F 59 05 ?? ?? ?? ?? F3 0F 5C C1 F3 44 0F 5E C8";
const char kHandOver[] =
    "49 8D 94 24 ?? ?? ?? ?? 49 8B 8C 24 ?? ?? ?? ?? 48 83 C1 ?? 48 8D 85 ?? ?? ?? ?? 48 89 44 24 58 48 8D 85 ?? ?? ?? ?? 48 89 44 24 50 41 0F B6 45 "
    "1A 88 44 24 48 41 0F B6 45 19 88 44 24 40 41 0F B6 45 18 88 44 24 38 F3 41 0F 10 45 14 F3 0F 11 44 24 30 41 8B 45 10 89 44 24 28 48 89 54 24 "
    "20 4D 8B CE 4C 8B C6 48 8B D7 E8";
const char kEventsCode[] = "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? B8 ?? ?? 00 00 E8 ?? ?? ?? ?? 48 2B E0";
constexpr size_t kHandOverCall = 0x69;
constexpr size_t kEventsMost = 0x10000;
constexpr size_t kDamageMost = 0x800;

using BloodFn = void (*)(void*, void*, float, float, uint8_t, const double*, const float*, uint8_t);
using EventsFn = uintptr_t (*)(void*, void*, void*, void*, void*, void*);

struct Hit {
    double place[3];
    float way[3];
    float damage;
    ULONGLONG ms;
    ULONGLONG due_ms;
    int bursts;
};

const float kFullBlood = 50.0f, kBloodPerBurst = 7.0f;
const int kBurstsMost = 8;
const ULONGLONG kBurstMs = 50;

BloodFn g_blood = nullptr;
EventsFn g_events = nullptr;
size_t g_holder = 0, g_scene = 0;
SRWLOCK g_hits_lock = SRWLOCK_INIT;
Hit g_hits[kMost];
size_t g_hit_count = 0;
std::atomic<int> g_waiting{0};
std::atomic<bool> g_failed{false};
int g_said = 0;
enum Sound { kStab, kOpen, kSip, kSounds };
const char* const kSoundFiles[kSounds] = {"knife_stab.wav", "beer_open.wav", "beer_sip.wav"};
const double kDrinkGain = 0.8;
const uint32_t kSipLateMs = 280;
const double kNear = 2.0, kFar = 40.0, kDrinkFar = 20.0, kSide = 0.7;
const char kDrinkTopic[] = "roadworks_core.drink";
const size_t kDrinkSize = 14;
const ULONGLONG kOwnMs = 1500;
const uint32_t kSoundMost = 1024 * 1024;

std::atomic<int> g_volume{60};
SRWLOCK g_sound_lock = SRWLOCK_INIT;
std::vector<int16_t> g_samples[kSounds];
uint32_t g_rates[kSounds] = {};
std::vector<uint8_t> g_wave;
std::atomic<int> g_last{-1}, g_sounds{0}, g_left{0}, g_right{0};

uint32_t read32(const uint8_t* at)
{
    uint32_t v = 0;
    memcpy(&v, at, sizeof(v));
    return v;
}

uint16_t read16(const uint8_t* at)
{
    uint16_t v = 0;
    memcpy(&v, at, sizeof(v));
    return v;
}

bool load_sound(int which)
{
    if (!g_v4 || !g_v4->asset_read) return false;
    uint32_t needed = 0;
    swml_result r = g_v4->asset_read(g_mod, kSoundFiles[which], nullptr, 0, &needed);
    if ((r != SWML_OK && r != SWML_BUFFER_SMALL) || needed < 44 || needed > kSoundMost) return false;
    std::vector<uint8_t> file(needed);
    if (g_v4->asset_read(g_mod, kSoundFiles[which], file.data(), needed, &needed) != SWML_OK || needed != file.size()) return false;
    if (memcmp(file.data(), "RIFF", 4) != 0 || memcmp(file.data() + 8, "WAVE", 4) != 0) return false;
    uint16_t channels = 0, bits = 0;
    uint32_t rate = 0;
    size_t at = 12;
    while (at + 8 <= file.size()) {
        uint32_t size = read32(&file[at + 4]);
        if (size > file.size() - at - 8) return false;
        const uint8_t* body = &file[at + 8];
        if (memcmp(&file[at], "fmt ", 4) == 0 && size >= 16) {
            if (read16(body) != 1) return false;
            channels = read16(body + 2);
            rate = read32(body + 4);
            bits = read16(body + 14);
        } else if (memcmp(&file[at], "data", 4) == 0) {
            if (bits != 16 || channels < 1 || channels > 2 || rate < 8000 || rate > 48000) return false;
            size_t frames = size / (2u * channels);
            if (frames < 64) return false;
            std::vector<int16_t> sample(frames);
            for (size_t i = 0; i < frames; ++i) {
                int sum = 0;
                for (uint16_t c = 0; c < channels; ++c) sum += static_cast<int16_t>(read16(body + (i * channels + c) * 2));
                sample[i] = static_cast<int16_t>(sum / channels);
            }
            Lock lock(g_sound_lock);
            g_samples[which].swap(sample);
            g_rates[which] = rate;
            return true;
        }
        at += 8 + size + (size & 1);
    }
    return false;
}

double loudness(double distance, double far_end)
{
    if (distance <= kNear) return 1.0;
    if (distance >= far_end) return 0.0;
    double t = 1.0 - (distance - kNear) / (far_end - kNear);
    return t * t;
}

void play(int which, double gain, double dx, double dz, double heading)
{
    double d = std::hypot(dx, dz), pan = 0;
    if (d > 0.5) pan = std::clamp((dx * std::cos(heading) - dz * std::sin(heading)) / d, -1.0, 1.0) * kSide;
    double left = std::min(1.0, 1.0 - pan) * gain, right = std::min(1.0, 1.0 + pan) * gain;
    Lock lock(g_sound_lock);
    const std::vector<int16_t>& sample = g_samples[which];
    if (sample.empty()) return;
    g_last.store(which, std::memory_order_relaxed);
    g_left.store(static_cast<int>(left * 1000.0), std::memory_order_relaxed);
    g_right.store(static_cast<int>(right * 1000.0), std::memory_order_relaxed);
    g_sounds.fetch_add(1, std::memory_order_relaxed);
#ifndef ROADWORKS_CLIENT_TEST
    PlaySoundW(nullptr, nullptr, 0);
    size_t quiet = which == kSip ? static_cast<size_t>(g_rates[which]) * kSipLateMs / 1000 : 0;
    uint32_t bytes = static_cast<uint32_t>((quiet + sample.size()) * 4);
    g_wave.assign(44 + bytes, 0);
    auto put32 = [&](size_t at, uint32_t v) { memcpy(&g_wave[at], &v, 4); };
    auto put16 = [&](size_t at, uint16_t v) { memcpy(&g_wave[at], &v, 2); };
    memcpy(&g_wave[0], "RIFF", 4);
    put32(4, 36 + bytes);
    memcpy(&g_wave[8], "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, 2);
    put32(24, g_rates[which]);
    put32(28, g_rates[which] * 4);
    put16(32, 4);
    put16(34, 16);
    memcpy(&g_wave[36], "data", 4);
    put32(40, bytes);
    for (size_t i = 0; i < sample.size(); ++i) {
        int16_t l = static_cast<int16_t>(sample[i] * left), r = static_cast<int16_t>(sample[i] * right);
        memcpy(&g_wave[44 + (quiet + i) * 4], &l, 2);
        memcpy(&g_wave[46 + (quiet + i) * 4], &r, 2);
    }
    PlaySoundW(reinterpret_cast<LPCWSTR>(g_wave.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#endif
}

void drink(bool fresh)
{
    double gain = g_volume.load(std::memory_order_relaxed) / 100.0 * kDrinkGain;
    if (gain > 0.01) play(fresh ? kOpen : kSip, gain, 0, 0, 0);
}


bool is(const void* object, const char* type)
{
    const char* name = game_rtti::class_of(object);
    return name && strcmp(name, type) == 0;
}

int spray(void* state, void* options, const Hit* hit)
{
    __try {
        void* simulation = nullptr;
        memcpy(&simulation, static_cast<uint8_t*>(state) + g_holder, sizeof(simulation));
        if (!simulation || !is(simulation, kSimulationType)) return 0;
        void* scene = nullptr;
        memcpy(&scene, static_cast<uint8_t*>(simulation) + g_scene, sizeof(scene));
        if (!scene || !is(scene, kSceneType)) return 0;
        g_blood(static_cast<uint8_t*>(simulation) + g_scene, options, std::min(kFullBlood, hit->damage * 1.5f), 1.0f, 0, hit->place, hit->way, 0);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void flush(void* state, void* options)
{
    Hit hits[kMost];
    size_t count = 0;
    {
        Lock lock(g_hits_lock);
        count = g_hit_count;
        for (size_t i = 0; i < count; ++i) hits[i] = g_hits[i];
        g_hit_count = 0;
        ULONGLONG at = GetTickCount64();
        for (size_t i = 0; i < count; ++i) {
            if (at - hits[i].ms > kStaleMs) continue;
            Hit later = hits[i];
            if (at >= later.due_ms) {
                --later.bursts;
                later.due_ms = at + kBurstMs;
            }
            if (later.bursts > 0) g_hits[g_hit_count++] = later;
        }
        g_waiting.store(static_cast<int>(g_hit_count), std::memory_order_relaxed);
    }
    ULONGLONG now = GetTickCount64();
    for (size_t i = 0; i < count; ++i) {
        if (now - hits[i].ms > kStaleMs || now < hits[i].due_ms) continue;
        int done = spray(state, options, &hits[i]);
        if (done > 0 && g_said != 1) slog("knife: a stab shows the game's own blood");
        if (done == 0 && g_said != 2) slog("knife: the game's scene isn't as this version knows it, so a stab shows no blood");
        if (done < 0) {
            g_failed.store(true, std::memory_order_relaxed);
            slog("knife: the game's blood code failed, so a stab shows no blood from now on");
        }
        g_said = done > 0 ? 1 : 2;
    }
}

uintptr_t events_hook(void* state, void* a, void* b, void* c, void* queue, void* options)
{
    uintptr_t result = g_events(state, a, b, c, queue, options);
    if (g_waiting.load(std::memory_order_relaxed) > 0 && state && options && !g_failed.load(std::memory_order_relaxed)) flush(state, options);
    return result;
}

double play_at(int which, double gain, const double* place, double far_end)
{
    gain *= g_volume.load(std::memory_order_relaxed) / 100.0;
    double dx = 0, dz = 0, heading = 0, away = 0;
    {
        Lock lock(g_lock);
        if (g_player.valid) {
            dx = place[0] - g_player.x, dz = place[2] - g_player.z;
            heading = g_player.heading;
            away = std::sqrt(dx * dx + dz * dz + (place[1] - g_player.y) * (place[1] - g_player.y));
            gain *= loudness(away, far_end);
        }
    }
    if (gain > 0.01) play(which, gain, dx, dz, heading);
    return away;
}

void on_drink(const swml_event* event, void*)
{
    if (!event || !event->data || event->data_size < offsetof(swml_network_message, data)) return;
    const swml_network_message* message = static_cast<const swml_network_message*>(event->data);
    if (message->data_size != kDrinkSize || offsetof(swml_network_message, data) + message->data_size > event->data_size) return;
    if (message->data[0] != kFormat || !g_items.load(std::memory_order_relaxed)) return;
    float v[3];
    memcpy(v, message->data + 2, sizeof(v));
    for (float f : v)
        if (!std::isfinite(f) || std::fabs(f) > 1.0e6f) return;
    hello::tell(message->peer);
    double place[3] = {v[0], v[1], v[2]};
    bool own = false;
    {
        Lock lock(beer::g_beer_lock);
        own = beer::g_sip_ms && GetTickCount64() - beer::g_sip_ms < kOwnMs;
    }
    if (own) {
        Lock lock(g_lock);
        if (g_player.valid && std::hypot(place[0] - g_player.x, place[2] - g_player.z) < 1.5) return;
    }
    hold::sip_near(place, message->data[1] != 0);
    play_at(message->data[1] ? kOpen : kSip, kDrinkGain, place, kDrinkFar);
}

void on_message(const swml_event* event, void*)
{
    if (!event || !event->data || event->data_size < offsetof(swml_network_message, data)) return;
    const swml_network_message* message = static_cast<const swml_network_message*>(event->data);
    if (message->data_size != kSize || offsetof(swml_network_message, data) + message->data_size > event->data_size) return;
    if (message->data[0] != kFormat) return;
    float v[7];
    memcpy(v, message->data + 1, sizeof(v));
    for (float f : v)
        if (!std::isfinite(f)) return;
    if (std::fabs(v[0]) > 1.0e6f || std::fabs(v[1]) > 1.0e5f || std::fabs(v[2]) > 1.0e6f) return;
    hello::tell(message->peer);
    Hit hit{};
    for (int i = 0; i < 3; ++i) hit.place[i] = v[i], hit.way[i] = v[3 + i];
    hit.damage = std::clamp(v[6], 1.0f, 100.0f);
    hit.ms = hit.due_ms = GetTickCount64();
    hit.bursts = std::clamp(static_cast<int>(std::ceil(hit.damage / kBloodPerBurst)), 1, kBurstsMost);
    if (g_blood && !g_failed.load(std::memory_order_relaxed)) {
        Lock lock(g_hits_lock);
        if (g_hit_count < kMost) g_hits[g_hit_count++] = hit;
        g_waiting.store(static_cast<int>(g_hit_count), std::memory_order_relaxed);
    }
    play_at(kStab, 1.0, hit.place, kFar);
}

void setup(const uint8_t* begin, const uint8_t* end)
{
    bool opening = load_sound(kOpen), sipping = load_sound(kSip);
    if (!opening || !sipping) slog("beer: a sound could not be read from the mod's files");
    if (!g_v2) return;
    swml_handle handle = 0;
    swml_result r = g_v2->subscribe(g_mod, kDrinkTopic, &on_drink, nullptr, &handle);
    if (r != SWML_OK) slog("beer: could not listen for %s (%d)", kDrinkTopic, r);
    r = g_v2->subscribe(g_mod, kTopic, &on_message, nullptr, &handle);
    if (r != SWML_OK) {
        slog("knife: could not listen for %s (%d)", kTopic, r);
        return;
    }
    bool sound = load_sound(kStab);
    slog(sound ? "knife: a stab is heard" : "knife: the stab sound %s wasn't found among the mod's files, so a stab is silent", kSoundFiles[kStab]);
    const uint8_t* blood = game_rtti::setup(g_api->game_base()) ? find_once(begin, end, kBloodCode) : nullptr;
    const uint8_t* site = nullptr;
    int sites = 0;
    for (const uint8_t* at : find_all(begin, end, kHandOver)) {
        if (!blood || at + kHandOverCall + 5 > end) continue;
        int32_t rel = 0;
        memcpy(&rel, at + kHandOverCall + 1, sizeof(rel));
        const uint8_t* damage = at + kHandOverCall + 5 + rel;
        if (damage < begin || damage + kDamageMost > end) continue;
        bool calls = false;
        for (const uint8_t* call = damage; call + 5 <= damage + kDamageMost && !calls; ++call) {
            if (*call != 0xE8) continue;
            memcpy(&rel, call + 1, sizeof(rel));
            calls = call + 5 + rel == blood;
        }
        if (!calls) continue;
        site = at;
        ++sites;
    }
    const uint8_t* events = nullptr;
    if (sites == 1)
        for (const uint8_t* at : find_all(site > begin + kEventsMost ? site - kEventsMost : begin, site, kEventsCode)) events = at;
    uint32_t holder = 0;
    if (site) memcpy(&holder, site + 12, sizeof(holder));
    if (sites != 1 || !events || holder == 0 || holder > 0x1000000 || site[19] == 0 || site[19] > 0x7F) {
        slog("knife: the game's blood code wasn't found, so a stab shows no blood");
        return;
    }
    g_holder = holder;
    g_scene = site[19];
    g_blood = reinterpret_cast<BloodFn>(const_cast<uint8_t*>(blood));
    if (!g_api->hook(g_mod, const_cast<uint8_t*>(events), reinterpret_cast<void*>(&events_hook), reinterpret_cast<void**>(&g_events), "server events") || !g_events) {
        g_blood = nullptr;
        slog("knife: the game's event code could not be reached, so a stab shows no blood");
        return;
    }
    slog("knife: a stab shows the game's own blood (blood code at game+0x%llx, events at game+0x%llx, scene at +0x%zx +0x%zx)", game_offset(blood),
         game_offset(events), g_holder, g_scene);
}

}

namespace tipsy {

const char kMixCode[] =
    "48 8B C4 48 89 58 08 44 89 48 20 55 56 57 41 54 41 55 41 56 41 57 48 8D 68 ?? 48 81 EC ?? ?? 00 00 0F 29 70 B8 0F 29 78 A8 45 8B E1 4C 8B FA E8 ?? ?? ?? ?? "
    "48 8B F8 48 89 45 ?? E8 ?? ?? ?? ?? 48 89 45 ?? E8 ?? ?? ?? ?? 44 8B F0 44 2B B7";
const char kSendCode[] =
    "48 8B C4 48 89 58 20 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 08 FE FF FF 48 81 EC C0 02 00 00 0F 29 70 B8 0F 29 78 A8 44 0F 29 40 98 44 0F 29 48 88 "
    "48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 70 01 00 00 4D 8B F8 4C 89 44 24 40 48 8B F2 48 89 54 24 68 4C 8B E9";
const char kSendKeys[] = "49 8B 85 38 E3 0C 00 49 39 85 F0 02 00 00 0F 85 ?? ?? 00 00 80 B8 61 1A 00 00 00 74 ?? 0F 10 B0 20 1A 00 00";
const char kSendStick[] = "80 B8 63 1A 00 00 00 74 ?? 0F 10 B0 50 1A 00 00";
const char kPushCode[] = "48 89 5C 24 10 48 89 6C 24 18 56 57 41 56 48 83 EC 30 4C 8B F2 48 8B F1 48 8D 59 18";
const char kLookCode[] = "F3 0F 58 BB 98 0F 00 00 F3 0F 58 B3 9C 0F 00 00 F3 0F 11 BB 98 0F 00 00 F3 0F 11 B3 9C 0F 00 00";
const char kGameType[] = ".?AUc_game_state_simulation@@";
const char kKeysType[] = ".?AUc_client_to_server_request_set_input_buttons@@";
const char kStickType[] = ".?AUc_client_to_server_request_set_input_move@@";
const char kAllType[] = ".?AUc_client_to_server_request_set_input@@";
constexpr size_t kGame = 0xCE338, kKeysNew = 0x1A61, kStickNew = 0x1A63, kMap = 0x2B28, kYaw = 0xF98, kPitch = 0xF9C;
constexpr size_t kEventKeys = 0x10, kEventStick = 0x10, kAllStick = 0x40;
constexpr size_t kRate = 0xC, kFormatAt = 0x334, kChannels = 0x338;
constexpr uint32_t kFloat = 5;

using MixFn = void (*)(void*, void*, const void*, uint32_t);
using SendFn = uintptr_t (*)(void*, void*, void*);
using PushFn = uintptr_t (*)(void*, void*);

MixFn g_mix = nullptr;
SendFn g_send = nullptr;
PushFn g_push = nullptr;
bool g_look = false;
drunk::Sound g_sound;
drunk::Hands g_hands;
std::atomic<DWORD> g_sender{0};
std::atomic<bool> g_heard{false}, g_odd{false}, g_slipped{false};
ULONGLONG g_look_ms = 0;
drunk::Drift g_drift;

bool is(const void* object, const char* type)
{
    const char* name = game_rtti::class_of(object);
    return name && strcmp(name, type) == 0;
}

void mix_hook(void* device, void* out, const void* in, uint32_t frames)
{
    g_mix(device, out, in, frames);
    if (!device || !out) return;
    uint32_t rate = 0, format = 0, channels = 0;
    memcpy(&rate, static_cast<const uint8_t*>(device) + kRate, 4);
    memcpy(&format, static_cast<const uint8_t*>(device) + kFormatAt, 4);
    memcpy(&channels, static_cast<const uint8_t*>(device) + kChannels, 4);
    if (format != kFloat || channels < 1 || channels > 8 || rate < 8000 || rate > 192000) {
        g_odd.store(true, std::memory_order_relaxed);
        return;
    }
    double level = beer::level();
    g_sound.process(static_cast<float*>(out), frames, channels, rate, level);
    if (level > 0) g_heard.store(true, std::memory_order_relaxed);
}

uintptr_t send_hook(void* self, void* a, void* queue)
{
    double level = beer::level();
    if (!self || (level <= 0 && g_hands.slip() == drunk::kNone)) return g_send(self, a, queue);
    uint8_t* game = nullptr;
    memcpy(&game, static_cast<const uint8_t*>(self) + kGame, sizeof(game));
    if (g_hands.step(level, GetTickCount64(), hold::on_foot()) && game && is(game, kGameType)) {
        game[kKeysNew] = 1;
        game[kStickNew] = 1;
        g_slipped.store(true, std::memory_order_relaxed);
    }
    g_sender.store(GetCurrentThreadId(), std::memory_order_relaxed);
    uintptr_t result = g_send(self, a, queue);
    g_sender.store(0, std::memory_order_relaxed);
    return result;
}

void change(uint8_t* event)
{
    bool keys = is(event, kKeysType), stick = is(event, kStickType), all = is(event, kAllType);
    if (keys || all) {
        uint64_t held = 0;
        memcpy(&held, event + kEventKeys, sizeof(held));
        held = g_hands.keys(held);
        memcpy(event + kEventKeys, &held, sizeof(held));
    }
    if (stick || all) {
        float v[2];
        uint8_t* at = event + (all ? kAllStick : kEventStick);
        memcpy(v, at, sizeof(v));
        g_hands.stick(v[0], v[1]);
        memcpy(at, v, sizeof(v));
    }
}

uintptr_t push_hook(void* queue, void* event)
{
    DWORD sender = g_sender.load(std::memory_order_relaxed);
    if (sender && event && g_hands.slip() != drunk::kNone && sender == GetCurrentThreadId()) change(static_cast<uint8_t*>(event));
    return g_push(queue, event);
}

void look(uint8_t* state, bool free)
{
    if (g_heard.exchange(false, std::memory_order_relaxed)) {
        static bool said = false;
        if (!said) slog("beer: what you hear is muffled");
        said = true;
    }
    if (g_odd.exchange(false, std::memory_order_relaxed)) {
        static bool said = false;
        if (!said) slog("beer: the game's sound has a form this mod doesn't know, so it is left as it is");
        said = true;
    }
    if (g_slipped.exchange(false, std::memory_order_relaxed)) {
        static bool said = false;
        if (!said) slog("beer: your hands slip on the keys");
        said = true;
    }
    ULONGLONG now = GetTickCount64();
    double dt = g_look_ms ? std::min(static_cast<double>(now - g_look_ms) / 1000.0, 0.1) : 0.0;
    g_look_ms = now;
    double level = beer::level();
    if (!g_look || !free || level <= 0 || dt <= 0) return;
    drunk::Turn by = g_drift.step(dt);
    uint8_t* game = state - kMap;
    if (!is(game, kGameType)) return;
    float yaw = 0, pitch = 0;
    memcpy(&yaw, game + kYaw, 4);
    memcpy(&pitch, game + kPitch, 4);
    if (!std::isfinite(yaw) || !std::isfinite(pitch) || std::fabs(yaw) > 100.0f || std::fabs(pitch) > 1.3f) return;
    yaw += static_cast<float>(by.yaw * level);
    pitch += static_cast<float>(by.pitch * level);
    memcpy(game + kYaw, &yaw, 4);
    memcpy(game + kPitch, &pitch, 4);
}

void setup(const uint8_t* begin, const uint8_t* end)
{
    if (!game_rtti::setup(g_api->game_base()) || !game_rtti::vtable(kGameType)) {
        slog("beer: the game's classes weren't found, so beer only changes the screen");
        return;
    }
    g_look = find_once(begin, end, kLookCode) != nullptr;
    const uint8_t* mix = find_once(begin, end, kMixCode);
    bool sound = mix && g_api->hook(g_mod, const_cast<uint8_t*>(mix), reinterpret_cast<void*>(&mix_hook), reinterpret_cast<void**>(&g_mix), "sound mix") && g_mix;
    const uint8_t *send = find_once(begin, end, kSendCode), *push = find_once(begin, end, kPushCode);
    bool known = send && push && send + 0x400 < end && find_all(send, send + 0x400, kSendKeys).size() == 1 && find_all(send, send + 0x400, kSendStick).size() == 1 &&
                 game_rtti::vtable(kKeysType) && game_rtti::vtable(kStickType) && game_rtti::vtable(kAllType);
    bool hands = known && g_api->hook(g_mod, const_cast<uint8_t*>(push), reinterpret_cast<void*>(&push_hook), reinterpret_cast<void**>(&g_push), "player input event") && g_push;
    hands = hands && g_api->hook(g_mod, const_cast<uint8_t*>(send), reinterpret_cast<void*>(&send_hook), reinterpret_cast<void**>(&g_send), "player input") && g_send;
    slog("beer: too much of it changes what you hear: %s, your keys: %s, where you look: %s", sound ? "yes" : "no", hands ? "yes" : "no", g_look ? "yes" : "no");
}

}

namespace hold {

const char kPoseCode[] =
    "40 55 57 48 8D AC 24 68 FE FF FF 48 81 EC 98 02 00 00 44 0F 29 9C 24 30 02 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 E8 00 00 00 48 8B F9 48 81 C1 68 45 00 00 E8";
const char kTableCode[] = "48 63 C1 48 8D 0D ?? ?? ?? ?? 48 69 C0 C8 00 00 00 48 03 C1 C3";
const char kCopyCode[] = "48 8D 35 ?? ?? ?? ?? 41 8B 44 36 54 89 87 10 45 00 00 41 8B 84 36 C4 00 00 00 C1 E8 02 24 01 88 87 98 45 00 00";
const char kHandCode[] = "F3 41 0F 10 44 36 58 F3 41 0F 10 4C 36 5C F3 41 0F 59 54 36 60 F3 0F 11 87 14 45 00 00 F3 0F 11 8F 18 45 00 00 F3 0F 11 97 1C 45 00 00 44 38 BF 38 24 00 00";
const char kHeldCode[] = "48 8B 97 58 02 00 00 44 38 BA 48 02 00 00 49 8B C7 75 06 8B 82 40 02 00 00 4C 6B E8 1C 49 81 C5 4C 02 00 00 4C 03 EA";
const char kKickCode[] = "F3 41 0F 10 9F D8 44 00 00 F3 0F 58 58 6C";
const char kTiltCode[] = "F3 41 0F 10 97 D4 44 00 00 F3 0F 58 50 68";
const char kAimCode[] = "48 8D B7 20 45 00 00";
const char kSeatCode[] = "48 83 BF 00 21 00 00 00";
const char kHoldOnCode[] = "48 83 BF 68 21 00 00 00";
const char kSolveCode[] = "48 8B D0 48 8B CB E8 ?? ?? ?? ?? 80 BF 98 45 00 00 00";
const char kPoleCode[] = "F2 44 0F 11 87 C0 47 00 00";
const char kPickCode[] = "48 63 02 83 F8 21 75 17 83 7A 08 00 B8 E8 07 00 00 41 B8 C8 0B 00 00 41 0F 4E C0 48 03 C1 C3 83 F8 1C 75 0F 48 63 42 08 48 05 7D 01 00 00 48 8D 04 C1 C3 48 05 DC 00 00 00 48 8D 04 C1 C3";
const char kLoadCode[] = "4D 8D 8D 50 07 00 00 4C 8D 85 ?? ?? ?? ?? 48 8B D6 49 8B CE E8";
const char kOpenPath[] = "meshes/roadworks_beer_open.mesh";
const char kHungPath[] = "meshes/roadworks_beer_pack_hand.mesh";
const char kFingerCode[] = "48 69 C1 A8 00 00 00 48 03 45 ?? 48 8D B8 ?? ?? ?? ?? EB ?? 48 8B 7D ?? 48 81 C7 ?? ?? ?? ?? 84 D2 75 0A 48 69 C9 A8 00 00 00 48 03 F9 48 85 FF";
const char kPlaceCode[] = "F2 0F 11 8F B0 47 00 00 F2 0F 11 87 A8 47 00 00 F2 0F 11 97 B8 47 00 00";
const char kSpineCode[] = "4C 8B DC 55 53 57 41 54 49 8D AB 28 FF FF FF 48 81 EC B8 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 48 80 BD 00 01 00 00 00 4D 8B E0 4C 89 4C 24 28 48 8B FA";
const char kDrawnCode[] = "0F B6 45 80 88 44 24 20 4C 8D 8D ?? ?? ?? ?? 4C 8D 85 ?? ?? ?? ?? 48 8D 95 ?? ?? ?? ?? 49 8B CF E8";
const char kFigureCode[] = "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 98 78 FF FF B8 88 88 00 00 E8 ?? ?? ?? ?? 48 2B E0";
constexpr size_t kRow = 200, kMost = 0x40, kSide = 0x54, kHandAt = 0x58, kTurnAt = 0x64, kModelTurnAt = 0x70, kManAt = 0x7C, kLadyAt = 0x88, kLeftAt = 0x94, kFlags = 0xC4;
constexpr size_t kBag = 0x258, kPicked = 0x240, kEmpty = 0x248, kFirst = 0x24C, kStride = 0x1C;
constexpr size_t kSeat = 0x2100, kHoldOn = 0x2168, kLocal = 0x2438, kKick = 0x44D0, kHand = 0x4514, kAim = 0x4520, kArm = 0x45A8, kChest = 0x4728, kPlace = 0x47A8, kPole = 0x47C0, kSideNow = 0x4510, kRaise = 0x4568, kBothNow = 0x4598;
const char kEyeCode[] = "40 55 53 57 48 8D AC 24 20 FE FF FF 48 81 EC E0 02 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 C0 01 00 00 48 8B FA 48 8B D9 45 84 C0 0F 84";
constexpr size_t kSpot = 0x68, kEyeMoves = 0x44B4, kLens = 0x68, kClosest = 0x26C, kFarthest = 0x270;
constexpr float kCloser = 0.03f;
constexpr double kOwnEyes = 1.0, kLensMs = 300.0, kEyesMs = 150.0;
constexpr uint32_t kBothHands = 4;
constexpr int32_t kSmgMost = 40, kPackMost = 6;
constexpr int kOneCan = 1, kByHandle = 2;
constexpr int32_t kFistItem = 9;
constexpr float kHungAt[3] = {0.03f, -0.11f, 0.008f};
constexpr size_t kFingers = 0xA8, kHeldModels = 0xDC;
constexpr double kNear = 2.0, kGoneMs = 2000.0, kLateMs = 700.0, kSettledMs = 600.0;

using PoseFn = uintptr_t (*)(void*);
using SolveFn = uintptr_t (*)(void*, void*);
using EyeFn = double* (*)(void*, double*, uint8_t, uint8_t);
using SpineFn = uintptr_t (*)(void*, float*, float*, float*, uint8_t);
using Word = uint64_t;
using FigureFn = uintptr_t (*)(Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word, Word);

struct Path {
    const char* data;
    uint32_t len, cap;
};
struct Can {
    int32_t item;
    const char* path;
    double box[3];
};

const Can kCans[] = {{kBeerFlare, "meshes/equipment_handitem_flaregun_ammo.mesh", {0.065, 0.180, 0.120}}, {kBeerSmg, "meshes/equipment_handitem_smg_ammo.mesh", {0.078, 0.242, 0.031}}, {kMeter, "meshes/equipment_handitem_c4_detonator.mesh", {0.116, 0.030, 0.252}}};
constexpr size_t kCanCount = sizeof(kCans) / sizeof(kCans[0]), kBeerCount = 2;
constexpr size_t kBox = 0x18;
constexpr double kOtherBox = 0.004;

using LoadFn = uintptr_t (*)(void*, void*, const Path*, void**);
using PickFn = void** (*)(void*, const uint8_t*);

struct Holder {
    const void* who = nullptr;
    bool own = false, moved = false;
    double place[3] = {};
    double seen = 0, head_back = 0, head_seen = 0;
    float head[9] = {};
    uint32_t slot = 0;
    int32_t left = 0;
    double left_ms = 0, gone_ms = 0;
    bool last = false, kept = false;
    drink::Motion motion;
    double spot[3] = {}, spot_ms = 0;
};

PoseFn g_pose = nullptr;
SolveFn g_solve = nullptr;
EyeFn g_eye = nullptr;
SpineFn g_spine = nullptr;
FigureFn g_figure = nullptr;
const uint8_t* g_drawn = nullptr;
LoadFn g_load = nullptr;
PickFn g_pick = nullptr;
void* g_open = nullptr;
void* g_hung = nullptr;
size_t g_fingers[2] = {};
std::atomic<bool> g_carry{false};
struct Carrier {
    const void* who = nullptr;
    double seen = 0;
};
Carrier g_carriers[16];
std::atomic<void**> g_shut[kCanCount];
thread_local uint8_t* t_lifted = nullptr;
thread_local drink::Pose t_pose{};
thread_local const void* t_posed = nullptr;
thread_local bool t_drawing = false;
thread_local uint8_t* t_shown = nullptr;
uint8_t* g_row = nullptr;
uint8_t* g_smg_row = nullptr;
uint8_t g_was[kRow];
std::atomic<bool> g_on{false}, g_drank{false};
bool g_counted = false;
int g_gripped = 0;
std::atomic<ULONGLONG> g_walks_ms{0};
bool g_strange = false;
SRWLOCK g_hold_lock = SRWLOCK_INIT;
Holder g_holders[24];
double g_lens[3] = {}, g_lens_ms = 0, g_eyes_ms = 0;
void* g_closer = nullptr;
float g_closest = 0;
std::atomic<bool> g_eyed{false};

double clock_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

template <typename T>
T get(const uint8_t* at)
{
    T v;
    memcpy(&v, at, sizeof(v));
    return v;
}

uint8_t* hand_slot(const uint8_t* who, uint32_t* slot)
{
    uint8_t* bag = get<uint8_t*>(who + kBag);
    if (!bag || bag[kEmpty] != 0) return nullptr;
    *slot = get<uint32_t>(bag + kPicked);
    return *slot < beer::kSlots ? bag + kFirst + kStride * *slot : nullptr;
}

void keep_raised(uint8_t* who)
{
    float now = get<float>(who + kRaise + 0x14);
    if (!(now >= 0.0f && now <= 1.0f)) return;
    const float one = 1.0f, none = 0.0f;
    memcpy(who + kRaise + 0x10, &one, 4);
    memcpy(who + kRaise + 0x14, &one, 4);
    memcpy(who + kRaise + 0x20, &one, 4);
    memcpy(who + kRaise + 0x24, &none, 4);
}

void lens(void* camera)
{
    if (!camera || !g_eye) return;
    uint8_t* at = static_cast<uint8_t*>(camera);
    double now = clock_ms(), place[3];
    float closest = get<float>(at + kClosest), farthest = get<float>(at + kFarthest);
    memcpy(place, at + kLens, sizeof(place));
    Lock lock(g_hold_lock);
    if (g_closer && g_closer != camera) g_closer = nullptr;
    bool fine = std::isfinite(place[0]) && std::isfinite(place[1]) && std::isfinite(place[2]) && farthest > 100.0f && farthest < 1.0e7f;
    fine = fine && (g_closer ? closest == kCloser : closest > 0.05f && closest < 0.5f);
    g_lens_ms = fine ? now : 0.0;
    if (fine) memcpy(g_lens, place, sizeof(g_lens));
    bool wanted = fine && now - g_eyes_ms < kEyesMs;
    if (wanted && !g_closer) {
        g_closer = camera;
        g_closest = closest;
        memcpy(at + kClosest, &kCloser, sizeof(kCloser));
    } else if (!wanted && g_closer) {
        if (closest == kCloser) memcpy(at + kClosest, &g_closest, sizeof(g_closest));
        g_closer = nullptr;
    }
}

bool own_eyes(uint8_t* who, double now, double* eye)
{
    if (!g_eye || who[kLocal] == 0 || g_lens_ms <= 0.0 || now - g_lens_ms > kLensMs) return false;
    g_eye(who, eye, who[kEyeMoves] != 0, 1);
    double away = 0;
    for (int i = 0; i < 3; ++i) away += (eye[i] - g_lens[i]) * (eye[i] - g_lens[i]);
    return away < kOwnEyes * kOwnEyes;
}

void follow(Holder* mine, const uint8_t* who, double now, double* step)
{
    double spot[3];
    memcpy(spot, who + kSpot, sizeof(spot));
    bool known = mine->spot_ms > 0.0 && now - mine->spot_ms < 200.0;
    for (int i = 0; i < 3; ++i) known = known && std::isfinite(spot[i]) && std::fabs(spot[i] - mine->spot[i]) < 2.0;
    for (int i = 0; i < 3; ++i) step[i] = known ? spot[i] - mine->spot[i] : 0.0;
    memcpy(mine->spot, spot, sizeof(spot));
    mine->spot_ms = now;
}

void place_hand(uint8_t* who)
{
    uint32_t slot = 0;
    const uint8_t* item = hand_slot(who, &slot);
    bool here = item && beer::is(get<int32_t>(item));
    double now = clock_ms();
    Lock lock(g_hold_lock);
    Holder *mine = nullptr, *spare = nullptr;
    for (Holder& h : g_holders) {
        if (h.who == who) mine = &h;
        else if (!h.who || now - h.seen > kGoneMs) spare = &h;
    }
    bool kept = false;
    if (!here) {
        if (!mine) return;
        bool away = item && slot == mine->slot && get<int32_t>(item) == 0 && get<uint64_t>(who + kSeat) == 0 && get<uint64_t>(who + kHoldOn) == 0;
        if (away && mine->gone_ms <= 0.0) mine->gone_ms = now;
        kept = away && mine->last && mine->motion.busy(now);
        bool late = away && !mine->last && mine->left == 1 && now - mine->gone_ms < kLateMs;
        if (!kept) {
            if (mine->moved) memset(who + kKick, 0, 12);
            mine->moved = false;
            mine->kept = false;
            mine->head_back = 0.0;
            if (late) {
                mine->seen = now;
                memcpy(mine->place, who + kPlace, sizeof(mine->place));
            } else {
                *mine = Holder{};
            }
            return;
        }
    }
    if (!mine) {
        if (!spare) return;
        mine = spare;
        *mine = Holder{};
        mine->who = who;
    }
    if (here) {
        int32_t left = get<int32_t>(item + 8);
        if (slot != mine->slot || mine->gone_ms > 0.0 || left > mine->left) mine->last = false;
        if (mine->left && slot == mine->slot && left != mine->left) mine->left_ms = now;
        mine->slot = slot;
        mine->left = left;
        mine->gone_ms = 0.0;
    }
    mine->kept = kept;
    mine->own = who[kLocal] != 0;
    mine->seen = now;
    memcpy(mine->place, who + kPlace, sizeof(mine->place));
    double amount = mine->motion.step(now);
    mine->head_back = 0.0;
    if (kept) {
        const uint8_t* row = beer::is(kBeerSmg) ? g_smg_row : g_row;
        memcpy(who + kSideNow, row + kSide, 4);
        memcpy(who + kHand, row + kHandAt, 12);
        who[kBothNow] = 0;
        keep_raised(who);
    }
    float aim[9], shoulder[3];
    double chest[16], eye[3], step[3];
    memcpy(aim, who + kAim, sizeof(aim));
    follow(mine, who, now, step);
    bool eyes = own_eyes(who, now, eye);
    for (int i = 0; eyes && i < 3; ++i) eye[i] -= step[i];
    if (amount <= 0.0) {
        if (mine->moved) memset(who + kKick, 0, 12);
        mine->moved = false;
        float held[3];
        memcpy(held, (beer::is(kBeerSmg) ? g_smg_row : g_row) + kHandAt, sizeof(held));
        if (eyes && drink::rest_by_eye(aim, held)) {
            memcpy(who + kHand, held, sizeof(held));
            g_eyes_ms = now;
        }
        return;
    }
    memcpy(shoulder, who + kArm + 48, sizeof(shoulder));
    memcpy(chest, who + kChest, sizeof(chest));
    bool smg = beer::is(kBeerSmg);
    const uint8_t* row = smg ? g_smg_row : g_row;
    float rest[3], turn[3];
    memcpy(rest, row + kHandAt, sizeof(rest));
    memcpy(turn, row + kTurnAt, sizeof(turn));
    drink::Pose p{};
    drink::Turn face;
    if (now - mine->head_seen > 300.0 || !drink::face_from(aim, chest, mine->head, &face)) face = drink::face_from(aim);
    float before[3] = {rest[0], rest[1], rest[2]};
    if (eyes) drink::rest_by_eye(aim, before);
    eyes = eyes && drink::pose(amount, aim, chest, shoulder, face, before, turn, smg, &p, eye);
    if (!eyes && !drink::pose(amount, aim, chest, shoulder, face, rest, turn, smg, &p)) return;
    if (eyes) g_eyes_ms = now, g_eyed.store(true, std::memory_order_relaxed);
    memcpy(who + kHand, p.hand, sizeof(p.hand));
    memcpy(who + kKick, p.kick, sizeof(p.kick));
    mine->moved = true;
    mine->head_back = p.head_back;
    t_lifted = who;
    t_pose = p;
    g_drank.store(true, std::memory_order_relaxed);
}

void carry_hand(uint8_t* who, bool want)
{
    uint32_t slot = 0;
    const uint8_t* item = want ? hand_slot(who, &slot) : nullptr;
    bool here = item && get<int32_t>(item) == kBeerFlare;
    double now = clock_ms(), eye[3];
    Lock lock(g_hold_lock);
    Carrier *mine = nullptr, *spare = nullptr;
    for (Carrier& c : g_carriers) {
        if (c.who == who) mine = &c;
        else if (!c.who || now - c.seen > kGoneMs) spare = &c;
    }
    if (!here) {
        if (!mine) return;
        memset(who + kKick, 0, 12);
        *mine = Carrier{};
        return;
    }
    if (!mine) {
        if (!spare) return;
        mine = spare;
        mine->who = who;
    }
    mine->seen = now;
    float aim[9], shoulder[3], turn[3], hand[3], kick[3];
    memcpy(aim, who + kAim, sizeof(aim));
    memcpy(shoulder, who + kArm + 48, sizeof(shoulder));
    memcpy(turn, g_row + kTurnAt, sizeof(turn));
    if (!drink::carry(aim, shoulder, turn, own_eyes(who, now, eye), get<uint64_t>(who + kSeat) != 0 || get<uint64_t>(who + kHoldOn) != 0, hand, kick)) return;
    memcpy(who + kHand, hand, sizeof(hand));
    memcpy(who + kKick, kick, sizeof(kick));
}

struct Fist {
    uint8_t* at[2] = {};
    uint8_t was[2][kFingers];
};

thread_local uint8_t* t_shelf = nullptr;
thread_local Fist* t_fist = nullptr;

void close_fist(uint8_t* shelf, const uint8_t* who, Fist* fist)
{
    if (fist->at[0] || !g_carry.load(std::memory_order_relaxed) || !shelf || !g_fingers[0]) return;
    void** shut = g_shut[0].load(std::memory_order_acquire);
    if (!shut || reinterpret_cast<uint8_t*>(shut) != shelf + (kHeldModels + kBeerFlare) * sizeof(void*)) return;
    uint32_t slot = 0;
    const uint8_t* item = hand_slot(who, &slot);
    if (!item || get<int32_t>(item) != kBeerFlare) return;
    for (int i = 0; i < 2; ++i) {
        uint8_t* shapes = shelf + g_fingers[i];
        if (shapes[kFistItem * kFingers] != 1 || shapes[kBeerFlare * kFingers] != 1) return;
    }
    for (int i = 0; i < 2; ++i) {
        uint8_t* shapes = shelf + g_fingers[i];
        fist->at[i] = shapes + kBeerFlare * kFingers;
        memcpy(fist->was[i], fist->at[i], kFingers);
        memcpy(fist->at[i], shapes + kFistItem * kFingers, kFingers);
    }
}

uintptr_t solve_hook(void* arm, void* aim)
{
    uint8_t* who = t_lifted;
    if (who && arm == who + kArm) {
        float way[9], shoulder[3];
        double chest[16], pole[3];
        memcpy(way, who + kAim, sizeof(way));
        memcpy(shoulder, who + kArm + 48, sizeof(shoulder));
        memcpy(chest, who + kChest, sizeof(chest));
        memcpy(pole, who + kPole, sizeof(pole));
        drink::bend(t_pose, way, chest, shoulder, pole);
        memcpy(who + kPole, pole, sizeof(pole));
    }
    return g_solve(arm, aim);
}

void show_kept(const uint8_t* who)
{
    uint32_t slot = 0;
    uint8_t* item = hand_slot(who, &slot);
    if (!item || get<int32_t>(item) != 0) return;
    double now = clock_ms();
    bool kept = false;
    {
        Lock lock(g_hold_lock);
        for (const Holder& h : g_holders)
            if (h.who == who && h.kept && h.slot == slot && now - h.seen < 300.0) kept = true;
    }
    if (!kept) return;
    const int32_t id = beer::is(kBeerSmg) ? kBeerSmg : kBeerFlare, none = 0;
    memcpy(item + 8, &none, 4);
    memcpy(item, &id, 4);
    t_shown = item;
}

uintptr_t figure_hook(Word a, Word b, Word c, Word d, Word e, Word f, Word g, Word h, Word i, Word j, Word k, Word l, Word m, Word n, Word o)
{
    bool was_drawing = t_drawing;
    uint8_t* was_shown = t_shown;
    t_drawing = true;
    t_shown = nullptr;
    Fist fist;
    uint8_t* was_shelf = t_shelf;
    Fist* was_fist = t_fist;
    t_shelf = reinterpret_cast<uint8_t*>(o);
    t_fist = &fist;
    uintptr_t result = g_figure(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o);
    for (int side = 0; side < 2 && fist.at[side]; ++side) memcpy(fist.at[side], fist.was[side], kFingers);
    t_shelf = was_shelf;
    t_fist = was_fist;
    if (t_shown && beer::is(get<int32_t>(t_shown)) && get<int32_t>(t_shown + 8) == 0) {
        const int32_t none = 0;
        memcpy(t_shown, &none, 4);
    }
    t_shown = was_shown;
    t_drawing = was_drawing;
    return result;
}

uintptr_t spine_hook(void* who, float* stomach, float* chest, float* head, uint8_t still)
{
    const uint8_t* caller = static_cast<const uint8_t*>(_ReturnAddress());
    uintptr_t result = g_spine(who, stomach, chest, head, still);
    bool drawn = caller == g_drawn;
    if (who && head && who == t_posed) {
        double now = clock_ms();
        Lock lock(g_hold_lock);
        for (Holder& h : g_holders)
            if (h.who == who) {
                memcpy(h.head, head, sizeof(h.head));
                h.head_seen = now;
            }
        return result;
    }
#ifdef ROADWORKS_CLIENT_TEST
    drawn = true;
#endif
    if (drawn && who && t_drawing && t_fist) close_fist(t_shelf, static_cast<const uint8_t*>(who), t_fist);
    if (!drawn || !who || !head || !g_on.load(std::memory_order_relaxed)) return result;
    if (t_drawing && !t_shown) show_kept(static_cast<const uint8_t*>(who));
    double back = 0.0, now = clock_ms();
    {
        Lock lock(g_hold_lock);
        for (const Holder& h : g_holders)
            if (h.who == who && now - h.seen < 300.0) back = h.head_back;
    }
    if (back > 0.0) drink::lean_head(back, head);
    return result;
}

uintptr_t load_hook(void* meshes, void* files, const Path* path, void** out)
{
    size_t which = 0;
    while (which < kCanCount && !(path && path->data && path->len == strlen(kCans[which].path) && memcmp(path->data, kCans[which].path, path->len) == 0)) ++which;
    uintptr_t result = g_load(meshes, files, path, out);
    if (which >= kBeerCount && which < kCanCount) g_shut[which].store(out, std::memory_order_release);
    if (which < kBeerCount) {
        g_shut[which].store(nullptr, std::memory_order_release);
        g_open = nullptr;
        Path open{kOpenPath, sizeof(kOpenPath) - 1, sizeof(kOpenPath)};
        g_load(meshes, files, &open, &g_open);
        if (which == 0) {
            g_hung = nullptr;
            Path hung{kHungPath, sizeof(kHungPath) - 1, sizeof(kHungPath)};
            g_load(meshes, files, &hung, &g_hung);
        }
        g_shut[which].store(out, std::memory_order_release);
    }
    return result;
}

bool usable(const void* mesh)
{
    if (!mesh) return false;
    const uint8_t* m = get<const uint8_t*>(static_cast<const uint8_t*>(mesh));
    return m && m[0] == 1 && get<uint32_t>(m + 0x10) > 0;
}

bool other_model(size_t which)
{
    __try {
        void** at = g_shut[which].load(std::memory_order_acquire);
        if (!at || !usable(*at)) return false;
        const uint8_t* mesh = get<const uint8_t*>(static_cast<const uint8_t*>(*at));
        double off = 0.0;
        for (size_t i = 0; i < 3; ++i) {
            double wide = std::fabs(get<double>(mesh + kBox + 24 + i * 8) - get<double>(mesh + kBox + i * 8));
            if (!(wide > 0.0 && wide < 2.0)) return false;
            off = std::max(off, std::fabs(wide - kCans[which].box[i]));
        }
        return off > kOtherBox;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int32_t beer_here()
{
    if (!g_load) return kBeerSmg;
    for (size_t i = kBeerCount; i-- > 0;)
        if (other_model(i)) return kCans[i].item;
    return 0;
}

void** pick_hook(void* shelf, const uint8_t* item)
{
    void** mesh = g_pick(shelf, item);
    if (item && get<int32_t>(item) == kBeerFlare && g_carry.load(std::memory_order_relaxed) && mesh == g_shut[0].load(std::memory_order_acquire) && usable(g_hung)) return &g_hung;
    if (!item || !beer::is(get<int32_t>(item)) || !g_on.load(std::memory_order_relaxed)) return mesh;
    int32_t left = get<int32_t>(item + 8);
    size_t which = get<int32_t>(item) == kCans[0].item ? 0 : 1;
    if (left < 0 || left >= beer::kRounds || mesh != g_shut[which].load(std::memory_order_acquire) || !usable(g_open)) return mesh;
    return &g_open;
}

bool on_foot()
{
    ULONGLONG last = g_walks_ms.load(std::memory_order_relaxed);
    return last && GetTickCount64() - last < 300;
}

uintptr_t pose_hook(void* who)
{
    const uint8_t* body = static_cast<const uint8_t*>(who);
    if (body && body[kLocal] != 0) g_walks_ms.store(get<uint64_t>(body + kSeat) == 0 && get<uint64_t>(body + kHoldOn) == 0 ? GetTickCount64() : 0, std::memory_order_relaxed);
    static std::atomic<bool> carried{false};
    bool carrying = g_carry.load(std::memory_order_relaxed);
    if (who && g_row && (carrying || carried.load(std::memory_order_relaxed))) {
        carry_hand(static_cast<uint8_t*>(who), carrying);
        carried.store(true, std::memory_order_relaxed);
    }
    if (who && g_on.load(std::memory_order_relaxed)) place_hand(static_cast<uint8_t*>(who));
    t_posed = who;
    uintptr_t result = g_pose(who);
    t_posed = nullptr;
    t_lifted = nullptr;
    return result;
}

void sip_own(bool fresh, bool last)
{
    double now = clock_ms();
    Lock lock(g_hold_lock);
    for (Holder& h : g_holders)
        if (h.who && h.own && now - h.seen < kGoneMs) {
            h.motion.sip(now, fresh);
            h.last = last;
        }
}

void sip_near(const double* place, bool fresh)
{
    double now = clock_ms(), best = kNear;
    Lock lock(g_hold_lock);
    Holder* nearest = nullptr;
    for (Holder& h : g_holders) {
        if (!h.who || h.own || now - h.seen > kGoneMs) continue;
        double d = std::hypot(h.place[0] - place[0], h.place[2] - place[2]);
        if (std::fabs(h.place[1] - place[1]) > 3.0 || !(d < best)) continue;
        best = d;
        nearest = &h;
    }
    if (!nearest) return;
    nearest->motion.sip(now, fresh);
    nearest->last = nearest->gone_ms > 0.0 || (nearest->left == 1 && now - nearest->left_ms > kSettledMs);
}

void grip(int want);

void pack_count(bool want)
{
    static bool counted = false;
    if (want == counted) return;
    int32_t from = want ? beer::kRounds : kPackMost, to = want ? kPackMost : beer::kRounds;
    if (get<int32_t>(g_row + kMost) == from) {
        memcpy(g_row + kMost, &to, sizeof(to));
        counted = want;
    } else if (!want) {
        counted = false;
    }
}

void count(bool want)
{
    if (want == g_counted) return;
    int32_t from = want ? kSmgMost : beer::kRounds, to = want ? beer::kRounds : kSmgMost;
    if (get<int32_t>(g_smg_row + kMost) == from) {
        memcpy(g_smg_row + kMost, &to, sizeof(to));
        g_counted = want;
    } else if (!want) {
        g_counted = false;
    }
}

void tick()
{
    bool want = g_items.load(std::memory_order_relaxed) && on_roadworks();
    int32_t item = want ? beer_here() : 0;
    if (g_beer_item.exchange(item, std::memory_order_relaxed) != item && item) {
        static int32_t told = 0;
        if (told != item) slog("beer: this server's beer is item %d", item);
        told = item;
    }
    bool pack = item == kBeerSmg && g_load && other_model(0), meter = want && g_load && other_model(kBeerCount);
    if (g_pack_here.exchange(pack, std::memory_order_relaxed) != pack && pack) slog("beer: this server has the 6 pack");
    if (g_meter_here.exchange(meter, std::memory_order_relaxed) != meter && meter) slog("breathalyzer: this server has it");
    if (!g_row) return;
    pack_count(pack);
    if (g_drank.exchange(false, std::memory_order_relaxed)) {
        static bool said = false;
        if (!said) slog("beer: a can is lifted to the mouth");
        said = true;
    }
    if (g_eyed.exchange(false, std::memory_order_relaxed)) {
        static bool said = false;
        if (!said) slog("beer: drunk in first person, with the can before the eyes");
        said = true;
    }
    grip(item == kBeerFlare ? kOneCan : pack && g_pick && g_fingers[0] && usable(g_hung) ? kByHandle : 0);
    g_carry.store(g_gripped == kByHandle, std::memory_order_relaxed);
    bool smg = item == kBeerSmg;
    count(smg);
    if (smg) {
        float hand[3], left[3];
        memcpy(hand, g_smg_row + kHandAt, sizeof(hand));
        memcpy(left, g_smg_row + kLeftAt, sizeof(left));
        smg = !(get<uint32_t>(g_smg_row + kFlags) & kBothHands) && get<float>(g_smg_row + kSide) == 1.0f && std::fabs(hand[0]) < 0.1f && hand[2] > 0.2f && hand[2] < 0.4f && left[0] == 0.0f;
        static bool said = false;
        if (!said) slog(smg ? "beer: the game holds it in one hand here" : "beer: the game holds this item in another way than this mod knows, so it is left as it is");
        said = true;
    }
    g_on.store(smg || g_gripped == kOneCan, std::memory_order_relaxed);
}

void grip(int want)
{
    if (want == g_gripped) return;
    if (g_gripped) {
        memcpy(g_row + kFlags, g_was + kFlags, 4);
        memcpy(g_row + kLeftAt, g_was + kLeftAt, 12);
        memcpy(g_row + kSide, g_was + kSide, 28);
        if (g_gripped == kByHandle) memcpy(g_row + kModelTurnAt, g_was + kModelTurnAt, 36);
        g_gripped = 0;
    }
    if (!want || g_strange) return;
    memcpy(g_was, g_row, sizeof(g_was));
    uint32_t flags = get<uint32_t>(g_was + kFlags);
    float side = get<float>(g_was + kSide), right = get<float>(g_was + kHandAt), left = get<float>(g_was + kLeftAt);
    if (!(flags & kBothHands) || side != 0.0f || !(right > 0.05f && right < 0.2f) || !(left < -0.1f && left > -0.4f)) {
        slog("beer: the game holds this item in another way than this mod knows, so it is left as it is");
        g_strange = true;
        return;
    }
    const float one = 1.0f;
    memcpy(g_row + kSide, &one, 4);
    if (want == kByHandle) {
        for (size_t i = 0; i < 3; ++i) {
            float at = static_cast<float>(drink::kCarryDown[i]), turn = i == 1 ? static_cast<float>(drink::kCarryTurn) : 0.0f;
            memcpy(g_row + kHandAt + i * 4, &at, 4);
            memcpy(g_row + kTurnAt + i * 4, &turn, 4);
        }
        memset(g_row + kModelTurnAt, 0, 12);
        memcpy(g_row + kManAt, kHungAt, 12);
        memcpy(g_row + kLadyAt, kHungAt, 12);
    } else {
        memcpy(g_row + kHandAt, drink::kGrip, 12);
        memcpy(g_row + kTurnAt, drink::kGripTurn, 12);
    }
    memset(g_row + kLeftAt, 0, 12);
    flags &= ~kBothHands;
    memcpy(g_row + kFlags, &flags, 4);
    g_gripped = want;
    static int said = 0;
    if (said != want) slog(want == kByHandle ? "beer: the 6 pack is carried by its handle" : "beer: held in one hand on this server");
    said = want;
}

void setup(const uint8_t* begin, const uint8_t* end)
{
    auto target = [](const uint8_t* at, size_t skip) { return at + skip + 4 + get<int32_t>(at + skip); };
    const uint8_t *pose = find_once(begin, end, kPoseCode), *table = find_once(begin, end, kTableCode), *copy = find_once(begin, end, kCopyCode);
    bool known = pose && table && copy && target(table, 6) == target(copy, 3) && pose + 0x1000 < end && copy + 0x200 < end;
    known = known && find_all(copy, copy + 0x200, kHandCode).size() == 1 && find_once(begin, end, kHeldCode) && find_once(begin, end, kKickCode) && find_once(begin, end, kTiltCode);
    known = known && !find_all(pose, pose + 0x1000, kAimCode).empty() && find_all(pose, pose + 0x1000, kPlaceCode).size() == 1;
    known = known && !find_all(pose, pose + 0x1000, kSeatCode).empty() && !find_all(pose, pose + 0x1000, kHoldOnCode).empty();
    if (!known || !g_api->hook(g_mod, const_cast<uint8_t*>(pose), reinterpret_cast<void*>(&pose_hook), reinterpret_cast<void**>(&g_pose), "arm pose") || !g_pose) {
        slog("beer: the way the game holds items wasn't found, so beer stays in both hands");
        return;
    }
    g_row = const_cast<uint8_t*>(target(table, 6)) + kRow * kBeerFlare;
    g_smg_row = const_cast<uint8_t*>(target(table, 6)) + kRow * kBeerSmg;
    item_names::rows(const_cast<uint8_t*>(target(table, 6)), kRow);
    std::vector<const uint8_t*> call = find_all(pose, pose + 0x1000, kSolveCode);
    const uint8_t* solve = call.size() == 1 && find_all(pose, pose + 0x1000, kPoleCode).size() == 1 ? target(call[0], 7) : nullptr;
    if (!solve || solve < begin || solve >= end || !g_api->hook(g_mod, const_cast<uint8_t*>(solve), reinterpret_cast<void*>(&solve_hook), reinterpret_cast<void**>(&g_solve), "arm solver") || !g_solve)
        slog("beer: the way the game bends the elbow wasn't found, so the elbow stays as the game has it");
    g_eye = reinterpret_cast<EyeFn>(const_cast<uint8_t*>(find_once(begin, end, kEyeCode)));
    if (!g_eye) slog("beer: the place of the eyes wasn't found, so the can goes to the mouth in first person too");
    const uint8_t *spine = find_once(begin, end, kSpineCode), *drawn = find_once(begin, end, kDrawnCode);
    if (!spine || !drawn || target(drawn, 33) != spine || !g_api->hook(g_mod, const_cast<uint8_t*>(spine), reinterpret_cast<void*>(&spine_hook), reinterpret_cast<void**>(&g_spine), "head turn") || !g_spine)
        slog("beer: the way the game turns the head wasn't found, so the head doesn't lean back while drinking");
    else
        g_drawn = drawn + 37;
    const uint8_t* figure = g_drawn ? find_once(begin, end, kFigureCode) : nullptr;
    if (!figure || g_drawn < figure || g_drawn - figure > 0x4000 || !g_api->hook(g_mod, const_cast<uint8_t*>(figure), reinterpret_cast<void*>(&figure_hook), reinterpret_cast<void**>(&g_figure), "character drawing") || !g_figure)
        slog("beer: the way the game draws a character wasn't found, so the can is gone before the last sip ends");
    const uint8_t *pick = find_once(begin, end, kPickCode), *call_load = find_once(begin, end, kLoadCode), *load = call_load ? target(call_load, 21) : nullptr;
    if (!pick || !load || load < begin || load >= end || !g_api->hook(g_mod, const_cast<uint8_t*>(load), reinterpret_cast<void*>(&load_hook), reinterpret_cast<void**>(&g_load), "model loader") || !g_load ||
        !g_api->hook(g_mod, const_cast<uint8_t*>(pick), reinterpret_cast<void*>(&pick_hook), reinterpret_cast<void**>(&g_pick), "held model") || !g_pick)
        slog("beer: the way the game picks the model in the hand wasn't found, so the can doesn't pop open");
    if (const uint8_t* fingers = g_figure && g_pick ? find_once(begin, end, kFingerCode) : nullptr) {
        size_t man = get<uint32_t>(fingers + 14), lady = get<uint32_t>(fingers + 27);
        if (man > 0x800 && man < 0x20000 && lady > man && lady < 0x40000) g_fingers[0] = man, g_fingers[1] = lady;
    }
    if (!g_fingers[0]) slog("beer: the way the game picks the shape of the fingers wasn't found, so the 6 pack stays in both hands");
    slog("beer: one hand and drinking are ready (arm pose at game+0x%llx, items at game+0x%llx)", game_offset(pose), game_offset(target(table, 6)));
}

}

namespace clock_option {

const char kStateType[] = ".?AUc_application_state_game@@";
constexpr size_t kUpdateSlot = 6;
const char kUpdateCode[] = "48 89 54 24 10 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? 0F 29 B4 24 ?? ?? ?? ?? 4D 8B E8";
const char kHandOver[] = "4D 8B C5 49 8B D4 48 8B 8E ?? ?? ?? ?? E8";
const char kHandlerTakes[] = "49 8B F8";
const char kClockTest[] = "80 7F ?? 00 74 ?? 41 80 BD ?? ?? ?? ?? 00 74 ?? 41 80 BD ?? ?? ?? ?? 00 75 ?? B0 01 EB ?? 33 C0 88 41 1C";

using UpdateFn = uintptr_t (*)(void*, void*, uint8_t*, void*);
UpdateFn g_original = nullptr;
size_t g_offset = 0;
bool g_said_hide = false, g_said_show = false, g_said_odd = false;

void apply(uint8_t* options)
{
    if (!options || !g_offset) return;
    uint8_t now = options[g_offset];
    if (now > 1) {
        if (!g_said_odd) {
            g_said_odd = true;
            slog("clock: the game's Clock setting reads %u, so it is left alone", static_cast<unsigned>(now));
        }
        return;
    }
    uint8_t want = g_hide_clock.load(std::memory_order_relaxed) ? 0 : 1;
    if (now == want) return;
    options[g_offset] = want;
    bool& said = want ? g_said_show : g_said_hide;
    if (!said) {
        said = true;
        slog("clock: the game's own Clock setting is now %s", want ? "Show" : "Hide");
    }
}

uintptr_t hook(void* state, void* ctx, uint8_t* options, void* spare)
{
    apply(options);
    return g_original(state, ctx, options, spare);
}

bool setup(const uint8_t* end)
{
    if (!game_rtti::setup(g_api->game_base())) {
        slog("clock: the game's type data wasn't found");
        return false;
    }
    const uint8_t* table = game_rtti::vtable(kStateType);
    if (!table) {
        slog("clock: the game's state class wasn't found, so the clock stays as the game has it");
        return false;
    }
    uintptr_t slot = 0;
    memcpy(&slot, table + kUpdateSlot * 8, sizeof(slot));
    const uint8_t* update = reinterpret_cast<const uint8_t*>(game_rtti::here(slot));
    if (!game_rtti::in_code(update) || !starts_with(update, end, kUpdateCode)) {
        slog("clock: the game's update code isn't the one this version knows, so the clock stays as the game has it");
        return false;
    }
    size_t offset = 0;
    for (const uint8_t* at : find_all(update, std::min(update + 0x1000, end), kHandOver)) {
        int32_t rel = 0;
        memcpy(&rel, at + 14, sizeof(rel));
        const uint8_t* handler = at + 18 + rel;
        if (!game_rtti::in_code(handler)) continue;
        if (find_all(handler, std::min(handler + 0x60, end), kHandlerTakes).empty()) continue;
        std::vector<const uint8_t*> tests = find_all(handler, std::min(handler + 0x3400, end), kClockTest);
        if (tests.size() == 1) offset = tests[0][2];
    }
    if (offset == 0) {
        slog("clock: the game's Clock setting wasn't found, so the clock stays as the game has it");
        return false;
    }
    g_offset = offset;
    if (!g_api->hook(g_mod, const_cast<uint8_t*>(update), reinterpret_cast<void*>(&hook), reinterpret_cast<void**>(&g_original), "game update") ||
        !g_original) {
        slog("clock: the hook on the game's update code failed");
        return false;
    }
    slog("clock: using the game's own Clock setting (update at game+0x%llx, setting at +0x%zx)", game_offset(update), offset);
    return true;
}

}

namespace native_dropdown {

struct GameString {
    char* data;
    uint32_t len;
    uint32_t cap;
};

struct Functions {
    void* (*allocate)(size_t);
    void (*reserve)(GameString*, uint32_t);
    void* (*construct)(void*, float, float, float, float, void*, GameString*);
    void* (*add_child)(void*, void*, void*);
    void (*add_item)(void*, void*, uint32_t, const GameString*);
    void (*set_text)(void*, void*, const GameString*);
};

const char kPageType[] = ".?AUgeneral_tab@c_ui_main_menu_settings_view@@";
const char kItemType[] = ".?AUlist_item@?$c_ui_element_dropdown_list@I@@";
const char kListType[] = ".?AU?$c_ui_element_dropdown_list@I@@";
const char kRowType[] = "c_ui_element_named_selector@";
const char kTitle[] = "Minimap";

const char kConstruct[] =
    "4C 8B DC 49 89 5B 18 49 89 4B 08 55 56 57 48 83 EC 30 48 8B F9 C7 44 24 58 00 00 00 00 48 8D 05 ?? ?? ?? ?? 48 89 01 F3 0F 11 49 "
    "08 F3 0F 11 51 0C F3 0F 11 59 10 F3 0F 10 4C 24 70 F3 0F 11 49 14 33 ED 89 69 18 66 C7 41 1C 01 00 40 88 69 1E 48 89 69 20 C7 41 "
    "28 00 00 80 3F 48 8D 05 ?? ?? ?? ?? 48 89 01 48 8D 41 30 49 89 43 D8 48 89 28 48 89 68 08 89 68 10 66 89 69 48 8B 44 24 58 89 41 "
    "4A 40 0F B6 C5 B9 01 00 00 00 0F 57 C0 0F 2F C3 0F 47 C1 88 47 48 0F B6 47 49 0F 2F C1 0F 47 C1 88 47 49 48 8D 05 ?? ?? ?? ?? 48 "
    "89 07 48 89 6F 50 48 8D 05 ?? ?? ?? ?? 48 89 07 48 89 6F 58 48 89 6F 60 49 8B 73 38 8B 56 08 89 57 60 FF C2 48 8D 4F 58 E8 ?? ?? "
    "?? ?? 44 8B 47 60 49 FF C0 48 8B 16 48 8B 4F 58 E8 ?? ?? ?? ?? 90 89 6F 68 48 8B 0E 48 85 C9 74 ?? E8 ?? ?? ?? ?? 48 89 6E 08 48 "
    "8B C7 48 8B 5C 24 60 48 83 C4 30 5F 5E 5D C3";
const char kAddItem[] =
    "48 89 5C 24 10 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 20 4D 8B F1 41 8B F8 4C 8B FA 48 8B E9 48 8D 99 A0 00 00 00 8B 4B 10 44 "
    "8B 4B 08 41 BA 20 00 00 00 41 3B C9 75 ?? 43 8D 14 09 41 3B D2 41 0F 42 D2 48 8B CB E8 ?? ?? ?? ?? 8B 4B 10 44 8B 4B 08 41 BA 20 "
    "00 00 00 FF C1 89 4B 10 8B 43 0C FF C8 03 C1 33 D2 41 F7 F1 48 8B 03 89 3C 90";
const char kSetText[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 8B 41 60 49 8B D8 48 8B EA 48 8B F1 41 3B 40 08 75 ?? 48 8B 13 44 8B "
    "C0 48 8B 49 58 E8 ?? ?? ?? ?? 85 C0 74 ?? 8B 53 0C 48 8D 4E 58 E8 ?? ?? ?? ??";
const char kAddChild[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B F1 49 8B F8 8B 49 40 48 8B EA 44 8B 4E 38 41 3B C9 75 ?? 43 8D "
    "14 09 B8 20 00 00 00 3B D0 48 8D 4E 30 0F 42 D0 E8 ?? ?? ?? ?? 8B 4E 40 44 8B 4E 38";
const char kReserve[] = "48 89 5C 24 18 56 48 83 EC 20 BB 20 00 00 00 48 8B F1 3B D3 76 ?? 03 DB 3B DA 72 ?? 3B 59 0C 74 ?? 48 8B 09";
const char kAfterConstruct[] = "90 4C 8B C0 49 8B D4 49 8B ?? E8";
const char kNewItem[] = "B9 88 00 00 00 E8";
const char kPageFadeCode[] =
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 0F B6 41 58 48 8B F9 F3 0F 10 0D ?? ?? ?? ?? 48 8B F2 44 88 41 59 48 8B 49 60";
const char kReserveCall[] = "8B 53 0C 48 8D 4E 58 E8";

constexpr size_t kX = 0x8, kY = 0xC, kWidth = 0x10, kHeight = 0x14, kAnchor = 0x18;
constexpr size_t kChildren = 0x30, kChildCap = 0x38, kChildHead = 0x3C, kChildCount = 0x40;
constexpr size_t kInner = 0x78, kShown = 0x80;
constexpr size_t kValueCount = 0xB0, kTexts = 0xB8, kTextCap = 0xC0, kTextHead = 0xC4, kTextCount = 0xC8;
constexpr size_t kSelected = 0xD0, kCallback = 0xD8, kUser = 0xE0;
constexpr size_t kObjectSize = 0x80;
constexpr size_t kPageFade = 0x58;
constexpr size_t kFadeSlot = 30;
constexpr float kAway = 100.0f;

using InitFn = void (*)(void*, void*, void*, void*);
using FadeFn = void (*)(void*, void*, uintptr_t, void*);

struct Pair {
    void* page;
    void* made;
};

Functions g_fn{};
InitFn g_init = nullptr;
FadeFn g_fade = nullptr;
Pair g_pairs[8]{};
unsigned g_next_pair = 0;
void* g_made = nullptr;
std::atomic<bool> g_ready{false}, g_failed{false}, g_watched{false};
std::atomic<int> g_pending{-1};
const char* g_step = "";

template <typename T> T peek(const void* at, size_t offset)
{
    T v;
    memcpy(&v, static_cast<const uint8_t*>(at) + offset, sizeof(T));
    return v;
}

template <typename T> void poke(void* at, size_t offset, T v) { memcpy(static_cast<uint8_t*>(at) + offset, &v, sizeof(T)); }

bool working() { return g_ready.load() && !g_failed.load(); }

void flush()
{
    int next = g_pending.exchange(-1);
    if (next < 0 || next > 2 || !minimap_choice::can_save()) return;
    int corner = minimap_choice::take(next);
    static bool said = false;
    swml_result r = minimap_choice::save(next, corner);
    if (r != SWML_OK && !said) {
        said = true;
        slog("settings: the minimap choice could not be saved (%s)", g_v3->result_name ? g_v3->result_name(r) : "?");
    }
}

void changed(void*, void* made)
{
    if (!made) return;
    void* list = peek<void*>(made, kInner);
    if (!list) return;
    uint32_t index = peek<uint32_t>(list, kSelected);
    if (index > 2) return;
    minimap_choice::take(static_cast<int>(index));
    g_pending.store(static_cast<int>(index));
    if (!g_watched.load()) flush();
}

void* clock_row(void* page)
{
    void** items = peek<void**>(page, kChildren);
    uint32_t cap = peek<uint32_t>(page, kChildCap), head = peek<uint32_t>(page, kChildHead), count = peek<uint32_t>(page, kChildCount);
    if (!items || cap == 0 || cap > 4096 || count == 0 || count > cap) return nullptr;
    void* best = nullptr;
    float best_x = 0, best_y = 0;
    for (uint32_t i = 0; i < count; ++i) {
        void* child = items[(head + i) % cap];
        if (!child) continue;
        const char* type = game_rtti::class_of(child);
        if (!type || !strstr(type, kRowType)) continue;
        float x = peek<float>(child, kX), y = peek<float>(child, kY), w = peek<float>(child, kWidth), h = peek<float>(child, kHeight);
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h)) continue;
        if (std::fabs(x) > 10.0f || std::fabs(y) > 10.0f || w < 0.2f || w > 2.0f || h < 0.05f || h > 0.5f) continue;
        if (!best || x < best_x - 0.02f || (x < best_x + 0.02f && y > best_y)) {
            best = child;
            best_x = x;
            best_y = y;
        }
    }
    return best;
}

void fade(void* made, void* ctx, uint8_t alpha)
{
    void** table = peek<void**>(made, 0);
    auto fn = reinterpret_cast<void (*)(void*, void*, uint8_t)>(table[kFadeSlot]);
    fn(made, ctx, alpha);
}

bool listed(void* page, void* made)
{
    void** items = peek<void**>(page, kChildren);
    uint32_t cap = peek<uint32_t>(page, kChildCap), head = peek<uint32_t>(page, kChildHead), count = peek<uint32_t>(page, kChildCount);
    if (!items || cap == 0 || cap > 4096 || count == 0 || count > cap) return false;
    for (uint32_t i = 0; i < count; ++i)
        if (items[(head + i) % cap] == made) return true;
    return false;
}

bool build(void* page, void* ctx)
{
    g_step = "the Clock row wasn't found";
    void* row = clock_row(page);
    if (!row) return false;
    float x = peek<float>(row, kX), y = peek<float>(row, kY), w = peek<float>(row, kWidth), h = peek<float>(row, kHeight);
    uint32_t anchor = peek<uint32_t>(row, kAnchor);

    g_step = "no memory";
    void* made = g_fn.allocate(kObjectSize);
    if (!made) return false;
    GameString title{};
    g_fn.reserve(&title, static_cast<uint32_t>(sizeof(kTitle)));
    if (!title.data || title.cap < sizeof(kTitle)) return false;
    memcpy(title.data, kTitle, sizeof(kTitle));
    title.len = static_cast<uint32_t>(sizeof(kTitle) - 1);

    g_step = "the dropdown wasn't made as expected";
    g_fn.construct(made, x, y, w, h, nullptr, &title);
    poke<uint32_t>(made, kAnchor, anchor);
    g_fn.add_child(page, ctx, made);
    void* list = peek<void*>(made, kInner);
    const char* type = list ? game_rtti::class_of(list) : nullptr;
    if (!type || strcmp(type, kListType) != 0) {
        poke<float>(made, kX, x + kAway);
        return false;
    }

    g_step = "its choices weren't taken";
    for (uint32_t i = 0; i < 3; ++i) {
        const char* text = minimap_choice::name(static_cast<int>(i));
        GameString item{const_cast<char*>(text), static_cast<uint32_t>(strlen(text)), 32};
        g_fn.add_item(list, ctx, i, &item);
    }
    uint32_t now = static_cast<uint32_t>(minimap_choice::current());
    uint32_t text_cap = peek<uint32_t>(list, kTextCap), text_head = peek<uint32_t>(list, kTextHead);
    GameString* texts = peek<GameString*>(list, kTexts);
    void* shown = peek<void*>(list, kShown);
    if (peek<uint32_t>(list, kValueCount) != 3 || peek<uint32_t>(list, kTextCount) != 3 || text_cap < 3 || !texts || !shown || now > 2) {
        poke<float>(made, kX, x + kAway);
        return false;
    }
    poke<uint32_t>(list, kSelected, now);
    g_fn.set_text(shown, ctx, texts + (text_head + now) % text_cap);
    poke<void*>(list, kUser, made);
    poke<void (*)(void*, void*)>(list, kCallback, &changed);
    poke<float>(row, kX, x + kAway);
    g_step = "it could not be hidden with the page";
    fade(made, ctx, 0);
    g_made = made;
    g_step = "";
    return true;
}

int guarded(void* page, void* ctx)
{
    __try {
        return build(page, ctx) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

int guarded_fade(void* page, void* made, void* ctx, uint8_t alpha)
{
    __try {
        if (!listed(page, made)) return 0;
        float own = static_cast<float>(peek<uint8_t>(page, kPageFade)) / 255.0f;
        float asked = static_cast<float>(alpha) / 255.0f;
        fade(made, ctx, static_cast<uint8_t>(static_cast<int>(own * asked * 255.0f)));
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void fade_hook(void* page, void* ctx, uintptr_t alpha, void* d)
{
    g_fade(page, ctx, alpha, d);
    if (!page || g_failed.load()) return;
    for (Pair& pair : g_pairs) {
        if (pair.page != page) continue;
        int result = guarded_fade(page, pair.made, ctx, static_cast<uint8_t>(alpha));
        if (result == 0) pair = Pair{};
        if (result < 0) {
            pair = Pair{};
            g_failed.store(true);
            slog("settings: the Minimap dropdown could not follow its page (the game's code faulted), so the Minimap setting is a row of its own");
        }
        return;
    }
}

void init_hook(void* page, void* ctx, void* c, void* d)
{
    g_init(page, ctx, c, d);
    if (!page || !ctx || g_failed.load()) return;
    for (Pair& pair : g_pairs)
        if (pair.page == page) pair = Pair{};
    static bool said = false;
    g_made = nullptr;
    int result = guarded(page, ctx);
    if (result == 1) {
        g_pairs[g_next_pair++ % 8] = Pair{page, g_made};
        if (!said) {
            said = true;
            slog("settings: the Minimap dropdown is in the Clock row's place in Settings > General");
        }
        return;
    }
    g_failed.store(true);
    slog("settings: the game's dropdown could not be used (%s%s), so the Minimap setting is a row of its own", g_step,
         result < 0 ? ", the game's code faulted" : "");
}

const char* locate(const uint8_t* begin, const uint8_t* end, const uint8_t*& init, const uint8_t*& page_fade)
{
    if (!minimap_choice::can_save()) return "this SWML can't save a setting";
    if (!game_rtti::setup(g_api->game_base())) return "the game's type data wasn't found";
    const uint8_t* page = game_rtti::vtable(kPageType);
    const uint8_t* item = game_rtti::vtable(kItemType);
    if (!page || !item || !game_rtti::vtable(kListType)) return "the game's classes weren't found";
    uintptr_t slot = 0;
    memcpy(&slot, page + 8, sizeof(slot));
    init = reinterpret_cast<const uint8_t*>(game_rtti::here(slot));
    memcpy(&slot, page + kFadeSlot * 8, sizeof(slot));
    page_fade = reinterpret_cast<const uint8_t*>(game_rtti::here(slot));
    if (!game_rtti::in_code(init) || !game_rtti::in_code(page_fade) || !starts_with(page_fade, end, kPageFadeCode))
        return "the settings page's code wasn't found";

    const uint8_t* construct = find_once(begin, end, kConstruct);
    if (!construct) return "the dropdown's code wasn't found";

    const uint8_t* add_item = nullptr;
    int adds = 0;
    for (const uint8_t* at : find_all(begin, end, kAddItem)) {
        const uint8_t* stop = std::min(at + 0x3A0, end - 7);
        for (const uint8_t* i = at; i < stop; ++i) {
            if (i[0] != 0x48 || i[1] != 0x8D || i[2] != 0x05) continue;
            int32_t rel = 0;
            memcpy(&rel, i + 3, 4);
            if (i + 7 + rel != item) continue;
            add_item = at;
            ++adds;
            break;
        }
    }
    if (adds != 1) return "the dropdown's item code wasn't found";

    const uint8_t* allocate = call_after(add_item, add_item + 0x200, begin, end, kNewItem);
    if (!allocate) return "the game's allocator wasn't found";

    const uint8_t* set_text = find_once(begin, end, kSetText);
    if (!set_text) return "the game's text code wasn't found";
    const uint8_t* reserve = call_after(set_text, set_text + 0x60, begin, end, kReserveCall);
    if (!reserve || !starts_with(reserve, end, kReserve)) return "the game's string code wasn't found";

    const uint8_t* add_child = nullptr;
    int sites = 0;
    size_t after = parse_pattern(kAfterConstruct).bytes.size();
    for (const uint8_t* at = begin; at + 5 + after + 4 <= end; ++at) {
        at = static_cast<const uint8_t*>(memchr(at, 0xE8, static_cast<size_t>(end - (5 + after + 4) - at) + 1));
        if (!at) break;
        int32_t rel = 0;
        memcpy(&rel, at + 1, 4);
        if (at + 5 + rel != construct || !starts_with(at + 5, end, kAfterConstruct)) continue;
        memcpy(&rel, at + 5 + after, 4);
        const uint8_t* target = at + 5 + after + 4 + rel;
        if (sites > 0 && target != add_child) return "the game's attach code wasn't clear";
        add_child = target;
        ++sites;
    }
    if (sites == 0 || add_child < begin || add_child >= end || !starts_with(add_child, end, kAddChild)) return "the game's attach code wasn't found";

    g_fn.allocate = reinterpret_cast<void* (*)(size_t)>(const_cast<uint8_t*>(allocate));
    g_fn.reserve = reinterpret_cast<void (*)(GameString*, uint32_t)>(const_cast<uint8_t*>(reserve));
    g_fn.construct = reinterpret_cast<void* (*)(void*, float, float, float, float, void*, GameString*)>(const_cast<uint8_t*>(construct));
    g_fn.add_child = reinterpret_cast<void* (*)(void*, void*, void*)>(const_cast<uint8_t*>(add_child));
    g_fn.add_item = reinterpret_cast<void (*)(void*, void*, uint32_t, const GameString*)>(const_cast<uint8_t*>(add_item));
    g_fn.set_text = reinterpret_cast<void (*)(void*, void*, const GameString*)>(const_cast<uint8_t*>(set_text));
    slog("settings: the game's dropdown code is at game+0x%llx, +0x%llx, +0x%llx, +0x%llx, +0x%llx and +0x%llx", game_offset(construct),
         game_offset(add_child), game_offset(add_item), game_offset(set_text), game_offset(allocate), game_offset(reserve));
    return nullptr;
}

bool setup(const uint8_t* begin, const uint8_t* end)
{
    const uint8_t *init = nullptr, *page_fade = nullptr;
    const char* missing = locate(begin, end, init, page_fade);
    if (missing) {
        slog("settings: the game's dropdown isn't used (%s), so the Minimap setting is a row of its own", missing);
        return false;
    }
    if (!g_api->hook(g_mod, const_cast<uint8_t*>(page_fade), reinterpret_cast<void*>(&fade_hook), reinterpret_cast<void**>(&g_fade), "settings page fade") ||
        !g_fade) {
        slog("settings: the hook on the settings page failed, so the Minimap setting is a row of its own");
        return false;
    }
    if (!g_api->hook(g_mod, const_cast<uint8_t*>(init), reinterpret_cast<void*>(&init_hook), reinterpret_cast<void**>(&g_init), "settings page init") ||
        !g_init) {
        slog("settings: the hook on the settings page failed, so the Minimap setting is a row of its own");
        return false;
    }
    g_ready.store(true);
    return true;
}

}

namespace settings_row {

const char kPageClass[] = "general_tab@c_ui_main_menu_settings_view";
const float kGap = 0.025f;

swml_handle g_watch = 0;
swml_ui_handle g_page = 0, g_label = 0, g_button = 0;
int g_shown = -1, g_visible = -1;
unsigned g_wait = 0;
bool g_said = false, g_said_layout = false, g_said_room = false, g_said_mount = false;

void forget()
{
    g_label = g_button = 0;
    g_shown = g_visible = -1;
    g_wait = 0;
}

void say(const char* what, swml_result r)
{
    if (g_said) return;
    g_said = true;
    slog("settings: %s (%s)", what, g_v3->result_name ? g_v3->result_name(r) : "?");
}

bool place(swml_ui_rect& row)
{
    swml_ui_info page{};
    page.size = sizeof(page);
    if (g_v3->ui_inspect(g_mod, g_page, &page) != SWML_OK) return false;
    if (!std::isfinite(page.rect.width) || !std::isfinite(page.rect.height) || page.rect.height <= 0) return false;
    uint32_t count = 0;
    swml_result r = g_v3->ui_children(g_mod, g_page, nullptr, 0, &count);
    if ((r != SWML_OK && r != SWML_BUFFER_SMALL) || count == 0 || count > 512) return false;
    std::vector<swml_ui_handle> children(count);
    if (g_v3->ui_children(g_mod, g_page, children.data(), count, &count) != SWML_OK) return false;
    children.resize(std::min<size_t>(children.size(), count));
    struct Column {
        float left = 0, bottom = 0, width = 0, height = 0;
    };
    std::vector<Column> columns;
    std::string seen;
    for (swml_ui_handle child : children) {
        swml_ui_info info{};
        info.size = sizeof(info);
        if (g_v3->ui_inspect(g_mod, child, &info) != SWML_OK) return false;
        const swml_ui_rect& c = info.rect;
        if (c.anchor > SWML_UI_BOTTOM_RIGHT || !std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.width) || !std::isfinite(c.height) ||
            c.height < 0)
            return false;
        float across = float(c.anchor % 3) * 0.5f, down = float(c.anchor / 3) * 0.5f;
        float left = c.x + page.rect.width * across - c.width * across;
        float bottom = -c.y + page.rect.height * down + c.height * (1 - down);
        if (!g_said_layout && seen.size() < 900) {
            char one[64];
            snprintf(one, sizeof(one), " %.2f,%.2f,%.2f,%.2f", left, bottom - c.height, c.width, c.height);
            seen += one;
        }
        if (c.width <= 0 || c.height <= 0) continue;
        Column* column = nullptr;
        for (Column& k : columns)
            if (std::fabs(k.left - left) < 0.02f) column = &k;
        if (!column) {
            columns.push_back(Column{left, 0, 0, 0});
            column = &columns.back();
        }
        if (bottom >= column->bottom) {
            column->bottom = bottom;
            column->width = c.width;
            column->height = c.height;
        }
    }
    if (!g_said_layout) {
        g_said_layout = true;
        slog("settings: the page is %.2f by %.2f with %zu parts (left, top, width, height):%s", page.rect.width, page.rect.height, children.size(),
             seen.c_str());
    }
    std::sort(columns.begin(), columns.end(), [](const Column& a, const Column& b) { return a.left < b.left; });
    for (const Column& k : columns) {
        float height = std::max(k.height, 0.2f);
        if (k.width < 0.2f || k.left < -0.01f || k.left + k.width > page.rect.width + 0.01f) continue;
        if (k.bottom + kGap + height + kGap > page.rect.height) continue;
        row = swml_ui_rect{k.left, -k.bottom - kGap, k.width, height, SWML_UI_TOP_LEFT};
        return true;
    }
    if (!g_said_room) {
        g_said_room = true;
        slog("settings: no column of the page has room for the Minimap row");
    }
    return false;
}

void create()
{
    if (g_button || native_dropdown::working()) return;
    if (g_wait > 0) {
        --g_wait;
        return;
    }
    g_wait = 60;
    int active = 0;
    swml_result r = g_v4->ui_settings_page_active(g_mod, g_page, &active);
    if (r != SWML_OK) {
        say("the game's settings page isn't known to this SWML", r);
        return;
    }
    swml_ui_rect row{};
    if (!place(row)) return;
    int now = minimap_choice::current();
    swml_ui_desc d{};
    d.size = sizeof(d);
    d.kind = SWML_UI_LABEL;
    d.rect = swml_ui_rect{row.x, row.y, row.width, row.height * 0.45f, SWML_UI_TOP_LEFT};
    d.text = "Minimap";
    d.foreground = 0xFFE6E6E6;
    d.font_size = 0.8f;
    d.text_align = SWML_UI_MIDDLE_LEFT;
    d.visible = active != 0;
    d.enabled = 1;
    r = g_v3->ui_create(g_mod, g_page, &d, &g_label);
    if (r != SWML_OK || !g_label) {
        g_label = 0;
        say("the Minimap row could not be added", r);
        return;
    }
    d.kind = SWML_UI_BUTTON;
    d.rect = swml_ui_rect{row.x, row.y - row.height * 0.5f, row.width, row.height * 0.45f, SWML_UI_TOP_LEFT};
    d.text = minimap_choice::name(now);
    d.background = 0xFF27292A;
    d.hover = 0xFFB49140;
    d.pressed = 0xFF5678C0;
    d.text_align = SWML_UI_CENTER;
    r = g_v3->ui_create(g_mod, g_page, &d, &g_button);
    if (r != SWML_OK || !g_button) {
        g_button = 0;
        g_v3->ui_destroy(g_mod, g_label);
        g_label = 0;
        say("the Minimap button could not be added", r);
        return;
    }
    g_shown = now;
    g_visible = active != 0;
    slog("settings: Minimap row added to Settings > General at %.2f, %.2f, %.2f wide", row.x, -row.y, row.width);
}

void sync()
{
    if (!g_button) return;
    int active = 0;
    if (g_v4->ui_settings_page_active(g_mod, g_page, &active) != SWML_OK) active = 0;
    active = active != 0;
    if (active != g_visible) {
        g_v3->ui_set_visible(g_mod, g_label, active);
        g_v3->ui_set_visible(g_mod, g_button, active);
        g_visible = active;
    }
    int now = minimap_choice::current();
    if (now != g_shown && g_v3->ui_set_text(g_mod, g_button, minimap_choice::name(now)) == SWML_OK) g_shown = now;
}

void click()
{
    int next = (minimap_choice::current() + 1) % 3;
    int corner = minimap_choice::take(next);
    swml_result r = minimap_choice::save(next, corner);
    if (r != SWML_OK) say("the minimap choice could not be saved", r);
    if (g_v3->ui_set_text(g_mod, g_button, minimap_choice::name(next)) == SWML_OK) g_shown = next;
}

void on_ui(const swml_ui_event* event, void*)
{
    switch (event->kind) {
    case SWML_UI_MOUNT:
        g_page = event->root;
        forget();
        if (!g_said_mount) {
            g_said_mount = true;
            slog("settings: the game's settings page is there");
        }
        create();
        break;
    case SWML_UI_UPDATE:
        if (event->root != g_page) {
            g_page = event->root;
            forget();
        }
        native_dropdown::flush();
        create();
        sync();
        break;
    case SWML_UI_CLICK:
        if (event->root == g_page && g_button && event->element == g_button) click();
        break;
    case SWML_UI_UNMOUNT:
        if (event->root == g_page) {
            g_page = 0;
            forget();
        }
        break;
    default:
        break;
    }
}

bool setup()
{
    if (!g_v3 || g_v3->size < offsetof(swml_api_v3, ui_set_text) + sizeof(void*) || !g_v3->setting_write || !g_v3->ui_create ||
        !g_v3->ui_destroy || !g_v3->ui_children || !g_v3->ui_inspect || !g_v3->ui_set_text) {
        slog("settings: this SWML can't add to the game's settings screen");
        return false;
    }
    if (!g_v4 || !(g_v4->capabilities() & SWML_V4_CAP_UI_SETTINGS_PAGES)) {
        slog("settings: this SWML can't tell when the game's settings page is open");
        return false;
    }
    if (g_v3->ui_enable(g_mod) != SWML_OK) return false;
    swml_result r = g_v3->ui_watch(g_mod, kPageClass, &on_ui, nullptr, &g_watch);
    if (r != SWML_OK) {
        slog("settings: could not watch the game's settings page (%s)", g_v3->result_name ? g_v3->result_name(r) : "?");
        return false;
    }
    native_dropdown::g_watched.store(true);
    return true;
}

}

namespace players {

const char kTopic[] = "roadworks_core.players";
const ULONGLONG kFreshMs = 5000;
const size_t kEach = 12, kMost = 64;

swml_handle g_handle = 0;
SRWLOCK g_blips_lock = SRWLOCK_INIT;
std::vector<minimap::Blip> g_blips;
ULONGLONG g_received_ms = 0;
std::atomic<bool> g_said{false};

void on_message(const swml_event* event, void*)
{
    if (!event || !event->data || event->data_size < offsetof(swml_network_message, data)) return;
    auto message = static_cast<const swml_network_message*>(event->data);
    if (message->data_size < 1 || message->data_size > SWML_NET_MAX_PAYLOAD) return;
    if (offsetof(swml_network_message, data) + message->data_size > event->data_size) return;
    size_t count = message->data[0];
    if (count > kMost || message->data_size != 1 + count * kEach) return;
    hello::tell(message->peer);
    std::vector<minimap::Blip> blips(count);
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* at = message->data + 1 + i * kEach;
        float x = 0, z = 0;
        memcpy(&x, at, 4);
        memcpy(&z, at + 4, 4);
        if (!std::isfinite(x) || !std::isfinite(z) || std::fabs(x) > 1e6f || std::fabs(z) > 1e6f) return;
        blips[i].x = x;
        blips[i].z = z;
        blips[i].r = at[8];
        blips[i].g = at[9];
        blips[i].b = at[10];
        blips[i].party = (at[11] & 1) != 0;
    }
    {
        Lock lock(g_blips_lock);
        g_blips.swap(blips);
        g_received_ms = GetTickCount64();
    }
    if (count > 0 && !g_said.exchange(true)) slog("players: the server sends where other players are");
}

void current(std::vector<minimap::Blip>& out)
{
    out.clear();
    Lock lock(g_blips_lock);
    if (g_blips.empty() || GetTickCount64() - g_received_ms > kFreshMs) return;
    out = g_blips;
}

bool setup()
{
    if (!g_v2) return false;
    swml_result r = g_v2->subscribe(g_mod, kTopic, &on_message, nullptr, &g_handle);
    if (r != SWML_OK) {
        slog("players: could not listen for %s (%d)", kTopic, r);
        return false;
    }
    return true;
}

}

namespace party_routes {

const char kTopic[] = "roadworks_core.party_routes";
const ULONGLONG kFreshMs = 10000;
const size_t kEach = 20, kMost = 7;

struct Leg {
    double fx = 0, fz = 0, tx = 0, tz = 0;
    uint8_t r = 255, g = 255, b = 255;
};

swml_handle g_handle = 0;
SRWLOCK g_legs_lock = SRWLOCK_INIT;
Leg g_legs[kMost];
int g_leg_count = 0;
ULONGLONG g_received_ms = 0;
std::atomic<bool> g_said{false};

void on_message(const swml_event* event, void*)
{
    if (!event || !event->data || event->data_size < offsetof(swml_network_message, data)) return;
    auto message = static_cast<const swml_network_message*>(event->data);
    if (message->data_size < 1 || message->data_size > SWML_NET_MAX_PAYLOAD) return;
    if (offsetof(swml_network_message, data) + message->data_size > event->data_size) return;
    size_t count = message->data[0];
    if (count > kMost || message->data_size != 1 + count * kEach) return;
    Leg legs[kMost];
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* at = message->data + 1 + i * kEach;
        float v[4];
        memcpy(v, at, sizeof(v));
        for (float f : v)
            if (!std::isfinite(f) || std::fabs(f) > 1e6f) return;
        legs[i].fx = v[0], legs[i].fz = v[1], legs[i].tx = v[2], legs[i].tz = v[3];
        legs[i].r = at[16], legs[i].g = at[17], legs[i].b = at[18];
    }
    hello::tell(message->peer);
    {
        Lock lock(g_legs_lock);
        for (size_t i = 0; i < count; ++i) g_legs[i] = legs[i];
        g_leg_count = static_cast<int>(count);
        g_received_ms = GetTickCount64();
    }
    if (count > 0 && !g_said.exchange(true)) slog("party: the server sends where your party's members are going");
}

int current(Leg* out)
{
    Lock lock(g_legs_lock);
    if (g_leg_count == 0 || GetTickCount64() - g_received_ms > kFreshMs) return 0;
    for (int i = 0; i < g_leg_count; ++i) out[i] = g_legs[i];
    return g_leg_count;
}

bool setup()
{
    if (!g_v2) return false;
    return g_v2->subscribe(g_mod, kTopic, &on_message, nullptr, &g_handle) == SWML_OK;
}

}

namespace routes {

struct Done {
    minimap::Mark marks[minimap::kMaxMarks];
    int count = 0;
    party_routes::Leg legs[party_routes::kMost];
    int leg_count = 0;
    double x = 0, z = 0;
    bool pinned = false;
    double pin_x = 0, pin_z = 0;
    unsigned version = 0;
    bool any = false;
};

const uint8_t kPinGrey = 90;

std::shared_ptr<const std::vector<minimap::Line>> g_lines;
std::atomic<bool> g_said{false};
std::atomic<bool> g_paused{false};

void publish(std::shared_ptr<const std::vector<minimap::Line>> lines)
{
    Lock lock(g_lock);
    g_lines = std::move(lines);
}

void update(route::Graph& graph, unsigned version, Done& done)
{
    Player p;
    {
        Lock lock(g_lock);
        p = g_player;
    }
    minimap::Mark marks[minimap::kMaxMarks];
    int count = waypoints::current(marks);
    party_routes::Leg legs[party_routes::kMost];
    int leg_count = party_routes::current(legs);
    if ((count == 0 && leg_count == 0 && !p.pinned) || graph.size() == 0 || g_paused.load()) {
        if (done.any) {
            publish(nullptr);
            done = Done{};
        }
        return;
    }
    if (!p.valid || GetTickCount64() - p.seen_ms > 500) return;
    bool same = done.any && done.count == count && done.leg_count == leg_count && done.version == version && std::hypot(p.x - done.x, p.z - done.z) < 10.0 &&
                done.pinned == p.pinned && (!p.pinned || (done.pin_x == p.pin_x && done.pin_z == p.pin_z));
    for (int i = 0; same && i < leg_count; ++i)
        same = legs[i].tx == done.legs[i].tx && legs[i].tz == done.legs[i].tz && legs[i].r == done.legs[i].r && legs[i].g == done.legs[i].g &&
               legs[i].b == done.legs[i].b && std::hypot(legs[i].fx - done.legs[i].fx, legs[i].fz - done.legs[i].fz) < 10.0;
    for (int i = 0; same && i < count; ++i)
        same = marks[i].x == done.marks[i].x && marks[i].z == done.marks[i].z && marks[i].r == done.marks[i].r && marks[i].g == done.marks[i].g &&
               marks[i].b == done.marks[i].b;
    if (same) return;
    auto lines = std::make_shared<std::vector<minimap::Line>>();
    size_t pins = 0;
    if (p.pinned && std::hypot(p.pin_x - p.x, p.pin_z - p.z) >= 30.0) {
        minimap::Line line;
        line.tx = p.pin_x;
        line.tz = p.pin_z;
        line.r = line.g = line.b = kPinGrey;
        line.own = true;
        if (!graph.find(p.x, p.y, p.z, p.pin_x, p.pin_z, line.xz, line.half) || line.xz.size() < 4) {
            line.xz = {static_cast<float>(p.x), static_cast<float>(p.z), static_cast<float>(p.pin_x), static_cast<float>(p.pin_z)};
            line.half = {0.0f, 0.0f};
            line.plain = true;
        }
        lines->push_back(std::move(line));
        ++pins;
    }
    for (int i = 0; i < count; ++i) {
        if (std::hypot(marks[i].x - p.x, marks[i].z - p.z) < 30.0) continue;
        minimap::Line line;
        line.tx = marks[i].x;
        line.tz = marks[i].z;
        line.r = marks[i].r;
        line.g = marks[i].g;
        line.b = marks[i].b;
        if (graph.find(p.x, p.y, p.z, marks[i].x, marks[i].z, line.xz, line.half) && line.xz.size() >= 4) lines->push_back(std::move(line));
    }
    if (lines->size() > pins && !g_said.exchange(true)) slog("routes: the way to your job is drawn along the roads");
    for (int i = 0; i < leg_count; ++i) {
        if (std::hypot(legs[i].tx - legs[i].fx, legs[i].tz - legs[i].fz) < 30.0) continue;
        minimap::Line line;
        line.tx = legs[i].tx;
        line.tz = legs[i].tz;
        line.r = legs[i].r;
        line.g = legs[i].g;
        line.b = legs[i].b;
        line.loose = true;
        if (!graph.find(legs[i].fx, NAN, legs[i].fz, legs[i].tx, legs[i].tz, line.xz, line.half) || line.xz.size() < 4) {
            line.xz = {static_cast<float>(legs[i].fx), static_cast<float>(legs[i].fz), static_cast<float>(legs[i].tx), static_cast<float>(legs[i].tz)};
            line.half = {0.0f, 0.0f};
            line.plain = true;
        }
        lines->push_back(std::move(line));
    }
    publish(lines);
    for (int i = 0; i < count; ++i) done.marks[i] = marks[i];
    for (int i = 0; i < leg_count; ++i) done.legs[i] = legs[i];
    done.leg_count = leg_count;
    done.count = count;
    done.x = p.x;
    done.z = p.z;
    done.pinned = p.pinned;
    done.pin_x = p.pin_x;
    done.pin_z = p.pin_z;
    done.version = version;
    done.any = true;
}

}

std::wstring g_stormworks_data, g_game_tiles;

uint64_t tiles_signature()
{
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* data, size_t n) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
    };
    std::wstring base = g_stormworks_data + L"\\working\\mods_temp";
    WIN32_FIND_DATAW dir{};
    HANDLE hd = FindFirstFileW((base + L"\\*").c_str(), &dir);
    if (hd == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!(dir.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || dir.cFileName[0] == L'.') continue;
        WIN32_FIND_DATAW fd{};
        HANDLE hf = FindFirstFileW((base + L"\\" + dir.cFileName + L"\\data\\tiles\\volcanic_*_map_geometry.bin").c_str(), &fd);
        if (hf == INVALID_HANDLE_VALUE) continue;
        do {
            mix(dir.cFileName, wcslen(dir.cFileName) * sizeof(wchar_t));
            mix(fd.cFileName, wcslen(fd.cFileName) * sizeof(wchar_t));
            mix(&fd.nFileSizeLow, sizeof(fd.nFileSizeLow));
            mix(&fd.ftLastWriteTime, sizeof(fd.ftLastWriteTime));
        } while (FindNextFileW(hf, &fd));
        FindClose(hf);
    } while (FindNextFileW(hd, &dir));
    FindClose(hd);
    return h == 1469598103934665603ull ? 0 : h;
}

DWORD WINAPI file_thread(void*)
{
    uint64_t loaded = ~0ull, last = ~0ull;
    route::Graph graph;
    unsigned graph_version = 0;
    routes::Done done;
    for (unsigned tick = 0;; ++tick) {
        if (tick % 8 != 0) {
            routes::update(graph, graph_version, done);
            Sleep(250);
            continue;
        }
        Settings s = read_settings();
        g_hide_clock.store(s.hide_clock, std::memory_order_relaxed);
        g_items.store(s.items, std::memory_order_relaxed);
        knife::g_volume.store(static_cast<int>(s.knife_volume), std::memory_order_relaxed);
        g_server_temperature.store(s.server_temperature, std::memory_order_relaxed);
        {
            Lock lock(g_lock);
            g_settings = s;
        }
        season::check_fresh();
        uint64_t now = tiles_signature();
        if (now == last && now != loaded) {
            std::vector<minimap::Tile> tiles;
            std::wstring from;
            int count = now ? minimap::load_session_tiles(g_stormworks_data, tiles, &from) : 0;
            int base = count > 0 && !g_game_tiles.empty() ? minimap::load_tiles_from(g_game_tiles, tiles, true) : 0;
            std::vector<minimap::Vertex> vertices;
            minimap::build_vertices(tiles, vertices);
            ULONGLONG began = GetTickCount64();
            route::Ground ground;
            route::load_ground(tiles, g_game_tiles.empty() ? std::wstring() : g_game_tiles + L"\\..\\..", ground);
            graph.build(tiles, ground);
            ++graph_version;
            if (count > 0)
                slog("routes: %zu road cells, %zu with a height from %d map files, %zu with a bridge or tunnel, %zu on a one-way road, %zu underpasses, %zu tunnels, %zu cells of dirt road, %zu roundabouts, %zu at 130 km/h, %zu at 50, %d parts, read in %llu ms",
                     graph.road_cells(), graph.measured_cells(), ground.files, graph.stacked_cells(), graph.one_way_cells(), graph.tunnels(), graph.bores_linked(), graph.dirt_cells(), graph.roundabouts(), graph.highway_cells(), graph.town_cells(), graph.parts(),
                     static_cast<unsigned long long>(GetTickCount64() - began));
            if (count > 0)
                slog("minimap: %d map tiles from %ls and %d of the game's own, %zu triangles", count, from.c_str(), base, vertices.size() / 3);
            else if (loaded != ~0ull) slog("minimap: this session has no map mod, so the minimap is hidden");
            Lock lock(g_lock);
            g_map = std::move(vertices);
            ++g_map_version;
            loaded = now;
        }
        last = now;
        routes::update(graph, graph_version, done);
        Sleep(250);
    }
}

void renderer_log(const char* text) { slog("minimap: %s", text); }

void icons_log(const char* text) { slog("icons: %s", text); }

const char* const kWheatTile = item_icon::kTile;

struct Slot {
    HGLRC context = nullptr;
    minimap::Renderer* renderer = nullptr;
    icons::Painter* painter = nullptr;
    unsigned version = 0;
    ULONGLONG used_ms = 0;
};

std::atomic<bool> g_map_done{false};

Slot* drawing_slot()
{
    static Slot slots[4];

    HGLRC current = wglGetCurrentContext();
    if (!current) return nullptr;
    Slot* slot = nullptr;
    Slot* oldest = &slots[0];
    for (Slot& s : slots) {
        if (s.context == current) slot = &s;
        if (s.used_ms < oldest->used_ms) oldest = &s;
    }
    if (!slot) {
        slot = oldest;
        delete slot->renderer;
        slot->renderer = new minimap::Renderer();
        slot->renderer->log = &renderer_log;
        if (slot->painter && slot->painter->painted()) slot->painter->frame(false);
        delete slot->painter;
        slot->painter = new icons::Painter();
        slot->painter->say = &icons_log;
        if (!g_game_tiles.empty()) {
            std::wstring ui = g_game_tiles + L"\\..\\..\\graphics\\ui\\";
            slot->painter->add(ui + L"gameicons3\\atlas_gameicons3.txtr", ui + L"gameicons3\\atlas_gameicons3.xml", "knife, traffic cone and wheat icons",
                               {{"item_whistle", &icons::knife}, {"item_c4", &icons::cone}, {kWheatTile, &icons::wheat}});
            slot->painter->add(ui + L"gameicons3\\atlas_gameicons3.txtr", ui + L"gameicons3\\atlas_gameicons3.xml", "beer icon in place of flaregun ammo", {{"item_flaregun_ammo", &icons::beer}}, kBeerFlare);
            slot->painter->add(ui + L"gameicons3\\atlas_gameicons3.txtr", ui + L"gameicons3\\atlas_gameicons3.xml", "beer icon in place of SMG ammo", {{"item_smg_ammo", &icons::beer}}, kBeerSmg);
            slot->painter->add(ui + L"gameicons3\\atlas_gameicons3.txtr", ui + L"gameicons3\\atlas_gameicons3.xml", "6 pack icon in place of flaregun ammo", {{"item_flaregun_ammo", &icons::pack}}, kPack);
            slot->painter->add(ui + L"gameicons3\\atlas_gameicons3.txtr", ui + L"gameicons3\\atlas_gameicons3.xml", "breathalyzer icon in place of the C4 detonator", {{"item_c4_detonator", &icons::meter}}, kMeter);
        }
        slot->context = current;
        slot->version = 0;
    }
    slot->used_ms = GetTickCount64();
    return slot;
}

void draw_big_map(minimap::Renderer* renderer, const Player& p, const std::shared_ptr<const std::vector<minimap::Line>>& lines, int width, int height, bool in_place)
{
    minimap::Mark marks[minimap::kMaxMarks];
    int count = waypoints::current(marks);
    bool loose = false;
    if (lines)
        for (const minimap::Line& line : *lines) loose = loose || line.loose || line.own;
    if (count == 0 && !loose) return;
    static int told = 0;
    if (!minimap::map_view_ok(p.map_view, width, height)) {
        if (told != 2) slog("routes: the big map's view does not read as expected, so no routes are drawn on it");
        told = 2;
        return;
    }
    std::vector<minimap::Line> straight;
    for (int i = 0; i < count; ++i) {
        bool routed = false;
        if (lines)
            for (const minimap::Line& line : *lines)
                routed = routed || (line.xz.size() >= 4 && std::fabs(marks[i].x - line.tx) < 1.0 && std::fabs(marks[i].z - line.tz) < 1.0);
        if (routed || std::hypot(marks[i].x - p.x, marks[i].z - p.z) < 30.0) continue;
        minimap::Line line;
        line.xz = {static_cast<float>(p.x), static_cast<float>(p.z), static_cast<float>(marks[i].x), static_cast<float>(marks[i].z)};
        line.half = {0.0f, 0.0f};
        line.tx = marks[i].x, line.tz = marks[i].z;
        line.r = marks[i].r, line.g = marks[i].g, line.b = marks[i].b;
        straight.push_back(std::move(line));
    }
    std::vector<minimap::Vertex> shapes;
    if (lines) minimap::Renderer::map_shapes(shapes, *lines, marks, count, p.x, p.z, p.map_view, width, height);
    minimap::Renderer::map_shapes(shapes, straight, marks, count, p.x, p.z, p.map_view, width, height);
    if (!shapes.empty() && told != 1) {
        slog("routes: the way to your job is drawn on the big map too");
        told = 1;
    }
    renderer->overlay(width, height, shapes, in_place);
}

void map_state::over_map()
{
    Settings s;
    Player p;
    std::shared_ptr<const std::vector<minimap::Line>> lines;
    {
        Lock lock(g_lock);
        s = g_settings;
        p = g_player;
        lines = routes::g_lines;
    }
    if (!s.map_routes || !p.valid || p.photo || !p.map_open || GetTickCount64() - p.seen_ms > 500) return;
    GLint area[4] = {};
    glGetIntegerv(GL_VIEWPORT, area);
    if (area[2] < 64 || area[3] < 64) return;
    Slot* slot = drawing_slot();
    if (!slot || slot->renderer->failed()) return;
    draw_big_map(slot->renderer, p, lines, area[2], area[3], true);
    g_map_done.store(true, std::memory_order_relaxed);
}

void draw_screen(void* hdc, Slot* slot, bool map_done)
{
    static bool reported = false;

    minimap::Renderer* renderer = slot->renderer;
    Settings s;
    Player p;
    std::shared_ptr<const std::vector<minimap::Line>> lines;
    {
        Lock lock(g_lock);
        s = g_settings;
        p = g_player;
        lines = routes::g_lines;
        if (g_map_version != slot->version) {
            renderer->set_map(g_map);
            slot->version = g_map_version;
        }
    }
    if (renderer->failed()) {
        if (!reported) {
            reported = true;
            g_api->set_status(g_mod, "Minimap off: it can't be drawn with this graphics driver (see log)");
        }
        return;
    }
    if (!p.valid || p.photo || GetTickCount64() - p.seen_ms > 500) return;

    HWND window = WindowFromDC(static_cast<HDC>(hdc));
    RECT rect{};
    if (!window || IsIconic(window) || !GetClientRect(window, &rect)) return;
    if (p.map_open) {
        int width = rect.right - rect.left, height = rect.bottom - rect.top;
        if (!s.map_routes || width < 64 || height < 64) return;
        if (!map_done) draw_big_map(renderer, p, lines, width, height, false);
        return;
    }
    if (!s.enabled) return;

    static double zoom = 1.0;
    static ULONGLONG zoom_ms = 0;
    ULONGLONG now = GetTickCount64();
    double dt = zoom_ms ? std::min(static_cast<double>(now - zoom_ms) / 1000.0, 0.25) : 0.0;
    zoom_ms = now;
    double want = s.speed_zoom ? minimap::zoom_for_speed(p.speed) : 1.0;
    zoom += (want - zoom) * (1.0 - std::exp(-dt / (want > zoom ? 0.6 : 0.5)));

    std::vector<minimap::Blip> blips;
    players::current(blips);

    minimap::View view;
    view.lines = lines.get();
    view.blips = &blips;
    view.x = p.x;
    view.z = p.z;
    view.heading = p.heading;
    view.range_m = s.range * zoom;
    view.rotate = s.rotate;
    view.corner = s.corner;
    view.size = s.size / 100.0;
    view.margin_x = s.margin / 100.0;
    view.margin_y = s.margin_y / 100.0;
    view.opacity = s.opacity / 100.0;
    view.mark_count = waypoints::current(view.marks);
    party_routes::Leg legs[party_routes::kMost];
    int leg_count = party_routes::current(legs);
    for (int i = 0; i < leg_count && view.goal_count < minimap::kMaxGoals; ++i) {
        bool known = false;
        for (int k = 0; k < view.goal_count; ++k) known = known || std::hypot(view.goals[k].x - legs[i].tx, view.goals[k].z - legs[i].tz) < 5.0;
        if (known) continue;
        minimap::Mark& goal = view.goals[view.goal_count++];
        goal.x = legs[i].tx, goal.z = legs[i].tz;
        goal.r = legs[i].r, goal.g = legs[i].g, goal.b = legs[i].b;
    }
    renderer->draw(rect.right - rect.left, rect.bottom - rect.top, view);
}

void draw_beer(void* hdc, Slot* slot, bool ours)
{
    static double shown = 0;
    static double seconds = 0;
    static ULONGLONG last_ms = 0;
    if (!ours) beer::clear();
    ULONGLONG now = GetTickCount64();
    double dt = last_ms ? std::min(static_cast<double>(now - last_ms) / 1000.0, 0.25) : 0.0;
    last_ms = now;
    double want = beer::strength();
    shown = ours ? shown + (want - shown) * (1.0 - std::exp(-dt / 1.5)) : 0.0;
    beer::g_level.store(shown < 0.004 ? 0.0 : shown, std::memory_order_relaxed);
    beer::g_level_ms.store(now, std::memory_order_relaxed);
    if (shown < 0.004 || slot->renderer->failed()) return;
    seconds += dt;
    Player p;
    {
        Lock lock(g_lock);
        p = g_player;
    }
    if (!p.valid || p.map_open || now - p.seen_ms > 500) return;
    HWND window = WindowFromDC(static_cast<HDC>(hdc));
    RECT rect{};
    if (!window || IsIconic(window) || !GetClientRect(window, &rect)) return;
    slot->renderer->sway(rect.right - rect.left, rect.bottom - rect.top, shown, seconds);
}

void on_present(void* hdc, void*)
{
    bool map_done = g_map_done.exchange(false, std::memory_order_relaxed);
    if (!hdc) return;
    Slot* slot = drawing_slot();
    if (!slot) return;
    bool ours = g_items.load(std::memory_order_relaxed) && on_roadworks();
    slot->painter->frame(ours, &item_here);
    draw_screen(hdc, slot, map_done);
    draw_beer(hdc, slot, ours);
}

namespace hidden_parts {

using AddFn = void* (*)(void*, void*, uint8_t*);

const char kAdd[] = "48 89 5C 24 10 48 89 6C 24 18 56 57 41 54 41 56 41 57 48 83 EC 20 49 8B F0 4C 8B FA 4C 8B F1 40 32 ED 45 33 E4 45 8B CC 44 8B 41 70";
const uint8_t kLayout[] = {0x8B, 0x86, 0xB4, 0x02, 0x00, 0x00};
constexpr size_t kBody = 0x140, kName = 0x288, kNameSize = 0x290, kFlags = 0x2B8;
constexpr uint32_t kHidden = 0x20000000;
const ULONGLONG kFreshMs = 3000;
const char kServer[] = "roadwork";

AddFn g_add = nullptr;
SRWLOCK g_names_lock = SRWLOCK_INIT;
std::vector<std::string> g_names;
bool g_session = false, g_read = false, g_said = false;
ULONGLONG g_read_ms = 0;

char small(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

void stems(const std::wstring& folder, const wchar_t* ending)
{
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((folder + L"\\*" + ending).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring file = fd.cFileName;
        size_t dot = file.find_last_of(L'.');
        if (dot == std::wstring::npos || dot == 0 || dot > 120) continue;
        std::string name;
        for (size_t i = 0; i < dot; ++i) {
            if (file[i] > 126 || file[i] < 32) {
                name.clear();
                break;
            }
            name.push_back(small(static_cast<char>(file[i])));
        }
        if (!name.empty()) g_names.push_back(name);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void refresh()
{
    ULONGLONG now = GetTickCount64();
    if (g_read && now - g_read_ms < kFreshMs) return;
    g_read = true;
    g_read_ms = now;
    g_names.clear();
    g_session = false;
    if (g_stormworks_data.empty()) return;
    std::wstring base = g_stormworks_data + L"\\working\\mods_temp";
    WIN32_FIND_DATAW dir{};
    HANDLE h = FindFirstFileW((base + L"\\*").c_str(), &dir);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(dir.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || dir.cFileName[0] == L'.') continue;
        std::wstring folder = base + L"\\" + dir.cFileName;
        std::vector<uint8_t> about;
        if (minimap::read_file(folder + L"\\mod.xml", about) && about.size() < (1u << 20)) {
            for (uint8_t& c : about) c = static_cast<uint8_t>(small(static_cast<char>(c)));
            const size_t n = sizeof(kServer) - 1;
            for (size_t i = 0; i + n <= about.size() && !g_session; ++i) g_session = memcmp(about.data() + i, kServer, n) == 0;
        }
        stems(folder + L"\\data\\components", L".bin");
        stems(folder + L"\\data\\definitions", L".xml");
    } while (FindNextFileW(h, &dir));
    FindClose(h);
    std::sort(g_names.begin(), g_names.end());
}

bool read_part(const uint8_t* part, char* name, size_t room, uint32_t* flags)
{
    __try {
        memcpy(flags, part + kFlags, 4);
        if (!(*flags & kHidden)) return false;
        const char* data = nullptr;
        uint32_t size = 0;
        memcpy(&data, part + kName, sizeof(data));
        memcpy(&size, part + kNameSize, 4);
        if (!data || size == 0 || size >= room) return false;
        for (uint32_t i = 0; i < size; ++i) name[i] = small(data[i]);
        name[size] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ours(const char* name)
{
    Lock lock(g_names_lock);
    refresh();
    return g_session && std::binary_search(g_names.begin(), g_names.end(), std::string(name));
}

void* add_hook(void* list, void* ctx, uint8_t* part)
{
    char name[128];
    uint32_t flags = 0;
    if (part && read_part(part, name, sizeof(name), &flags) && ours(name)) {
        if (!g_said) slog("parts: the hidden parts of the Roadworks servers are kept out of the inventory");
        g_said = true;
        return nullptr;
    }
    return g_add(list, ctx, part);
}

void setup(const uint8_t* begin, const uint8_t* end)
{
    const uint8_t* add = find_once(begin, end, kAdd);
    bool known = false;
    for (const uint8_t* at = add; add && at + kBody < end && at < add + kBody && !known; ++at) known = memcmp(at, kLayout, sizeof(kLayout)) == 0;
    if (!known) {
        slog("parts: the game's inventory list code wasn't found, so hidden parts are left to the game and other mods");
        return;
    }
    if (!g_api->hook(g_mod, const_cast<uint8_t*>(add), reinterpret_cast<void*>(&add_hook), reinterpret_cast<void**>(&g_add), "inventory part") || !g_add) {
        slog("parts: the game's inventory list code could not be reached, so hidden parts are left to the game and other mods");
        return;
    }
    slog("parts: hidden parts of the Roadworks servers stay out of the inventory, also with a mod that shows hidden parts");
}

}

}

#ifdef ROADWORKS_CLIENT_TEST
extern "C" __declspec(dllexport) void* rwc_dropdown_functions(int again)
{
    if (again) native_dropdown::g_failed.store(false);
    return &native_dropdown::g_fn;
}

extern "C" __declspec(dllexport) void rwc_routes(int on) { routes::g_paused.store(on == 0); }

extern "C" __declspec(dllexport) void rwc_tipsy(void* mix, void* send, void* push, double level, int slip)
{
    if (mix) tipsy::g_mix = reinterpret_cast<tipsy::MixFn>(mix);
    if (send) tipsy::g_send = reinterpret_cast<tipsy::SendFn>(send);
    if (push) tipsy::g_push = reinterpret_cast<tipsy::PushFn>(push);
    beer::g_level.store(level);
    beer::g_level_ms.store(GetTickCount64() + (level > 0 ? 600000 : 0));
    tipsy::g_hands.set(static_cast<drunk::Slip>(slip));
}

extern "C" __declspec(dllexport) const void* rwc_type(const char* name) { return game_rtti::vtable(name); }

extern "C" __declspec(dllexport) int rwc_sips(int set)
{
    Lock lock(beer::g_beer_lock);
    if (set >= 0) beer::g_sips = set, beer::g_at_ms = GetTickCount64(), beer::g_sip_ms = 0;
    return static_cast<int>(beer::g_sips * 1000.0 + 0.5);
}

extern "C" __declspec(dllexport) void rwc_on_roadworks(int on) { g_core_forced.store(on); }

extern "C" __declspec(dllexport) int rwc_eye(void* eye)
{
    int known = hold::g_eye != nullptr;
    hold::g_eye = reinterpret_cast<hold::EyeFn>(eye);
    return known;
}

extern "C" __declspec(dllexport) int rwc_knife(void* blood, int what)
{
    if (blood) knife::g_blood = reinterpret_cast<knife::BloodFn>(blood);
    if (what == 1) return knife::g_left.load();
    if (what == 2) return knife::g_right.load();
    if (what == 4) return static_cast<int>(knife::g_scene);
    if (what == 5) return knife::g_sounds.load();
    if (what == 6) return knife::g_last.load();
    return static_cast<int>(knife::g_holder);
}

extern "C" __declspec(dllexport) void rwc_knife_types(const void** simulation, const void** scene)
{
    *simulation = game_rtti::vtable(knife::kSimulationType);
    *scene = game_rtti::vtable(knife::kSceneType);
}
#endif

extern "C" __declspec(dllexport) int swml_mod_init(const swml_api* api, swml_mod* mod)
{
    if (!api || api->size < SWML_API_V1_SIZE || !api->log || !api->set_status || !api->hook || !api->on_present || !api->game_base) return 0;
    g_api = api;
    g_mod = mod;
    if (api->version >= 2 && api->size >= SWML_API_V2_SIZE && api->v2 && api->v2->version >= 1 &&
        api->v2->size >= offsetof(swml_api_v2, subscribe) + sizeof(void*) && api->v2->subscribe)
        g_v2 = api->v2;
    if (api->version >= 3 && api->size >= SWML_API_V3_SIZE && api->v3 && api->v3->version >= 1 &&
        api->v3->size >= offsetof(swml_api_v3, ui_set_visible) + sizeof(void*) && api->v3->ui_enable && api->v3->ui_watch &&
        api->v3->ui_find_class && api->v3->ui_set_visible)
        g_v3 = api->v3;
    if (g_v3 && api->version >= 4 && api->size >= SWML_API_V4_SIZE && api->v4 &&
        api->v4->size >= offsetof(swml_api_v4, ui_settings_page_active) + sizeof(void*) && api->v4->capabilities &&
        api->v4->ui_settings_page_active)
        g_v4 = api->v4;
    slog("%s", kVersion);
    wchar_t exe[MAX_PATH];
    DWORD exe_n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (exe_n > 0 && exe_n < MAX_PATH) {
        std::wstring path(exe, exe_n);
        size_t slash = path.find_last_of(L"\\/");
        if (slash != std::wstring::npos) g_game_tiles = path.substr(0, slash) + L"\\rom\\data\\tiles";
    }

    if (api->settings_path)
        if (const wchar_t* p = api->settings_path(mod)) g_settings_files.emplace_back(p);
    if (api->mod_dir)
        if (const wchar_t* dir = api->mod_dir(mod)) {
            std::wstring d(dir);
            g_settings_files.push_back(d + L"\\settings.overrides.ini");
            g_settings_files.push_back(d + L"\\.settings.effective.ini");
            g_settings_files.push_back(d + L"\\settings.default.ini");
        }
    g_settings = read_settings();
    g_hide_clock.store(g_settings.hide_clock);
    g_items.store(g_settings.items);
    knife::g_volume.store(static_cast<int>(g_settings.knife_volume));
    g_server_temperature.store(g_settings.server_temperature);

    bool have_map = false, have_season = false;
    wchar_t appdata[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    const uint8_t *begin = nullptr, *end = nullptr;
    bool code = code_section(api->game_base(), begin, end);
    if (!code) slog("could not read the game's code");
    if (n == 0 || n >= MAX_PATH) slog("minimap: the game's data folder wasn't found");
    else if (code) {
        g_stormworks_data = std::wstring(appdata) + L"\\Stormworks";
        have_map = map_state::setup(begin, end);
    }
    if (code) have_season = season::setup(begin, end);
    bool have_clock = code && clock_option::setup(end);
    if (code) native_dropdown::setup(begin, end);
    if (code) item_icon::setup(begin, end);
    if (code) hidden_parts::setup(begin, end);
    settings_row::setup();
    if (have_map) waypoints::setup();
    if (have_map) hello::setup();
    if (have_map) players::setup();
    if (have_map) party_routes::setup();
    if (have_map) item_names::setup();
    if (have_map && code) knife::setup(begin, end);
    if (have_map && code) tipsy::setup(begin, end);
    if (have_map && code) hold::setup(begin, end);

    HANDLE thread = CreateThread(nullptr, 0, &file_thread, nullptr, 0, nullptr);
    if (thread) CloseHandle(thread);
    else {
        slog("the settings and map file thread did not start");
        have_map = false;
    }
    if (have_map) api->on_present(mod, &on_present, nullptr);

    if (!have_map && !have_season && !have_clock) {
        api->set_status(mod, "Off: this game or SWML version isn't supported yet (see log)");
        return 0;
    }
    std::string status = "OK";
    if (!have_map || !have_season || !have_clock) {
        status = "OK. Not working on this game or SWML version:";
        if (!have_map) status += " minimap";
        if (!have_season) status += std::string(have_map ? "" : ",") + " server temperature";
        if (!have_clock) status += std::string(have_map && have_season ? "" : ",") + " hiding the clock";
    }
    api->set_status(mod, status.c_str());
    slog("%s", status.c_str());
    return 1;
}
