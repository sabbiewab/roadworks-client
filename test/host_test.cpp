#include "gl_window.h"
#include "swml_v4.h"

#include <cmath>
#include <map>
#include <string>

static std::wstring g_mod_dir, g_settings;
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

static uintptr_t g_game = 0;
struct Hooked {
    std::string what;
    void* target = nullptr;
    void* detour = nullptr;
};
static std::vector<Hooked> g_hooks;
static swml_callback g_season = nullptr;
static swml_callback g_waypoints = nullptr;
static swml_callback g_players = nullptr;
static std::string g_topic;
static swml_ui_callback g_ui = nullptr;
static std::string g_ui_class, g_found_class;
static int g_visible = -1, g_visible_calls = 0;
static int g_update_calls = 0, g_air_calls = 0, g_sample_calls = 0;
static float g_seen_in_air = 0, g_seen_in_sample = 0;
static swml_present_cb g_present = nullptr;
static int g_original_calls = 0;
static std::string g_status;
static int g_page_init_calls = 0;
static swml_ui_rect g_panel_rect{-0.05f, -0.05f, 0.588f, 0.14f, SWML_UI_TOP_RIGHT};
static int g_panel_moves = 0;

struct GameString {
    char* data;
    uint32_t len;
    uint32_t cap;
};
struct DropdownFunctions {
    void* (*allocate)(size_t);
    void (*reserve)(GameString*, uint32_t);
    void* (*construct)(void*, float, float, float, float, void*, GameString*);
    void* (*add_child)(void*, void*, void*);
    void (*add_item)(void*, void*, uint32_t, const GameString*);
    void (*set_text)(void*, void*, const GameString*);
};
static std::string g_native_log, g_field_text;
static uint8_t g_field[0x100];
static int g_fake_ctx = 0;
template <typename T> static T peek(const void* at, size_t offset)
{
    T v;
    memcpy(&v, static_cast<const uint8_t*>(at) + offset, sizeof(T));
    return v;
}
template <typename T> static void poke(void* at, size_t offset, T v) { memcpy(static_cast<uint8_t*>(at) + offset, &v, sizeof(T)); }
static void page_init_stub(void*, void*, void*, void*) { ++g_page_init_calls; }
static int g_page_fade_calls = 0;
static void page_fade_stub(void*, void*, uintptr_t, void*) { ++g_page_fade_calls; }
static std::string g_fades;
static void fake_fade(void*, void* ctx, uint8_t alpha) { g_fades += std::to_string(alpha) + (ctx == &g_fake_ctx ? ";" : "?;"); }
static void* g_fake_table[40];
static void* fake_allocate(size_t n)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    g_native_log += "new " + std::to_string(n) + ";";
    return calloc(1, 0x100);
}
static void fake_reserve(GameString* s, uint32_t n)
{
    uint32_t cap = 32;
    while (cap < n) cap *= 2;
    s->data = static_cast<char*>(realloc(s->data, cap));
    s->cap = cap;
}
static void* fake_construct(void* self, float x, float y, float w, float h, void*, GameString* name)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    poke(self, 0x8, x), poke(self, 0xC, y), poke(self, 0x10, w), poke(self, 0x14, h);
    poke<uint16_t>(self, 0x1C, 1);
    g_fake_table[30] = reinterpret_cast<void*>(&fake_fade);
    poke<void**>(self, 0, g_fake_table);
    g_native_log += std::string("made ") + std::string(name->data, name->len) + (name->data[name->len] == 0 ? ";" : " unterminated;");
    free(name->data);
    name->len = name->cap = 0;
    return self;
}
static void* fake_add_child(void* parent, void* ctx, void* child)
{
    void** items = peek<void**>(parent, 0x30);
    uint32_t cap = peek<uint32_t>(parent, 0x38), head = peek<uint32_t>(parent, 0x3C), count = peek<uint32_t>(parent, 0x40);
    items[(head + count) % cap] = child;
    poke<uint32_t>(parent, 0x40, count + 1);
    poke(child, 0x20, parent);
    void* list = calloc(1, 0x100);
    poke<uintptr_t>(list, 0, g_game + 0xBFF780);
    poke<void*>(list, 0x80, g_field);
    poke<void*>(list, 0xA0, calloc(32, 4));
    poke<uint32_t>(list, 0xA8, 32);
    poke<void*>(list, 0xB8, calloc(32, 16));
    poke<uint32_t>(list, 0xC0, 32);
    poke<uint32_t>(list, 0xC4, 30);
    poke(child, 0x78, list);
    g_native_log += ctx == &g_fake_ctx ? "attached;" : "attached with the wrong context;";
    return child;
}
static void fake_add_item(void* list, void* ctx, uint32_t value, const GameString* text)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    uint32_t n = peek<uint32_t>(list, 0xB0);
    peek<uint32_t*>(list, 0xA0)[n] = value;
    poke<uint32_t>(list, 0xB0, n + 1);
    GameString* texts = peek<GameString*>(list, 0xB8);
    uint32_t cap = peek<uint32_t>(list, 0xC0), head = peek<uint32_t>(list, 0xC4), count = peek<uint32_t>(list, 0xC8);
    GameString& t = texts[(head + count) % cap];
    t.data = static_cast<char*>(calloc(1, text->cap));
    memcpy(t.data, text->data, text->len + 1);
    t.len = text->len, t.cap = text->cap;
    poke<uint32_t>(list, 0xC8, count + 1);
    g_native_log += std::string("item ") + t.data + "=" + std::to_string(value) + (ctx == &g_fake_ctx ? ";" : " with the wrong context;");
}
static void fake_set_text(void* element, void* ctx, const GameString* s)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (element == g_field && ctx == &g_fake_ctx) g_field_text.assign(s->data, s->len);
}

static void original_stub(void*, void*, void*, void*, void*) { ++g_original_calls; }
static int g_game_update_calls = 0;
static void* g_game_update_options = nullptr;
static uintptr_t game_update_stub(void*, void*, void* options, void*)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    ++g_game_update_calls;
    g_game_update_options = options;
    return 5;
}
static uintptr_t update_stub(void* weather, void*, void*, void*, void*, void*, void*, void*)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    ++g_update_calls;
    float own = 0.25f;
    memcpy(static_cast<uint8_t*>(weather) + 0xB0, &own, 4);
    return 7;
}
static float air_stub(void* weather, const double*, uint8_t)
{
    ++g_air_calls;
    memcpy(&g_seen_in_air, static_cast<uint8_t*>(weather) + 0xB0, 4);
    return 12.5f;
}
static uintptr_t sample_stub(void* weather, void*, void*, uintptr_t)
{
    ++g_sample_calls;
    memcpy(&g_seen_in_sample, static_cast<uint8_t*>(weather) + 0xB0, 4);
    return 9;
}
static int g_hello_sends = 0;
static char g_hello_topic[96] = "";
static uint8_t g_hello_payload[8] = {};
static uint32_t g_hello_size = 0;
static uint64_t g_hello_peer = 0;
static swml_result v2_send(swml_mod*, const swml_peer* peer, const char* topic, const void* data, uint32_t size, swml_handle* operation)
{
    ++g_hello_sends;
    snprintf(g_hello_topic, sizeof(g_hello_topic), "%s", topic ? topic : "");
    g_hello_size = size;
    if (data && size <= sizeof(g_hello_payload)) memcpy(g_hello_payload, data, size);
    g_hello_peer = peer ? peer->generation : 0;
    if (operation) *operation = 77;
    return SWML_OK;
}

