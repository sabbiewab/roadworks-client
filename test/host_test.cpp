#include "gl_window.h"
#include "swml_v4.h"

#include <cmath>
#include <map>
#include <string>

static std::wstring g_mod_dir, g_settings;
static uintptr_t g_game = 0;
struct Hooked {
    std::string what;
    void* target = nullptr;
    void* detour = nullptr;
};
static std::vector<Hooked> g_hooks;
static swml_callback g_season = nullptr;
static swml_callback g_waypoints = nullptr;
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
    if (element == g_field && ctx == &g_fake_ctx) g_field_text.assign(s->data, s->len);
}

static void original_stub(void*, void*, void*, void*, void*) { ++g_original_calls; }
static uintptr_t update_stub(void* weather, void*, void*, void*, void*, void*, void*, void*)
{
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
static swml_result v2_subscribe(swml_mod*, const char* topic, swml_callback cb, void*, swml_handle* handle)
{
    if (!strcmp(topic, "roadworks_core.waypoints")) {
        g_waypoints = cb;
        *handle = 4;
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
    if (page != 200) return SWML_NOT_FOUND;
    *active = g_page_active;
    return SWML_OK;
}
static swml_result ui_children(swml_mod*, swml_ui_handle parent, swml_ui_handle* out, uint32_t capacity, uint32_t* needed)
{
    if (parent != 200) return SWML_NOT_FOUND;
    *needed = 11;
    if (capacity < 11) return SWML_BUFFER_SMALL;
    for (uint32_t i = 0; i < 11; ++i) out[i] = 201 + i;
    return SWML_OK;
}
static swml_result ui_inspect(swml_mod*, swml_ui_handle element, swml_ui_info* info)
{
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
    if (!g_made.count(element)) return SWML_NOT_FOUND;
    g_text[element] = text;
    return SWML_OK;
}
static swml_result setting_write(swml_mod*, const wchar_t* section, const wchar_t* key, const wchar_t* value)
{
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
    else return 0;
    return 1;
}
static int api_hook_export(swml_mod*, const wchar_t*, const char*, void*, void**) { return 0; }
static void api_on_present(swml_mod*, swml_present_cb cb, void*) { g_present = cb; }
static void api_on_frame(swml_mod*, swml_frame_cb, void*) {}
static int api_on_loop(swml_mod*, swml_loop_begin_cb, swml_loop_end_cb, swml_loop_idle_cb, void*) { return 0; }
static void api_set_status(swml_mod*, const char* text)
{
    g_status = text;
    printf("  [host] status: %s\n", text);
}

int wmain(int argc, wchar_t** argv)
{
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
    printf("init returned %d, %zu hooks, present callback %s, topic %s, UI class %s\n", ok, g_hooks.size(), g_present ? "set" : "missing", g_topic.c_str(),
           g_ui_class.c_str());
    int failures = 0;
    if (!ok || !g_detour || !update_detour || !air_detour || !sample_detour || !page_detour || !fade_detour || !g_present || !g_season || !g_ui || g_status != "OK" ||
        g_topic != "roadworks_core.season" || g_ui_class != "c_ui_element_hud_interface") {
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
        swml_ui_event e{};
        e.size = sizeof(e);
        e.kind = SWML_UI_MOUNT;
        e.root = 100;
        g_ui(&e, nullptr);
        e.kind = SWML_UI_UPDATE;
        g_ui(&e, nullptr);
        bool hidden = g_visible == 0 && g_visible_calls == 2 && g_found_class == "c_ui_element_time_date_panel";
        printf("clock: the time panel is found and hidden on mount and on each update: %s\n", hidden ? "yes" : "NO");
        if (!hidden) ++failures;
        bool away = g_panel_moves == 1 && std::fabs(g_panel_rect.x - 99.95f) < 1e-3f && std::fabs(g_panel_rect.y + 0.05f) < 1e-6f &&
                    g_panel_rect.anchor == SWML_UI_TOP_RIGHT;
        g_panel_rect.x = -0.05f;
        g_ui(&e, nullptr);
        bool again = g_panel_moves == 2 && std::fabs(g_panel_rect.x - 99.95f) < 1e-3f;
        printf("clock: the time panel is moved off the screen once, and again when the game puts it back: %s\n", away && again ? "yes" : "NO");
        if (!away || !again) ++failures;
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

    std::vector<uint8_t> state(0x1100, 0);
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