static swml_callback g_net_result = nullptr;
static swml_result v2_subscribe(swml_mod*, const char* topic, swml_callback cb, void*, swml_handle* handle)
{
    if (strcmp(topic, "roadworks_client.net.result") == 0) {
        g_net_result = cb;
        *handle = 6;
        return SWML_OK;
    }
    if (!strcmp(topic, "roadworks_core.waypoints")) {
        g_waypoints = cb;
        *handle = 4;
        return SWML_OK;
    }
    if (!strcmp(topic, "roadworks_core.players")) {
        g_players = cb;
        *handle = 5;
        return SWML_OK;
    }
    g_topic = topic;
    g_season = cb;
    *handle = 1;
    return SWML_OK;
}
static uint64_t no_caps() { return 0; }
static const char* result_name(swml_result) { return "?"; }
static swml_result ui_enable(swml_mod*) { return SWML_OK; }
static swml_ui_callback g_settings_ui = nullptr;
static int g_page_active = 1;
static std::map<swml_ui_handle, swml_ui_desc> g_made;
static std::map<swml_ui_handle, std::string> g_text;
static std::map<swml_ui_handle, int> g_shown;
static std::string g_writes;
static swml_result ui_watch(swml_mod*, const char* native_class, swml_ui_callback cb, void*, swml_handle* handle)
{
    if (!strcmp(native_class, "general_tab@c_ui_main_menu_settings_view")) {
        g_settings_ui = cb;
        *handle = 3;
        return SWML_OK;
    }
    g_ui_class = native_class;
    g_ui = cb;
    *handle = 2;
    return SWML_OK;
}
static uint64_t v4_caps() { return SWML_V4_CAP_UI_SETTINGS_PAGES; }
static swml_result page_active(swml_mod*, swml_ui_handle page, int* active)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (page != 200) return SWML_NOT_FOUND;
    *active = g_page_active;
    return SWML_OK;
}
static swml_result ui_children(swml_mod*, swml_ui_handle parent, swml_ui_handle* out, uint32_t capacity, uint32_t* needed)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (parent != 200) return SWML_NOT_FOUND;
    *needed = 11;
    if (capacity < 11) return SWML_BUFFER_SMALL;
    for (uint32_t i = 0; i < 11; ++i) out[i] = 201 + i;
    return SWML_OK;
}
static swml_result ui_inspect(swml_mod*, swml_ui_handle element, swml_ui_info* info)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (element == 101) info->rect = g_panel_rect;
    else if (element == 200) info->rect = swml_ui_rect{0, 0, 3.6f, 2.0f, SWML_UI_TOP_LEFT};
    else if (element >= 201 && element <= 208) info->rect = swml_ui_rect{0, -(0.05f + 0.24f * float(element - 201)), 0.65f, 0.22f, SWML_UI_TOP_LEFT};
    else if (element >= 209 && element <= 211) info->rect = swml_ui_rect{0.95f, -(0.05f + 0.24f * float(element - 209)), 0.65f, 0.22f, SWML_UI_TOP_LEFT};
    else return SWML_NOT_FOUND;
    return SWML_OK;
}
static swml_result ui_create(swml_mod*, swml_ui_handle parent, const swml_ui_desc* desc, swml_ui_handle* out)
{
    if (parent != 200 || desc->size != sizeof(swml_ui_desc)) return SWML_NOT_FOUND;
    swml_ui_handle h = 300 + g_made.size();
    g_made[h] = *desc;
    g_text[h] = desc->text ? desc->text : "";
    g_shown[h] = desc->visible;
    *out = h;
    return SWML_OK;
}
static swml_result ui_destroy(swml_mod*, swml_ui_handle element)
{
    g_made.erase(element);
    return SWML_OK;
}
static swml_result ui_set_text(swml_mod*, swml_ui_handle element, const char* text)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (!g_made.count(element)) return SWML_NOT_FOUND;
    g_text[element] = text;
    return SWML_OK;
}
static swml_result setting_write(swml_mod*, const wchar_t* section, const wchar_t* key, const wchar_t* value)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    char line[256];
    snprintf(line, sizeof(line), "%ls.%ls=%ls;", section, key, value);
    g_writes += line;
    return WritePrivateProfileStringW(section, key, value, g_settings.c_str()) ? SWML_OK : SWML_NOT_FOUND;
}
static swml_result ui_find_class(swml_mod*, swml_ui_handle root, const char* native_class, uint32_t, swml_ui_handle* out)
{
    g_found_class = native_class;
    if (root != 100) return SWML_NOT_FOUND;
    *out = 101;
    return SWML_OK;
}
static swml_result ui_set_rect(swml_mod*, swml_ui_handle element, const swml_ui_rect* rect)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (element != 101) return SWML_NOT_FOUND;
    g_panel_rect = *rect;
    ++g_panel_moves;
    return SWML_OK;
}
static swml_result ui_set_visible(swml_mod*, swml_ui_handle element, int visible)
{
    if (g_made.count(element)) {
        g_shown[element] = visible;
        return SWML_OK;
    }
    if (element != 101) return SWML_NOT_FOUND;
    g_visible = visible;
    ++g_visible_calls;
    return SWML_OK;
}

static void api_log(swml_mod*, const char* message) { printf("  [mod] %s\n", message); }
static const wchar_t* api_mod_dir(swml_mod*) { return g_mod_dir.c_str(); }
static const wchar_t* api_logs_dir() { return L"."; }
static const wchar_t* api_settings_path(swml_mod*) { return g_settings.c_str(); }
static uintptr_t api_game_base() { return g_game; }
static int api_build_known() { return 1; }
struct IconName {
    char* data;
    uint32_t len;
    uint32_t cap;
};
struct HeldItem {
    int32_t id;
    int32_t state;
    int32_t kind;
};
static char g_icon_text[32];
static std::string g_slot_icon;
static IconName* (*g_icon_detour)(IconName*, uint32_t, uint32_t) = nullptr;
static IconName* icon_stub(IconName* out, uint32_t id, uint32_t)
{
    strcpy_s(g_icon_text, id == 28 ? "item_coal" : "item_c4");
    out->data = g_icon_text;
    out->len = static_cast<uint32_t>(strlen(g_icon_text));
    out->cap = sizeof(g_icon_text);
    return out;
}
static void* slot_stub(void*, void*, uint32_t slot, const HeldItem* item)
{
    IconName name{};
    g_slot_icon = g_icon_detour ? g_icon_detour(&name, static_cast<uint32_t>(item->id), slot)->data : "";
    return nullptr;
}

static int g_parts_added = 0;
static void* part_stub(void*, void*, uint8_t*)
{
    ++g_parts_added;
    return nullptr;
}

static int api_hook(swml_mod*, void* target, void* detour, void** original, const char* what)
{
    printf("  [host] hook asked: %s at game+0x%llx\n", what, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(target) - g_game));
    g_hooks.push_back(Hooked{what, target, detour});
    std::string name = what;
    if (name == "map update") *original = reinterpret_cast<void*>(&original_stub);
    else if (name == "weather update") *original = reinterpret_cast<void*>(&update_stub);
    else if (name == "air temperature") *original = reinterpret_cast<void*>(&air_stub);
    else if (name == "weather sample") *original = reinterpret_cast<void*>(&sample_stub);
    else if (name == "settings page init") *original = reinterpret_cast<void*>(&page_init_stub);
    else if (name == "settings page fade") *original = reinterpret_cast<void*>(&page_fade_stub);
    else if (name == "game update") *original = reinterpret_cast<void*>(&game_update_stub);
    else if (name == "item icon") *original = reinterpret_cast<void*>(&icon_stub);
    else if (name == "inventory slot") *original = reinterpret_cast<void*>(&slot_stub);
    else if (name == "inventory part") *original = reinterpret_cast<void*>(&part_stub);
    else return 0;
    return 1;
}
static int api_hook_export(swml_mod*, const wchar_t*, const char*, void*, void**) { return 0; }
static void api_on_present(swml_mod*, swml_present_cb cb, void*) { g_present = cb; }
static void api_on_frame(swml_mod*, swml_frame_cb, void*) {}
static int api_on_loop(swml_mod*, swml_loop_begin_cb, swml_loop_end_cb, swml_loop_idle_cb, void*) { return 0; }
static void api_set_status(swml_mod*, const char* text)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    g_status = text;
    printf("  [host] status: %s\n", text);
}

static LONG WINAPI crashed(EXCEPTION_POINTERS* info)
{
    void* at = info->ExceptionRecord->ExceptionAddress;
    HMODULE module = nullptr;
    wchar_t name[MAX_PATH] = L"?";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(at), &module))
        GetModuleFileNameW(module, name, MAX_PATH);
    printf("CRASH: code %08lx at %ls+0x%llx, thread %lu, touching %p\n", info->ExceptionRecord->ExceptionCode, name,
           static_cast<unsigned long long>(static_cast<uint8_t*>(at) - reinterpret_cast<uint8_t*>(module)), GetCurrentThreadId(),
           reinterpret_cast<void*>(info->ExceptionRecord->NumberParameters > 1 ? info->ExceptionRecord->ExceptionInformation[1] : 0));
    void* frames[24];
    USHORT got = CaptureStackBackTrace(0, 24, frames, nullptr);
    for (USHORT i = 0; i < got; ++i) {
        HMODULE m = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(frames[i]), &m);
        wchar_t n[MAX_PATH] = L"?";
        if (m) GetModuleFileNameW(m, n, MAX_PATH);
        const wchar_t* leaf = wcsrchr(n, L'\\');
        printf("  frame %ls+0x%llx\n", leaf ? leaf + 1 : n, static_cast<unsigned long long>(static_cast<uint8_t*>(frames[i]) - reinterpret_cast<uint8_t*>(m)));
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

int wmain(int argc, wchar_t** argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetUnhandledExceptionFilter(crashed);
    if (argc < 5) {
        printf("usage: host_test <dll> <game exe copy> <mod folder> <output.bmp>\n");
        return 2;
    }
    g_mod_dir = argv[3];
    if (argc > 5) SetEnvironmentVariableW(L"APPDATA", argv[5]);
    g_settings = std::wstring(argv[4]) + L".settings.ini";
    DeleteFileW(g_settings.c_str());
    WritePrivateProfileStringW(L"minimap", L"opacity", L"100", g_settings.c_str());

    HMODULE game = LoadLibraryExW(argv[2], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!game) {
        printf("could not map the game program (%lu)\n", GetLastError());
        return 1;
    }
    g_game = reinterpret_cast<uintptr_t>(game) & ~static_cast<uintptr_t>(3);

    HMODULE dll = LoadLibraryW(argv[1]);
    if (!dll) {
        printf("could not load the mod (%lu)\n", GetLastError());
        return 1;
    }
    using InitFn = int (*)(const swml_api*, swml_mod*);
    auto init = reinterpret_cast<InitFn>(GetProcAddress(dll, "swml_mod_init"));
    if (!init) {
        printf("the mod has no swml_mod_init\n");
        return 1;
    }
    swml_api_v2 v2{};
    v2.version = 1;
    v2.size = sizeof(v2);
    v2.capabilities = &no_caps;
    v2.subscribe = &v2_subscribe;
    v2.network_send = &v2_send;
    swml_api_v3 v3{};
    v3.version = 1;
    v3.size = sizeof(v3);
    v3.capabilities = &no_caps;
    v3.result_name = &result_name;
    v3.ui_enable = &ui_enable;
    v3.ui_watch = &ui_watch;
    v3.ui_find_class = &ui_find_class;
    v3.ui_set_visible = &ui_set_visible;
    v3.setting_write = &setting_write;
    v3.ui_create = &ui_create;
    v3.ui_destroy = &ui_destroy;
    v3.ui_children = &ui_children;
    v3.ui_inspect = &ui_inspect;
    v3.ui_set_rect = &ui_set_rect;
    v3.ui_set_text = &ui_set_text;
    swml_api_v4 v4{};
    v4.version = 1;
    v4.size = sizeof(v4);
    v4.capabilities = &v4_caps;
    v4.ui_settings_page_active = &page_active;
    swml_api api{};
    api.version = 4;
    api.size = SWML_API_V4_SIZE;
    api.v2 = &v2;
    api.v3 = &v3;
    api.v4 = &v4;
    api.log = &api_log;
    api.mod_dir = &api_mod_dir;
    api.logs_dir = &api_logs_dir;
    api.settings_path = &api_settings_path;
    api.game_base = &api_game_base;
    api.game_build_known = &api_build_known;
    api.hook = &api_hook;
    api.hook_export = &api_hook_export;
    api.on_present = &api_on_present;
    api.on_frame = &api_on_frame;
    api.on_loop = &api_on_loop;
    api.set_status = &api_set_status;

    int ok = init(&api, nullptr);
    auto find = [&](const char* what, uintptr_t rva) -> void* {
        for (const Hooked& h : g_hooks)
            if (h.what == what && reinterpret_cast<uintptr_t>(h.target) - g_game == rva) return h.detour;
        printf("FAILED: no hook \"%s\" at game+0x%llx\n", what, static_cast<unsigned long long>(rva));
        return nullptr;
    };
    void* g_detour = find("map update", 0x70A770);
    void* update_detour = find("weather update", 0x324F50);
    void* air_detour = find("air temperature", 0x325E30);
    void* sample_detour = find("weather sample", 0x325F90);
    void* page_detour = find("settings page init", 0x7584D0);
    void* fade_detour = find("settings page fade", 0x759350);
    void* clock_detour = find("game update", 0x8B1270);
    printf("init returned %d, %zu hooks, present callback %s, topic %s, UI class %s\n", ok, g_hooks.size(), g_present ? "set" : "missing", g_topic.c_str(),
           g_ui_class.c_str());
    int failures = 0;
    if (!ok || !g_detour || !update_detour || !air_detour || !sample_detour || !page_detour || !fade_detour || !clock_detour || !g_present || !g_season || g_status != "OK" ||
        g_topic != "roadworks_core.season") {
        printf("FAILED: init\n");
        return 1;
    }

    {
        std::vector<uint8_t> weather(0x200, 0);
        auto season_now = [&] {
            float v = 0;
            memcpy(&v, weather.data() + 0xB0, 4);
            return v;
        };
        using UpdateFn = uintptr_t (*)(void*, void*, void*, void*, void*, void*, void*, void*);
        using AirFn = float (*)(void*, const double*, uint8_t);
        using SampleFn = uintptr_t (*)(void*, void*, void*, uintptr_t);
        auto update = reinterpret_cast<UpdateFn>(update_detour);
        auto air = reinterpret_cast<AirFn>(air_detour);
        auto sample = reinterpret_cast<SampleFn>(sample_detour);
        double pos[3] = {0, 0, 0};
        uintptr_t r = update(weather.data(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        bool before = r == 7 && g_update_calls == 1 && season_now() == 0.25f && air(weather.data(), pos, 0) == 12.5f && g_seen_in_air == 0.25f;
        printf("season, nothing from the server: the game's own value stays: %s\n", before ? "yes" : "NO");
        if (!before) ++failures;

        auto send = [&](const void* payload, uint32_t size, uint32_t claimed, uint32_t event_size) {
            swml_network_message m{};
            m.data_size = claimed;
            memcpy(m.data, payload, size);
            swml_event e{};
            e.size = sizeof(e);
            e.topic = "roadworks_core.season";
            e.sender = "roadworks_core";
            e.data = &m;
            e.data_size = event_size;
            g_season(&e, nullptr);
        };
        const uint32_t head = static_cast<uint32_t>(offsetof(swml_network_message, data));
        float bad[2] = {50.0f, -2.0f};
        send(bad, 8, 8, head + 8);
        float cut[2] = {-0.609f, -2.0f};
        send(cut, 8, 800, head + 8);
        send(cut, 8, 8, head - 4);
        update(weather.data(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        bool refused = season_now() == 0.25f;
        printf("season, messages that are out of range or cut short are refused: %s\n", refused ? "yes" : "NO");
        if (!refused) ++failures;

        float good[2] = {-0.609f, -2.0f};
        send(good, 8, 8, head + 8);
        r = update(weather.data(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        bool after_update = r == 7 && season_now() == -0.609f;
        float own = 0.25f;
        memcpy(weather.data() + 0xB0, &own, 4);
        float t = air(weather.data(), pos, 1);
        bool in_air = t == 12.5f && g_seen_in_air == -0.609f;
        memcpy(weather.data() + 0xB0, &own, 4);
        uintptr_t sr = sample(weather.data(), nullptr, pos, 1);
        bool in_sample = sr == 9 && g_seen_in_sample == -0.609f;
        printf("season, after the server's message: after update %s, in air temperature %s, in weather sample %s\n", after_update ? "yes" : "NO",
               in_air ? "yes" : "NO", in_sample ? "yes" : "NO");
        if (!after_update || !in_air || !in_sample) ++failures;
    }

    {
        using GameUpdate = uintptr_t (*)(void*, void*, void*, void*);
        auto game_update = reinterpret_cast<GameUpdate>(clock_detour);
        std::vector<uint8_t> options(0x400, 0);
        options[0x56] = 1, options[0x57] = 1;
        uintptr_t r = game_update(nullptr, nullptr, options.data(), nullptr);
        bool hidden = options[0x56] == 0 && options[0x57] == 1 && r == 5 && g_game_update_calls == 1 && g_game_update_options == options.data();
        options[0x56] = 7;
        game_update(nullptr, nullptr, options.data(), nullptr);
        bool odd_kept = options[0x56] == 7;
        game_update(nullptr, nullptr, nullptr, nullptr);
        bool none_ok = g_game_update_calls == 3;
        WritePrivateProfileStringW(L"hud", L"hide_clock", L"0", g_settings.c_str());
        options[0x56] = 0;
        for (int i = 0; i < 80 && options[0x56] != 1; ++i) {
            Sleep(100);
            options[0x56] = 0;
            game_update(nullptr, nullptr, options.data(), nullptr);
        }
        bool shown = options[0x56] == 1;
        WritePrivateProfileStringW(L"hud", L"hide_clock", nullptr, g_settings.c_str());
        for (int i = 0; i < 80 && options[0x56] != 0; ++i) {
            Sleep(100);
            options[0x56] = 1;
            game_update(nullptr, nullptr, options.data(), nullptr);
        }
        bool hidden_again = options[0x56] == 0;
        bool clock_ok = hidden && odd_kept && none_ok && shown && hidden_again;
        printf("clock: the game's own Clock setting is set to Hide %s, an odd value is left alone %s, with the mod's setting off it is set to Show %s, on again "
               "Hide %s: %s\n",
               hidden ? "yes" : "NO", odd_kept ? "yes" : "NO", shown ? "yes" : "NO", hidden_again ? "yes" : "NO", clock_ok ? "yes" : "NO");
        if (!clock_ok) ++failures;
    }

    {
        using FunctionsFn = void* (*)(int);
        auto functions = reinterpret_cast<FunctionsFn>(GetProcAddress(dll, "rwc_dropdown_functions"));
        DropdownFunctions* fn = functions ? static_cast<DropdownFunctions*>(functions(0)) : nullptr;
        bool found = fn && reinterpret_cast<uintptr_t>(fn->allocate) - g_game == 0x9BD998 && reinterpret_cast<uintptr_t>(fn->reserve) - g_game == 0x184CC0 &&
                     reinterpret_cast<uintptr_t>(fn->construct) - g_game == 0x911210 && reinterpret_cast<uintptr_t>(fn->add_child) - g_game == 0x95DF80 &&
                     reinterpret_cast<uintptr_t>(fn->add_item) - g_game == 0x936B10 && reinterpret_cast<uintptr_t>(fn->set_text) - g_game == 0x2A90C0;
        printf("dropdown: the game's six functions are found where they are in this game version: %s\n", found ? "yes" : "NO");
        if (!found) ++failures;
        if (fn) *fn = DropdownFunctions{&fake_allocate, &fake_reserve, &fake_construct, &fake_add_child, &fake_add_item, &fake_set_text};

        auto element = [&](uintptr_t table, float x, float y, float w, float h) {
            void* e = calloc(1, 0x100);
            poke<uintptr_t>(e, 0, g_game + table);
            poke(e, 0x8, x), poke(e, 0xC, y), poke(e, 0x10, w), poke(e, 0x14, h);
            poke<uint8_t>(e, 0x1C, 1);
            return e;
        };
        auto page_of = [&](std::vector<void*> children) {
            void* page = calloc(1, 0x200);
            void** items = static_cast<void**>(calloc(32, sizeof(void*)));
            for (size_t i = 0; i < children.size(); ++i) items[(29 + i) % 32] = children[i];
            poke(page, 0x30, items);
            poke<uint32_t>(page, 0x38, 32);
            poke<uint32_t>(page, 0x3C, 29);
            poke<uint32_t>(page, 0x40, static_cast<uint32_t>(children.size()));
            return page;
        };
        using PageInitFn = void (*)(void*, void*, void*, void*);
        auto page_init = reinterpret_cast<PageInitFn>(page_detour);
        void* heading = element(0xBC9190, 0.0f, -0.18f, 0.43f, 0.10f);
        void* palette = element(0xC43A10, 0.63f, -0.28f, 0.43f, 0.15f);
        void* names = element(0xC43A10, 0.0f, -0.46f, 0.43f, 0.15f);
        void* clock = element(0xC43A10, 0.0f, -0.28f, 0.43f, 0.15f);
        void* page = page_of({heading, palette, names, clock});
        if (fn) page_init(page, &g_fake_ctx, nullptr, nullptr);
        void** items = peek<void**>(page, 0x30);
        void* made = peek<uint32_t>(page, 0x40) == 5 ? items[(29 + 4) % 32] : nullptr;
        void* list = made ? peek<void*>(made, 0x78) : nullptr;
        bool built = g_page_init_calls == 1 && made && list && g_native_log == "new 128;made Minimap;attached;item Disabled=0;item Left=1;item Right=2;" &&
                     peek<float>(made, 0x8) == 0.0f && peek<float>(made, 0xC) == -0.28f && peek<float>(made, 0x10) == 0.43f &&
                     peek<float>(made, 0x14) == 0.15f && peek<uint32_t>(list, 0xD0) == 2 && g_field_text == "Right" && peek<void*>(list, 0xE0) == made &&
                     peek<void*>(list, 0xD8) != nullptr;
        bool replaced = std::fabs(peek<float>(clock, 0x8) - 100.0f) < 1e-4f && peek<float>(names, 0x8) == 0.0f && peek<float>(palette, 0x8) == 0.63f;
        printf("dropdown: made in the Clock row's place with Disabled, Left and Right, showing Right (%s): %s\n", g_native_log.c_str(),
               built ? "yes" : "NO");
        printf("dropdown: the Clock row is moved off the page and the other rows stay: %s\n", replaced ? "yes" : "NO");
        if (!built || !replaced) ++failures;

        using PageFadeFn = void (*)(void*, void*, uintptr_t, void*);
        auto page_fade = reinterpret_cast<PageFadeFn>(fade_detour);
        bool hidden_first = g_fades == "0;";
        poke<uint8_t>(page, 0x58, 255);
        page_fade(page, &g_fake_ctx, 255, nullptr);
        poke<uint8_t>(page, 0x58, 128);
        page_fade(page, &g_fake_ctx, 255, nullptr);
        page_fade(page, &g_fake_ctx, 0, nullptr);
        void* other = page_of({heading});
        page_fade(other, &g_fake_ctx, 255, nullptr);
        bool follows = hidden_first && g_fades == "0;255;128;0;" && g_page_fade_calls == 4;
        printf("dropdown: hidden when made, then shown and hidden with its page and no other (%s): %s\n", g_fades.c_str(), follows ? "yes" : "NO");
        if (!follows) ++failures;

        bool picked = false, back = false;
        if (built && g_settings_ui) {
            using ChangedFn = void (*)(void*, void*);
            auto changed = peek<ChangedFn>(list, 0xD8);
            swml_ui_event e{};
            e.size = sizeof(e);
            e.kind = SWML_UI_UPDATE;
            e.root = 200;
            poke<uint32_t>(list, 0xD0, 1);
            changed(&g_fake_ctx, made);
            g_settings_ui(&e, nullptr);
            picked = g_writes == "minimap.enabled=1;minimap.corner=Top left;" && g_made.empty();
            poke<uint32_t>(list, 0xD0, 0);
            changed(&g_fake_ctx, made);
            g_settings_ui(&e, nullptr);
            poke<uint32_t>(list, 0xD0, 7);
            changed(&g_fake_ctx, made);
            g_settings_ui(&e, nullptr);
            picked = picked && g_writes == "minimap.enabled=1;minimap.corner=Top left;minimap.enabled=0;";
            poke<uint32_t>(list, 0xD0, 2);
            changed(&g_fake_ctx, made);
            g_settings_ui(&e, nullptr);
            back = g_writes == "minimap.enabled=1;minimap.corner=Top left;minimap.enabled=0;minimap.enabled=1;minimap.corner=Top right;";
        }
        printf("dropdown: picking Left, Disabled and Right is saved, a wrong index is not, and no row of its own is added: %s\n",
               picked && back ? "yes" : "NO");
        if (!picked || !back) ++failures;
        g_writes.clear();

        poke<uint32_t>(page, 0x40, 4);
        g_fades.clear();
        page_fade(page, &g_fake_ctx, 255, nullptr);
        bool gone = g_fades.empty() && g_page_fade_calls == 5;
        printf("dropdown: once its page no longer lists it, it is left alone: %s\n", gone ? "yes" : "NO");
        if (!gone) ++failures;
        void* bare = page_of({heading});
        g_native_log.clear();
        if (fn) page_init(bare, &g_fake_ctx, nullptr, nullptr);
        bool gave_up = g_native_log.empty() && peek<uint32_t>(bare, 0x40) == 1;
        printf("dropdown: a page with no Clock row is left alone: %s\n", gave_up ? "yes" : "NO");
        if (!gave_up) ++failures;
    }

    {
        bool ok_row = g_settings_ui != nullptr;
        swml_ui_event e{};
        e.size = sizeof(e);
        e.kind = SWML_UI_MOUNT;
        e.root = 200;
        if (ok_row) g_settings_ui(&e, nullptr);
        ok_row = ok_row && g_made.size() == 2 && g_made[300].kind == SWML_UI_LABEL && g_made[301].kind == SWML_UI_BUTTON && g_text[300] == "Minimap" &&
                 g_text[301] == "Right" && std::fabs(g_made[300].rect.y + 0.775f) < 1e-4f && std::fabs(g_made[301].rect.y + 0.885f) < 1e-4f &&
                 std::fabs(g_made[300].rect.x - 0.95f) < 1e-4f && std::fabs(g_made[301].rect.x - 0.95f) < 1e-4f &&
                 std::fabs(g_made[301].rect.width - 0.65f) < 1e-4f && std::fabs(g_made[301].rect.height - 0.099f) < 1e-4f && g_shown[300] == 1 &&
                 g_shown[301] == 1;
        printf("settings: a Minimap row with a button \"Right\" is added under the second column, the first being full: %s\n", ok_row ? "yes" : "NO");
        if (!ok_row) ++failures;
        std::string seen;
        e.kind = SWML_UI_CLICK;
        e.element = 301;
        for (int i = 0; ok_row && i < 3; ++i) {
            g_settings_ui(&e, nullptr);
            seen += g_text[301] + " ";
        }
        bool cycle = seen == "Disabled Left Right " &&
                     g_writes == "minimap.enabled=0;minimap.enabled=1;minimap.corner=Top left;minimap.enabled=1;minimap.corner=Top right;";
        printf("settings: clicks go %s, saved as %s: %s\n", seen.c_str(), g_writes.c_str(), cycle ? "yes" : "NO");
        if (!cycle) ++failures;
        g_page_active = 0;
        e.kind = SWML_UI_UPDATE;
        e.element = 0;
        if (ok_row) g_settings_ui(&e, nullptr);
        bool hides = g_shown[300] == 0 && g_shown[301] == 0;
        g_page_active = 1;
        if (ok_row) g_settings_ui(&e, nullptr);
        bool shows = g_shown[300] == 1 && g_shown[301] == 1;
        printf("settings: the row hides with the page and comes back: %s\n", hides && shows ? "yes" : "NO");
        if (!hides || !shows) ++failures;
    }

    std::vector<uint8_t> state(0x1200, 0);
    auto set_matrix = [&](double x, double y, double z, double heading_deg) {
        double h = heading_deg * 3.14159265358979 / 180.0, s = std::sin(h), c = std::cos(h);
        double m[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, x, y, z, 1};
        memcpy(state.data() + 0x530, m, sizeof(m));
    };
    set_matrix(-23112.5, 71.8, -18856.5, -87.0);
    state[0x4F8] = 1;
    using HookFn = void (*)(void*, void*, void*, void*, void*);
    auto hook = reinterpret_cast<HookFn>(g_detour);
    hook(state.data(), nullptr, nullptr, nullptr, nullptr);
    if (g_original_calls != 1) {
        printf("FAILED: the hook did not call the game's function once (%d)\n", g_original_calls);
        ++failures;
    }

    const int W = 1280, H = 720;
    {
        auto say = [&](swml_callback to, const char* topic) {
            swml_network_message m{};
            m.peer.generation = 4242;
            m.data_size = 1;
            swml_event e{};
            e.size = sizeof(e);
            e.topic = topic;
            e.sender = "roadworks_core";
            e.data = &m;
            e.data_size = static_cast<uint32_t>(offsetof(swml_network_message, data) + 1);
            if (to) to(&e, nullptr);
        };
        auto answer = [&](swml_handle operation, swml_result result) {
            swml_network_result r{};
            r.operation = operation;
            r.result = result;
            swml_event e{};
            e.size = sizeof(e);
            e.topic = "roadworks_client.net.result";
            e.sender = "swml";
            e.data = &r;
            e.data_size = sizeof(r);
            if (g_net_result) g_net_result(&e, nullptr);
        };
        say(g_players, "roadworks_core.players");
        int first = g_hello_sends;
        say(g_waypoints, "roadworks_core.waypoints");
        bool ok_hello = first >= 1 && first <= 3 && g_hello_sends == first && strcmp(g_hello_topic, "roadworks_client.hello") == 0 && g_hello_size == 2 &&
                        g_hello_payload[0] == 1 && g_hello_payload[1] == 1 && g_hello_peer == 4242;
        printf("hello: on the server's first message it is told once, on topic %s, %u bytes %u %u, that this game draws its own routes on the big map: %s\n",
               g_hello_topic, g_hello_size, g_hello_payload[0], g_hello_payload[1], ok_hello ? "yes" : "NO");
        if (!ok_hello) ++failures;
        answer(77, SWML_IO_ERROR);
        Sleep(3300);
        say(g_players, "roadworks_core.players");
        int retried = g_hello_sends - first;
        answer(77, SWML_OK);
        say(g_players, "roadworks_core.players");
        bool ok_retry = g_net_result && retried == 1 && g_hello_sends - first == 1;
        printf("hello: a message that could not be sent is sent again after 3 s (%d), one that was sent is not repeated: %s\n", retried, ok_retry ? "yes" : "NO");
        if (!ok_retry) ++failures;
    }

    {
        auto on_roadworks = reinterpret_cast<void (*)(int)>(GetProcAddress(dll, "rwc_on_roadworks"));
        uint8_t* image = reinterpret_cast<uint8_t*>(g_game);
        auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
        auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
        size_t image_size = nt->OptionalHeader.SizeOfImage;
        auto find_text = [&](const char* text) -> const char* {
            size_t n = strlen(text) + 1;
            for (size_t i = 0x1000; i + n < image_size; ++i)
                if (image[i - 1] == 0 && memcmp(image + i, text, n) == 0) return reinterpret_cast<const char*>(image + i);
            return nullptr;
        };
        struct GameText {
            const char* key;
            char* data;
            uint32_t size;
            uint32_t room;
        };
        struct Case {
            const char* from;
            const char* to;
            uint32_t id;
            char buffer[64];
            GameText* text;
        };
        Case cases[4] = {{"C-4 Explosive", "Traffic Cone", 0x7A5, "", nullptr},
                         {"Dog Whistle", "Knife", 0x887, "", nullptr},
                         {"[$[action_equipment_use]] Use whistle", "[$[action_equipment_use]] Use knife", 0x888, "", nullptr},
                         {"Uranium Ingot", "Wheat", 0x8A8, "", nullptr}};
        bool placed = on_roadworks != nullptr;
        for (Case& c : cases) {
            c.text = reinterpret_cast<GameText*>(image + 0xDDEA10 + static_cast<size_t>(c.id) * 24);
            DWORD old = 0;
            if (!VirtualProtect(c.text, 24, PAGE_READWRITE, &old) && !VirtualProtect(c.text, 24, PAGE_WRITECOPY, &old)) placed = false;
            const char* key = find_text(c.from);
            if (!placed || !key) {
                placed = false;
                break;
            }
            strcpy_s(c.buffer, c.from);
            c.text->key = key;
            c.text->data = c.buffer;
            c.text->size = static_cast<uint32_t>(strlen(c.from));
            c.text->room = c.text->size + 1;
        }
        struct GameCopy {
            char* data;
            uint32_t size;
            uint32_t room;
        };
        struct Listed {
            const char* from;
            const char* to;
            size_t at;
            char buffer[64];
            GameCopy* copy;
        };
        Listed listed[3] = {{"C4 Explosive", "Traffic Cone", 0xDCB768, "", nullptr},
                            {"Dog Whistle", "Knife", 0xDCD818, "", nullptr},
                            {"[$[action_equipment_use]] Use whistle", "[$[action_equipment_use]] Use knife", 0xDCD838, "", nullptr}};
        for (Listed& l : listed) {
            l.copy = reinterpret_cast<GameCopy*>(image + l.at);
            DWORD old = 0;
            if (!VirtualProtect(l.copy, 16, PAGE_READWRITE, &old) && !VirtualProtect(l.copy, 16, PAGE_WRITECOPY, &old)) {
                placed = false;
                break;
            }
            strcpy_s(l.buffer, l.from);
            l.copy->data = l.buffer;
            l.copy->size = static_cast<uint32_t>(strlen(l.from));
            l.copy->room = 64;
        }
        std::vector<uint8_t> blank(0x1100, 0);
        auto all = [&](bool ours, int skip) {
            bool ok = true;
            for (int i = 0; i < 4; ++i) {
                if (i == skip) continue;
                const char* want = ours ? cases[i].to : cases[i].from;
                ok = ok && strcmp(cases[i].buffer, want) == 0 && cases[i].text->size == strlen(want);
            }
            return ok;
        };
        auto list = [&](bool ours) {
            bool ok = true;
            for (Listed& l : listed) {
                const char* want = ours ? l.to : l.from;
                ok = ok && strcmp(l.buffer, want) == 0 && l.copy->size == strlen(want);
            }
            return ok;
        };
        bool swapped = false, back = false, small_kept = false, back_again = false, list_swapped = false, list_back = false, list_kept = false;
        if (placed) {
            on_roadworks(1);
            hook(blank.data(), nullptr, nullptr, nullptr, nullptr);
            swapped = all(true, -1);
            list_swapped = list(true);
            Sleep(600);
            on_roadworks(0);
            hook(blank.data(), nullptr, nullptr, nullptr, nullptr);
            back = all(false, -1);
            list_back = list(false);
            strcpy_s(cases[1].buffer, "Dog");
            cases[1].text->size = 3, cases[1].text->room = 4;
            strcpy_s(listed[1].buffer, "Cat Flute");
            listed[1].copy->size = 9;
            Sleep(600);
            on_roadworks(1);
            hook(blank.data(), nullptr, nullptr, nullptr, nullptr);
            small_kept = all(true, 1) && strcmp(cases[1].buffer, "Dog") == 0 && cases[1].text->size == 3;
            list_kept = strcmp(listed[1].buffer, "Cat Flute") == 0 && listed[1].copy->size == 9 && strcmp(listed[0].buffer, "Traffic Cone") == 0;
            Sleep(600);
            on_roadworks(0);
            hook(blank.data(), nullptr, nullptr, nullptr, nullptr);
            back_again = all(false, 1) && strcmp(cases[1].buffer, "Dog") == 0;
            on_roadworks(-1);
        }
        bool ok_names = placed && swapped && back && small_kept && back_again && list_swapped && list_back && list_kept;
        printf("names: on a Roadworks server the game's texts read %s, %s, %s: %s; off it they are the game's own again: %s; a text with too little room is left "
               "alone: %s\n",
               cases[0].to, cases[1].to, cases[3].to, swapped ? "yes" : "NO", back && back_again ? "yes" : "NO", small_kept ? "yes" : "NO");
        printf("names: the game's item list reads the same on a Roadworks server: %s; off it it is the game's own again: %s; a text the mod does not know is left "
               "alone: %s\n",
               list_swapped ? "yes" : "NO", list_back ? "yes" : "NO", list_kept ? "yes" : "NO");
        if (!ok_names) ++failures;
        hook(state.data(), nullptr, nullptr, nullptr, nullptr);
    }

    {
        auto add = reinterpret_cast<void* (*)(void*, void*, uint8_t*)>(find("inventory part", 0x6767E0));
        wchar_t appdata[MAX_PATH] = L"";
        GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
        std::wstring mod = std::wstring(appdata) + L"\\Stormworks\\working\\mods_temp\\9";
        auto write = [](const std::wstring& path, const char* text) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f) return false;
            fputs(text, f);
            fclose(f);
            return true;
        };
        CreateDirectoryW(mod.c_str(), nullptr);
        CreateDirectoryW((mod + L"\\data").c_str(), nullptr);
        CreateDirectoryW((mod + L"\\data\\components").c_str(), nullptr);
        CreateDirectoryW((mod + L"\\data\\definitions").c_str(), nullptr);
        bool made = write(mod + L"\\data\\components\\Test_Gate.bin", "x") && write(mod + L"\\data\\definitions\\test_gun.xml", "x");
        std::vector<uint8_t> part(0x2E10, 0);
        char name[64] = "";
        auto asks = [&](const char* file, uint32_t flags) {
            strcpy_s(name, file);
            const char* data = name;
            uint32_t size = static_cast<uint32_t>(strlen(file));
            memcpy(part.data() + 0x288, &data, sizeof(data));
            memcpy(part.data() + 0x290, &size, 4);
            memcpy(part.data() + 0x2B8, &flags, 4);
            int before = g_parts_added;
            add(nullptr, nullptr, part.data());
            return g_parts_added - before;
        };
        bool ok_parts = add != nullptr && made;
        int other = -1, gate = -1, gun = -1, shown = -1, stock = -1, after = -1;
        if (ok_parts) {
            write(mod + L"\\mod.xml", "<mod name=\"Some Server\" author=\"x\"/>");
            other = asks("test_gate", 0x20000000);
            Sleep(3200);
            write(mod + L"\\mod.xml", "<mod name=\"Parts\" author=\"x\" desc=\"Roadworks parts\"/>");
            gate = asks("test_gate", 0x20002000);
            gun = asks("test_gun", 0x20000000);
            shown = asks("test_gate", 0x2000);
            stock = asks("gun_l", 0x20000000);
            DeleteFileW((mod + L"\\mod.xml").c_str());
            DeleteFileW((mod + L"\\data\\components\\Test_Gate.bin").c_str());
            DeleteFileW((mod + L"\\data\\definitions\\test_gun.xml").c_str());
            Sleep(3200);
            after = asks("test_gate", 0x20000000);
        }
        RemoveDirectoryW((mod + L"\\data\\components").c_str());
        RemoveDirectoryW((mod + L"\\data\\definitions").c_str());
        RemoveDirectoryW((mod + L"\\data").c_str());
        RemoveDirectoryW(mod.c_str());
        ok_parts = ok_parts && other == 1 && gate == 0 && gun == 0 && shown == 1 && stock == 1 && after == 1;
        printf("parts: a hidden part of a Roadworks mod is kept out of the inventory list (%d and %d added), one that is not hidden is listed (%d), a hidden part of "
               "the game itself is left to the game (%d), and so is all of another server's mod (%d) and all once the mod is gone (%d): %s\n",
               gate, gun, shown, stock, other, after, ok_parts ? "yes" : "NO");
        if (!ok_parts) ++failures;
    }

    {
        auto on_roadworks = reinterpret_cast<void (*)(int)>(GetProcAddress(dll, "rwc_on_roadworks"));
        g_icon_detour = reinterpret_cast<IconName* (*)(IconName*, uint32_t, uint32_t)>(find("item icon", 0x626C40));
        auto slot_detour = reinterpret_cast<void* (*)(void*, void*, uint32_t, const HeldItem*)>(find("inventory slot", 0x62A9D0));
        bool ok_held = on_roadworks && g_icon_detour && slot_detour;
        std::string wheat, ore, cone, off, alone;
        if (ok_held) {
            HeldItem crop{28, 0, 11}, iron{28, 0, 1}, c4{31, 0, 0};
            on_roadworks(1);
            slot_detour(nullptr, nullptr, 3, &crop);
            wheat = g_slot_icon;
            slot_detour(nullptr, nullptr, 3, &iron);
            ore = g_slot_icon;
            slot_detour(nullptr, nullptr, 4, &c4);
            cone = g_slot_icon;
            IconName name{};
            alone = g_icon_detour(&name, 28, 3)->data;
            on_roadworks(0);
            slot_detour(nullptr, nullptr, 3, &crop);
            off = g_slot_icon;
            on_roadworks(-1);
            ok_held = wheat == "item_ap_ammo" && ore == "item_coal" && cone == "item_c4" && alone == "item_coal" && off == "item_coal";
        }
        printf("inventory: on a Roadworks server held wheat takes the tile %s, iron ore %s, the cone %s; off the server wheat takes %s: %s\n", wheat.c_str(),
               ore.c_str(), cone.c_str(), off.c_str(), ok_held ? "yes" : "NO");
        if (!ok_held) ++failures;
    }

    GlWindow window;
    if (!window.create(W, H, true)) {
        printf("no OpenGL context\n");
        return 1;
    }
    printf("OpenGL %s (%s)\n", reinterpret_cast<const char*>(glGetString(GL_VERSION)), window.core ? "core profile" : "default profile");
    auto frame = [&](const char* what, std::vector<uint8_t>* out) {
        glViewport(0, 0, W, H);
        glClearColor(0.35f, 0.5f, 0.7f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        g_present(window.dc, nullptr);
        GLenum err = glGetError();
        std::vector<uint8_t> pixels(size_t(W) * H * 4);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

        int changed = 0;
        for (int y = H / 2; y < H; ++y)
            for (int x = W / 2; x < W; ++x) {
                const uint8_t* p = &pixels[(size_t(y) * W + x) * 4];
                if (std::abs(p[0] - 89) > 3 || std::abs(p[1] - 128) > 3 || std::abs(p[2] - 179) > 3) ++changed;
            }
        printf("%-34s gl error 0x%x, pixels drawn %d\n", what, err, changed);
        if (out) *out = pixels;
        return changed;
    };

    using RoutesFn = void (*)(int);
    auto routes = reinterpret_cast<RoutesFn>(GetProcAddress(dll, "rwc_routes"));
    if (routes) routes(0);

    int drawn = 0;
    std::vector<uint8_t> pixels;
    for (int i = 0; i < 12 && drawn == 0; ++i) {
        Sleep(1000);
        hook(state.data(), nullptr, nullptr, nullptr, nullptr);
        drawn = frame("frame", &pixels);
    }
    if (drawn < 10000) {
        printf("FAILED: no minimap was drawn (is there a session map in %%APPDATA%%\\Stormworks\\working\\mods_temp?)\n");
        ++failures;
    } else {
        char path[600];
        snprintf(path, sizeof(path), "%ls", argv[4]);
        write_bmp(path, W, H, pixels);
    }

    state[0x4F8] = 0;
    hook(state.data(), nullptr, nullptr, nullptr, nullptr);
    if (frame("big map open", nullptr) != 0) ++failures, printf("FAILED: drawn while the big map is open\n");

    state[0x4F8] = 1;
    memset(state.data() + 0x530, 0x41, 128);
    hook(state.data(), nullptr, nullptr, nullptr, nullptr);
    if (frame("garbage in the map state", nullptr) != 0) ++failures, printf("FAILED: drawn from garbage\n");

    set_matrix(-23112.5, 71.8, -18856.5, 30.0);
    hook(state.data(), nullptr, nullptr, nullptr, nullptr);
    if (frame("good state again", nullptr) < 10000) ++failures, printf("FAILED: not drawn again\n");

    state[0x1158] = 1;
    hook(state.data(), nullptr, nullptr, nullptr, nullptr);
    if (frame("photo mode", nullptr) != 0) ++failures, printf("FAILED: drawn in photo mode\n");
    state[0x1158] = 0;
    hook(state.data(), nullptr, nullptr, nullptr, nullptr);
    if (frame("after photo mode", nullptr) < 10000) ++failures, printf("FAILED: not drawn again after photo mode\n");

    {
        auto orange = [&](int& min_x, int& max_x, int& min_y, int& max_y) {
            std::vector<uint8_t> px;
            frame("with or without a job mark", &px);
            int n = 0;
            min_x = W, max_x = 0, min_y = H, max_y = 0;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    const uint8_t* p = &px[(size_t(y) * W + x) * 4];
                    if (std::abs(p[0] - 255) > 6 || std::abs(p[1] - 170) > 6 || p[2] > 6) continue;
                    ++n;
                    min_x = std::min(min_x, x), max_x = std::max(max_x, x), min_y = std::min(min_y, y), max_y = std::max(max_y, y);
                }
            return n;
        };
        auto send = [&](const std::vector<uint8_t>& payload, uint32_t claimed) {
            swml_network_message m{};
            m.peer.generation = 4242;
            m.data_size = claimed;
            memcpy(m.data, payload.data(), payload.size());
            swml_event e{};
            e.size = sizeof(e);
            e.topic = "roadworks_core.waypoints";
            e.sender = "roadworks_core";
            e.data = &m;
            e.data_size = static_cast<uint32_t>(offsetof(swml_network_message, data)) + claimed;
            if (g_waypoints) g_waypoints(&e, nullptr);
        };
        auto mark = [&](float x, float z) {
            std::vector<uint8_t> p(13, 0);
            p[0] = 1;
            memcpy(&p[1], &x, 4);
            memcpy(&p[5], &z, 4);
            p[9] = 255, p[10] = 170, p[11] = 0;
            return p;
        };
        int a, b, c, d;
        int none = orange(a, b, c, d);
        send(mark(-23112.5f, -18856.5f + 5000.0f), 13);
        int north = orange(a, b, c, d);
        bool top = north > 40 && d > H - 0.06 * H - 12 && d - c < (b - a);
        send(mark(-23112.5f + 5000.0f, -18856.5f), 13);
        int east = orange(a, b, c, d);
        bool right = east > 40 && b > W - 0.03 * H - 12 && b - a < (d - c);
        send(mark(-23112.5f + 60.0f, -18856.5f), 13);
        int close_by = orange(a, b, c, d);
        std::vector<uint8_t> cut = mark(0, 0);
        send(cut, 9);
        std::vector<uint8_t> many(1, 9);
        send(many, 1);
        int kept = orange(a, b, c, d);
        std::vector<uint8_t> clear(1, 0);
        send(clear, 1);
        int cleared = orange(a, b, c, d);
        bool ok_marks = g_waypoints && none == 0 && top && right && close_by > east + 20 && kept == close_by && cleared == 0;
        printf("job mark: none %d, north %d at the top %s, east %d at the right %s, 60 m away %d with a dot, bad messages keep it %d, cleared %d: %s\n", none,
               north, top ? "yes" : "NO", east, right ? "yes" : "NO", close_by, kept, cleared, ok_marks ? "yes" : "NO");
        if (!ok_marks) ++failures;
    }

    {
        using CompressedImage = void(WINAPI*)(GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void*);
        using GetCompressed = void(WINAPI*)(GLenum, GLint, void*);
        auto compressed = reinterpret_cast<CompressedImage>(wglGetProcAddress("glCompressedTexImage2D"));
        auto get_compressed = reinterpret_cast<GetCompressed>(wglGetProcAddress("glGetCompressedTexImage"));
        auto on_roadworks = reinterpret_cast<void (*)(int)>(GetProcAddress(dll, "rwc_on_roadworks"));
        struct Sheet {
            std::vector<uint8_t> file;
            std::vector<size_t> at;
            std::vector<uint32_t> n;
            GLuint texture = 0;
            int side = 0;
        };
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring ui(exe);
        ui = ui.substr(0, ui.find_last_of(L"\\/")) + L"\\rom\\graphics\\ui\\";
        auto load = [&](const std::wstring& path, Sheet& sheet) {
            FILE* f = nullptr;
            if (!compressed || !get_compressed || _wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
            fseek(f, 0, SEEK_END);
            long size = ftell(f);
            fseek(f, 0, SEEK_SET);
            sheet.file.resize(static_cast<size_t>(size));
            fread(sheet.file.data(), 1, sheet.file.size(), f);
            fclose(f);
            sheet.side = sheet.file[0x0D] | sheet.file[0x0E] << 8;
            int mips = sheet.file[0x11];
            size_t o = 0x13;
            glGenTextures(1, &sheet.texture);
            glBindTexture(GL_TEXTURE_2D, sheet.texture);
            for (int level = 0; level < mips && (sheet.side >> level) >= 4; ++level) {
                uint32_t n = 0;
                memcpy(&n, sheet.file.data() + o, 4);
                sheet.at.push_back(o + 4);
                sheet.n.push_back(n);
                compressed(GL_TEXTURE_2D, level, 0x83F3, sheet.side >> level, sheet.side >> level, 0, static_cast<GLsizei>(n), sheet.file.data() + o + 4);
                o += 4 + n;
            }
            glTexParameteri(GL_TEXTURE_2D, 0x813D, static_cast<GLint>(sheet.at.size()) - 1);
            return glGetError() == GL_NO_ERROR;
        };
        GLuint decoy = 0;
        glGenTextures(1, &decoy);
        glBindTexture(GL_TEXTURE_2D, decoy);
        std::vector<uint8_t> grey(1024 * 1024, 0x55);
        if (compressed) compressed(GL_TEXTURE_2D, 0, 0x83F3, 1024, 1024, 0, 1024 * 1024, grey.data());
        Sheet items, map;
        bool loaded = load(ui + L"gameicons3\\atlas_gameicons3.txtr", items) && load(ui + L"map\\atlas_mapicons.txtr", map);
        auto same_levels = [&](Sheet& sheet) {
            int same = 0;
            glBindTexture(GL_TEXTURE_2D, sheet.texture);
            for (size_t level = 0; level < sheet.at.size(); ++level) {
                std::vector<uint8_t> now(sheet.n[level]);
                get_compressed(GL_TEXTURE_2D, static_cast<GLint>(level), now.data());
                if (memcmp(now.data(), sheet.file.data() + sheet.at[level], now.size()) == 0) ++same;
            }
            return same;
        };
        auto texels = [&](Sheet& sheet, int level) {
            std::vector<uint8_t> out(static_cast<size_t>(sheet.side >> level) * (sheet.side >> level) * 4);
            glBindTexture(GL_TEXTURE_2D, sheet.texture);
            glGetTexImage(GL_TEXTURE_2D, level, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
            return out;
        };
        auto picture = [&](const std::vector<uint8_t>& px, int side, int x0, int y0, int x1, int y1, const wchar_t* name) {
            std::wstring path(argv[4]);
            path = path.substr(0, path.find_last_of(L"\\/") + 1) + name;
            int w = x1 - x0, h = y1 - y0, pad = (4 - w * 3 % 4) % 4;
            std::vector<uint8_t> body;
            for (int y = y1 - 1; y >= y0; --y) {
                for (int x = x0; x < x1; ++x) {
                    const uint8_t* p = &px[(static_cast<size_t>(y) * side + x) * 4];
                    int a = p[3];
                    body.push_back(static_cast<uint8_t>((60 * (255 - a) + p[2] * a) / 255));
                    body.push_back(static_cast<uint8_t>((40 * (255 - a) + p[1] * a) / 255));
                    body.push_back(static_cast<uint8_t>((40 * (255 - a) + p[0] * a) / 255));
                }
                for (int i = 0; i < pad; ++i) body.push_back(0);
            }
            BITMAPFILEHEADER fh{};
            BITMAPINFOHEADER ih{};
            fh.bfType = 0x4D42, fh.bfOffBits = sizeof(fh) + sizeof(ih), fh.bfSize = fh.bfOffBits + static_cast<DWORD>(body.size());
            ih.biSize = sizeof(ih), ih.biWidth = w, ih.biHeight = h, ih.biPlanes = 1, ih.biBitCount = 24;
            FILE* f = nullptr;
            if (_wfopen_s(&f, path.c_str(), L"wb") == 0 && f) {
                fwrite(&fh, sizeof(fh), 1, f), fwrite(&ih, sizeof(ih), 1, f), fwrite(body.data(), 1, body.size(), f);
                fclose(f);
            }
        };
        bool ok_icons = false;
        if (loaded && on_roadworks) {
            int clean = same_levels(items) + same_levels(map), all = static_cast<int>(items.at.size() + map.at.size());
            std::vector<uint8_t> items_before = texels(items, 0), map_before = texels(map, 0);
            on_roadworks(0);
            g_present(window.dc, nullptr);
            on_roadworks(1);
            for (int i = 0; i < 40; ++i) g_present(window.dc, nullptr);
            GLint bound = 0;
            glBindTexture(GL_TEXTURE_2D, decoy);
            g_present(window.dc, nullptr);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
            std::vector<uint8_t> items_now = texels(items, 0), map_now = texels(map, 0), items_small = texels(items, 2);
            auto alpha = [](const std::vector<uint8_t>& px, int side, int x, int y) { return static_cast<int>(px[(static_cast<size_t>(y) * side + x) * 4 + 3]); };
            bool knife = alpha(items_now, 1024, 292 + 32, 292 + 32) > 200 && alpha(items_now, 1024, 292 + 4, 292 + 4) < 30 && alpha(items_now, 1024, 292 + 55, 292 + 55) < 30;
            bool cone = alpha(items_now, 1024, 580 + 32, 148 + 19) > 200 && alpha(items_now, 1024, 580 + 32, 148 + 40) < 60 && alpha(items_now, 1024, 580 + 5, 148 + 54) < 30 &&
                        alpha(items_now, 1024, 580 + 12, 148 + 10) > 200 && alpha(items_now, 1024, 580 + 12, 148 + 54) < 30;
            bool wheat = alpha(items_now, 1024, 220 + 31, 220 + 31) > 200 && alpha(items_now, 1024, 220 + 3, 220 + 3) < 30 && alpha(items_now, 1024, 220 + 60, 220 + 60) < 30;
            bool small = alpha(items_small, 256, (292 + 32) / 4, (292 + 32) / 4) > 150 && alpha(items_small, 256, (292 + 6) / 4, (292 + 6) / 4) < 60;
            auto outside = [&](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, std::initializer_list<int> boxes) {
                int changed = 0;
                for (int y = 0; y < 1024; ++y)
                    for (int x = 0; x < 1024; ++x) {
                        bool in = false;
                        for (auto it = boxes.begin(); it != boxes.end(); it += 2) in = in || (x >= *it - 4 && x < *it + 68 && y >= *(it + 1) - 4 && y < *(it + 1) + 68);
                        if (!in && memcmp(&a[(static_cast<size_t>(y) * 1024 + x) * 4], &b[(static_cast<size_t>(y) * 1024 + x) * 4], 4) != 0) ++changed;
                    }
                return changed;
            };
            int strays = outside(items_before, items_now, {292, 292, 580, 148, 220, 220}) + outside(map_before, map_now, {});
            picture(items_now, 1024, 216, 140, 648, 364, L"icons_items.bmp");
            int painted = same_levels(items) + same_levels(map);
            on_roadworks(0);
            for (int i = 0; i < 3; ++i) g_present(window.dc, nullptr);
            int restored = same_levels(items) + same_levels(map);
            on_roadworks(-1);
            ok_icons = clean == all && knife && cone && wheat && small && strays == 0 && all - painted >= 5 && restored == all && bound == static_cast<GLint>(decoy);
            printf("icons: on a Roadworks server the game's sheets show a knife %s, a cone %s, wheat on a spare tile %s, also in the small sizes %s (%d of %d sizes "
                   "changed), nothing else on the sheets changed (%d pixels), the game's own texture choice is kept %s, and off the server the sheets are "
                   "the game's own again (%d of %d sizes): %s\n",
                   knife ? "yes" : "NO", cone ? "yes" : "NO", wheat ? "yes" : "NO", small ? "yes" : "NO", all - painted, all, strays,
                   bound == static_cast<GLint>(decoy) ? "yes" : "NO", restored, all, ok_icons ? "yes" : "NO");
        } else printf("icons: the test could not load the game's icon sheets: NO\n");
        if (!ok_icons) ++failures;
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    {
        const double px = -23112.5, pz = -18856.5;
        struct Box {
            int n = 0, min_x = 0, max_x = 0, min_y = 0, max_y = 0;
            double cx = 0, cy = 0;
        };
        auto spot = [&](int r, int g, int b) {
            glViewport(0, 0, W, H);
            glClearColor(0.35f, 0.5f, 0.7f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            g_present(window.dc, nullptr);
            std::vector<uint8_t> px_now(size_t(W) * H * 4);
            glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px_now.data());
            Box box;
            box.min_x = W, box.min_y = H;
            double sx = 0, sy = 0;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    const uint8_t* p = &px_now[(size_t(y) * W + x) * 4];
                    if (std::abs(p[0] - r) > 8 || std::abs(p[1] - g) > 8 || std::abs(p[2] - b) > 8) continue;
                    ++box.n, sx += x, sy += y;
                    box.min_x = std::min(box.min_x, x), box.max_x = std::max(box.max_x, x);
                    box.min_y = std::min(box.min_y, y), box.max_y = std::max(box.max_y, y);
                }
            if (box.n) box.cx = sx / box.n, box.cy = sy / box.n;
            return box;
        };
        auto deliver = [&](swml_callback to, const char* topic, const std::vector<uint8_t>& payload) {
            swml_network_message m{};
            m.peer.generation = 4242;
            m.data_size = static_cast<uint32_t>(payload.size());
            memcpy(m.data, payload.data(), payload.size());
            swml_event e{};
            e.size = sizeof(e);
            e.topic = topic;
            e.sender = "roadworks_core";
            e.data = &m;
            e.data_size = static_cast<uint32_t>(offsetof(swml_network_message, data) + payload.size());
            if (to) to(&e, nullptr);
        };
        struct Who {
            double x, z;
            uint8_t r, g, b, flags;
        };
        auto people = [&](const std::vector<Who>& list) {
            std::vector<uint8_t> p(1 + list.size() * 12, 0);
            p[0] = static_cast<uint8_t>(list.size());
            for (size_t i = 0; i < list.size(); ++i) {
                float x = static_cast<float>(list[i].x), z = static_cast<float>(list[i].z);
                memcpy(&p[1 + i * 12], &x, 4);
                memcpy(&p[5 + i * 12], &z, 4);
                p[9 + i * 12] = list[i].r, p[10 + i * 12] = list[i].g, p[11 + i * 12] = list[i].b, p[12 + i * 12] = list[i].flags;
            }
            return p;
        };
        set_matrix(px, 71.8, pz, 0.0);
        hook(state.data(), nullptr, nullptr, nullptr, nullptr);
        Sleep(300);
        hook(state.data(), nullptr, nullptr, nullptr, nullptr);
        for (int i = 0; i < 40; ++i) {
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            spot(0, 0, 0);
        }
        hook(state.data(), nullptr, nullptr, nullptr, nullptr);

        Box none = spot(0, 200, 255);
        Box dark_before = spot(24, 24, 22);
        Box white_plain = spot(255, 255, 255);
        deliver(g_players, "roadworks_core.players", people({{px + 100, pz, 0, 200, 255, 0}}));
        Box one = spot(0, 200, 255);
        Box dark_plain = spot(24, 24, 22);
        deliver(g_players, "roadworks_core.players", people({{px + 100, pz, 0, 200, 255, 1}}));
        Box party = spot(0, 200, 255);
        Box white_party = spot(255, 255, 255);
        deliver(g_players, "roadworks_core.players", people({{px + 100, pz, 0, 200, 255, 0}, {px - 100, pz, 0, 200, 255, 0}, {px + 5000, pz, 0, 200, 255, 0}}));
        Box pair = spot(0, 200, 255);
        std::vector<uint8_t> bad = people({{px, pz, 0, 200, 255, 0}});
        bad.pop_back();
        deliver(g_players, "roadworks_core.players", bad);
        bad = people({{px, pz, 0, 200, 255, 0}});
        bad[0] = 2;
        deliver(g_players, "roadworks_core.players", bad);
        Box kept = spot(0, 200, 255);
        Box self;
        self.cx = (pair.min_x + pair.max_x) * 0.5, self.cy = pair.cy;
        bool ok_people = g_players && none.n == 0 && one.n >= 8 && pair.n == one.n * 2 && party.n == one.n && white_party.n == white_plain.n && dark_plain.n <= dark_before.n &&
                         kept.n == pair.n &&
                         one.cx > self.cx + 15 && std::fabs(one.cy - self.cy) < 2;
        printf("players: none %d, one dot %d px 100 m east at %.0f,%.0f, no outline for it or for a party member (%d px again, %d dark px before and %d with it), two 100 m east and "
               "west %d px from x %d to %d and one 5 km away not drawn, bad messages keep them %d: %s\n",
               none.n, one.n, one.cx, one.cy, party.n, dark_before.n, dark_plain.n, pair.n, pair.min_x, pair.max_x, kept.n, ok_people ? "yes" : "NO");
        if (!ok_people) ++failures;

        int still = pair.max_x - pair.min_x;
        double z = pz;
        Box moving;
        for (int i = 0; i < 16; ++i) {
            Sleep(250);
            z += 10.0;
            set_matrix(px, 71.8, z, 0.0);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            deliver(g_players, "roadworks_core.players", people({{px + 100, z, 0, 200, 255, 0}, {px - 100, z, 0, 200, 255, 0}}));
            moving = spot(0, 200, 255);
        }
        int fast = moving.max_x - moving.min_x;
        WritePrivateProfileStringW(L"minimap", L"speed_zoom", L"0", g_settings.c_str());
        Box fixed;
        for (int i = 0; i < 36; ++i) {
            Sleep(250);
            z += 10.0;
            set_matrix(px, 71.8, z, 0.0);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            deliver(g_players, "roadworks_core.players", people({{px + 100, z, 0, 200, 255, 0}, {px - 100, z, 0, 200, 255, 0}}));
            fixed = spot(0, 200, 255);
        }
        int off = fixed.max_x - fixed.min_x;
        WritePrivateProfileStringW(L"minimap", L"speed_zoom", nullptr, g_settings.c_str());
        bool ok_zoom = still > 40 && fast < still * 0.75 && fast > still * 0.5 && std::abs(off - still) <= 3;
        printf("zoom: two dots 200 m apart are %d px apart standing, %d px at 144 km/h, %d px with the setting off: %s\n", still, fast, off,
               ok_zoom ? "yes" : "NO");
        if (!ok_zoom) ++failures;

        deliver(g_players, "roadworks_core.players", people({}));
        Box gone = spot(0, 200, 255);
        set_matrix(px, 71.8, pz, 0.0);
        hook(state.data(), nullptr, nullptr, nullptr, nullptr);
        Sleep(300);
        hook(state.data(), nullptr, nullptr, nullptr, nullptr);
        for (int i = 0; i < 60; ++i) {
            Sleep(50);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            spot(0, 0, 0);
        }
        std::vector<uint8_t> job(13, 0);
        float jx = -21900.0f, jz = -17700.0f;
        job[0] = 1;
        memcpy(&job[1], &jx, 4);
        memcpy(&job[5], &jz, 4);
        job[9] = 255, job[10] = 0, job[11] = 255;
        deliver(g_waypoints, "roadworks_core.waypoints", job);
        Box plain = spot(255, 0, 255);
        if (routes) routes(1);
        Box line;
        auto holds = [&](const Box& box) { return plain.cx >= box.min_x && plain.cx <= box.max_x && plain.cy >= box.min_y && plain.cy <= box.max_y; };
        for (int i = 0; i < 40 && (line.n == 0 || holds(line)); ++i) {
            Sleep(100);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            line = spot(255, 0, 255);
        }
        bool reaches = line.max_x > self.cx - 8 && line.min_x < self.cx + 8 && line.max_x - line.min_x + line.max_y - line.min_y > 50;
        bool no_ring = plain.max_x > self.cx + 30 && !holds(line);
        if (routes) routes(0);
        Box paused;
        for (int i = 0; i < 20; ++i) {
            Sleep(50);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            paused = spot(255, 0, 255);
        }
        std::vector<uint8_t> clear(1, 0);
        deliver(g_waypoints, "roadworks_core.waypoints", clear);
        bool ok_route = routes && gone.n == 0 && plain.n > 40 && line.n > 60 && reaches && no_ring && paused.n == plain.n;
        printf("route: the job mark alone %d px, with the way along the roads %d px from x %d to %d and y %d to %d (you are at %.0f,%.0f) and no mark on the ring %s, without again %d: "
               "%s\n",
               plain.n, line.n, line.min_x, line.max_x, line.min_y, line.max_y, self.cx, self.cy, no_ring ? "yes" : "NO", paused.n, ok_route ? "yes" : "NO");
        if (!ok_route) ++failures;
        if (line.n > 0) {
            if (routes) routes(1);
            deliver(g_waypoints, "roadworks_core.waypoints", job);
            for (int i = 0; i < 30; ++i) {
                Sleep(100);
                hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                Box now = spot(255, 0, 255);
                if (now.n > 60 && now.max_x < self.cx + 30) break;
            }
            double half_w = 600.0, half_h = half_w * H / W;
            double view[16] = {1 / half_w, 0, 0, 0, 0, 0, -0.0005, 0, 0, 1 / half_h, 0, 0, -px / half_w, -pz / half_h, -0.9, 1};
            memcpy(state.data() + 0x7A0, view, sizeof(view));
            state[0x4F8] = 0;
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            Box big = spot(255, 0, 255);
            view[0] = 1 / (half_w * 2), view[12] = -px / (half_w * 2);
            memcpy(state.data() + 0x7A0, view, sizeof(view));
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            Box odd = spot(255, 0, 255);
            state[0x4F8] = 1;
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            bool ok_big = big.n > 300 && big.max_x - big.min_x + big.max_y - big.min_y > 300 && big.min_x < W / 2 + 12 && big.max_x > W / 2 - 12 && odd.n == 0;
            printf("big map: with the map open the way is drawn across it, %d px from x %d to %d and y %d to %d (the middle is %d,%d), and nothing when its view "
                   "does not fit the window (%d px): %s\n",
                   big.n, big.min_x, big.max_x, big.min_y, big.max_y, W / 2, H / 2, odd.n, ok_big ? "yes" : "NO");
            if (!ok_big) ++failures;
            deliver(g_players, "roadworks_core.players", people({{px + 60, pz + 40, 255, 255, 255, 0}, {px - 80, pz - 30, 90, 200, 90, 1}}));
            std::vector<uint8_t> shot;
            WritePrivateProfileStringW(L"minimap", L"size", L"70", g_settings.c_str());
            for (int i = 0; i < 40; ++i) {
                Sleep(100);
                hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                frame("route and players", &shot);
            }
            char path[600];
            snprintf(path, sizeof(path), "%ls.route.bmp", argv[4]);
            write_bmp(path, W, H, shot);
            WritePrivateProfileStringW(L"minimap", L"size", nullptr, g_settings.c_str());
            if (routes) routes(0);
            deliver(g_waypoints, "roadworks_core.waypoints", clear);
            deliver(g_players, "roadworks_core.players", people({}));
            Sleep(2600);
        }
    }

    {
        auto orange = [&](const char* what, double& cx, double& cy) {
            std::vector<uint8_t> px;
            frame(what, &px);
            int n = 0;
            double sx = 0, sy = 0;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    const uint8_t* p = &px[(size_t(y) * W + x) * 4];
                    if (std::abs(p[0] - 255) > 6 || std::abs(p[1] - 170) > 6 || p[2] > 6) continue;
                    ++n, sx += x, sy += y;
                }
            cx = n ? sx / n : 0, cy = n ? sy / n : 0;
            return n;
        };
        WritePrivateProfileStringW(L"minimap", L"rotate", L"1", g_settings.c_str());
        Sleep(2600);
        swml_network_message m{};
        m.data_size = 13;
        float mx = -23112.5f, mz = -18856.5f + 5000.0f;
        m.data[0] = 1;
        memcpy(&m.data[1], &mx, 4);
        memcpy(&m.data[5], &mz, 4);
        m.data[9] = 255, m.data[10] = 170, m.data[11] = 0;
        swml_event e{};
        e.size = sizeof(e);
        e.topic = "roadworks_core.waypoints";
        e.sender = "roadworks_core";
        e.data = &m;
        e.data_size = static_cast<uint32_t>(offsetof(swml_network_message, data)) + 13;
        if (g_waypoints) g_waypoints(&e, nullptr);
        std::vector<uint8_t> camera(0x100, 0);
        auto look = [&](double heading_deg) {
            double h = heading_deg * 3.14159265358979 / 180.0, s = std::sin(h), c = std::cos(h);
            double lm[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, -23112.5, 73.4, -18856.5, 1};
            memcpy(camera.data() + 8, lm, sizeof(lm));
        };
        double ax, ay, bx, by, cx, cy, dx, dy;
        set_matrix(-23112.5, 71.8, -18856.5, 90.0);
        look(0.0);
        hook(state.data(), nullptr, nullptr, nullptr, camera.data());
        int seated = orange("in a seat that faces east", ax, ay);
        set_matrix(-23112.5, 71.8, -18856.5, 0.0);
        look(90.0);
        hook(state.data(), nullptr, nullptr, nullptr, camera.data());
        int east = orange("on foot, looking east", bx, by);
        look(0.0);
        hook(state.data(), nullptr, nullptr, nullptr, camera.data());
        int north = orange("on foot, looking north", cx, cy);
        look(180.0);
        hook(state.data(), nullptr, nullptr, nullptr, camera.data());
        int south = orange("on foot, looking south", dx, dy);
        bool same = seated > 40 && east > 40 && std::fabs(ax - bx) < 2 && std::fabs(ay - by) < 2;
        bool turns = north > 40 && south > 40 && cy > by + 30 && dy < by - 30 && std::fabs(cx - dx) < 3 && std::fabs(bx - cx) > 30;
        printf("on foot: the map turns with the camera like it does with a seat (mark at %.0f,%.0f and %.0f,%.0f), north %.0f,%.0f, south %.0f,%.0f: %s\n",
               ax, ay, bx, by, cx, cy, dx, dy, same && turns ? "yes" : "NO");
        if (!same || !turns) ++failures;
    }

    Sleep(700);
    if (frame("map code silent for 0.7 s", nullptr) != 0) ++failures, printf("FAILED: drawn while the game's map code is silent\n");

    printf(failures ? "FAILED: %d\n" : "host test passed\n", failures);
    fflush(stdout);
    ExitProcess(failures ? 1 : 0);
}
