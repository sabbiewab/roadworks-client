#include "../src/drunk.h"
#include "gl_window.h"
#include "swml_v4.h"

#include <algorithm>
#include <cmath>
#include <limits>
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
static swml_callback g_stab = nullptr;
static swml_callback g_drink = nullptr;

static const size_t kMapPlace = 0x2B28, kInputPlace = 0xCE338;
struct State {
    std::vector<uint8_t> game;
    explicit State(size_t size) : game(kMapPlace + size, 0) {}
    uint8_t* data() { return game.data() + kMapPlace; }
    uint8_t& operator[](size_t i) { return game[kMapPlace + i]; }
};

static uintptr_t (*g_push_detour)(void*, void*) = nullptr;
static const void *g_keys_type = nullptr, *g_stick_type = nullptr;
struct Sent {
    int keys = 0, stick = 0;
    uint64_t held = 0;
    float x = 0, y = 0;
};
static Sent g_sent;

static void mix_stub(void*, void* out, const void*, uint32_t frames)
{
    static double at = 0;
    for (uint32_t i = 0; i < frames; ++i, at += 1.0) static_cast<float*>(out)[i * 2] = static_cast<float*>(out)[i * 2 + 1] = static_cast<float>(0.5 * std::sin(at * 2.0 * 3.14159265 * 5000.0 / 44100.0));
}

static uintptr_t push_stub(void*, void* event)
{
    const uint8_t* e = static_cast<const uint8_t*>(event);
    const void* type = nullptr;
    memcpy(&type, e, sizeof(type));
    if (type == g_keys_type) ++g_sent.keys, memcpy(&g_sent.held, e + 0x10, 8);
    if (type == g_stick_type) ++g_sent.stick, memcpy(&g_sent.x, e + 0x10, 4), memcpy(&g_sent.y, e + 0x14, 4);
    return 7;
}

static uintptr_t send_stub(void* self, void*, void* queue)
{
    uint8_t* game = nullptr;
    memcpy(&game, static_cast<uint8_t*>(self) + kInputPlace, sizeof(game));
    alignas(8) uint8_t event[0x60] = {};
    if (game[0x1A61]) {
        memcpy(event, &g_keys_type, 8);
        memcpy(event + 0x10, game + 0x1A20, 16);
        g_push_detour(queue, event);
        game[0x1A61] = 0;
    }
    if (game[0x1A63]) {
        memcpy(event, &g_stick_type, 8);
        memcpy(event + 0x10, game + 0x1A50, 16);
        g_push_detour(queue, event);
        game[0x1A63] = 0;
    }
    return 5;
}

static double loud(const std::vector<float>& s, size_t from, size_t to)
{
    double sum = 0;
    for (size_t i = from; i < to; ++i) sum += static_cast<double>(s[i]) * s[i];
    return std::sqrt(sum / static_cast<double>(to - from));
}

static std::vector<float> through(drunk::Sound& sound, double hz, double level, double seconds)
{
    std::vector<float> s(static_cast<size_t>(44100 * seconds) * 2);
    for (size_t i = 0; i < s.size() / 2; ++i) s[i * 2] = s[i * 2 + 1] = static_cast<float>(0.5 * std::sin(static_cast<double>(i) * 2.0 * 3.14159265358979 * hz / 44100.0));
    for (size_t i = 0; i < s.size() / 2; i += 441) sound.process(&s[i * 2], static_cast<uint32_t>(std::min<size_t>(441, s.size() / 2 - i)), 2, 44100, level);
    return s;
}

static const float kRow14[] = {0.0f, 0.12f, 0.05f, 0.3f, 0.0f, -0.2f, 0.0f};
static const float kRow38[] = {1.0f, 0.0f, 0.0f, 0.3f, -0.2f, -0.5f, 0.0f};
static int g_can = 14, g_row = 14;
static bool g_has_pack = false, g_has_meter = false;
struct MeshPath {
    const char* data;
    uint32_t len, cap;
};
static bool g_has_open = true;
static int g_loads = 0;
static uint8_t g_mesh_data[5][0x58];
static void* g_mesh_refs[5][2];
static void* g_shelf[0x1800];
static int g_fist_seen[2] = {-1, -1};
static uintptr_t load_stub(void*, void*, const MeshPath* path, void** out)
{
    ++g_loads;
    int which = strcmp(path->data, "meshes/roadworks_beer_open.mesh") == 0 ? 1 : strcmp(path->data, "meshes/equipment_handitem_smg_ammo.mesh") == 0 ? 2 : strcmp(path->data, "meshes/equipment_handitem_c4_detonator.mesh") == 0 ? 3 : strcmp(path->data, "meshes/roadworks_beer_pack_hand.mesh") == 0 ? 4 : 0;
    bool there = which == 4 ? g_has_pack : which != 1 || g_has_open;
    memset(g_mesh_data[which], 0, sizeof(g_mesh_data[which]));
    g_mesh_data[which][0] = there;
    g_mesh_data[which][0x10] = there;
    static const double kFlare[3] = {0.065, 0.18, 0.12}, kSmg[3] = {0.078, 0.242, 0.031}, kCan14[3] = {0.066, 0.066, 0.157}, kCan38[3] = {0.097, 0.165, 0.076}, kPack14[3] = {0.182, 0.126, 0.223}, kDetonator[3] = {0.116, 0.030, 0.252}, kMeter[3] = {0.037, 0.061, 0.190};
    const double* wide = which == 3 ? (g_has_meter ? kMeter : kDetonator) : which == 0 && g_has_pack ? kPack14 : which == 2 ? (g_can == 38 ? kCan38 : kSmg) : (g_can == 14 ? kCan14 : kFlare);
    double box[6];
    for (int i = 0; i < 3; ++i) box[i] = -0.01 * (i + 1), box[i + 3] = box[i] + wide[i];
    memcpy(g_mesh_data[which] + 0x18, box, sizeof(box));
    g_mesh_refs[which][0] = g_mesh_data[which];
    *out = g_mesh_refs[which];
    return strlen(path->data) == path->len && path->cap > path->len ? 5 : 0;
}
static void** held_stub(void* shelf, const uint8_t* item)
{
    int id;
    memcpy(&id, item, 4);
    return static_cast<void**>(shelf) + 0xDC + id;
}
static int g_posed = 0;
static uintptr_t (*g_solver)(void*, void*) = nullptr;
static uintptr_t solve_stub(void*, void*) { return 3; }
static double g_head_up = 0;
static void head_of(const void* who, float* head)
{
    const uint8_t* body = static_cast<const uint8_t*>(who);
    float aim[9];
    double chest[12], c = std::cos(g_head_up), s = std::sin(g_head_up);
    memcpy(aim, body + 0x4520, sizeof(aim));
    memcpy(chest, body + 0x4728, sizeof(chest));
    for (int k = 0; k < 3; ++k) {
        double way[3] = {};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) way[i] += aim[i * 3 + j] * chest[k * 4 + j];
        head[k] = static_cast<float>(-way[0]);
        head[3 + k] = static_cast<float>(c * way[1] - s * way[2]);
        head[6 + k] = static_cast<float>(-(s * way[1] + c * way[2]));
    }
}
static uintptr_t (*g_spine)(void*, float*, float*, float*, uint8_t) = nullptr;
static uintptr_t spine_stub(void* who, float* stomach, float* chest, float* head, uint8_t)
{
    for (float* m : {stomach, chest})
        for (int i = 0; i < 9; ++i) m[i] = i % 4 == 0 ? 1.0f : 0.0f;
    head_of(who, head);
    return 11;
}
static int g_drawn_id = -1, g_drawn_left = -1;
static uintptr_t figure_stub(uint64_t, uint64_t who, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t last)
{
    float turns[3][9];
    if (g_spine) g_spine(reinterpret_cast<void*>(who), turns[0], turns[1], turns[2], 0);
    const uint8_t* bag = nullptr;
    int picked = 0;
    memcpy(&bag, reinterpret_cast<uint8_t*>(who) + 0x258, sizeof(bag));
    memcpy(&picked, bag + 0x240, 4);
    memcpy(&g_drawn_id, bag + 0x24C + 0x1C * picked, 4);
    memcpy(&g_drawn_left, bag + 0x24C + 0x1C * picked + 8, 4);
    if (last == reinterpret_cast<uint64_t>(g_shelf))
        for (int i = 0; i < 2; ++i) g_fist_seen[i] = reinterpret_cast<const uint8_t*>(g_shelf)[(i ? 0x7BD0 : 0x1618) + 14 * 0xA8 + 5];
    return static_cast<uintptr_t>(last);
}
static uintptr_t pose_stub(void* who)
{
    ++g_posed;
    uint8_t* body = static_cast<uint8_t*>(who);
    double pole[3] = {0.25, -0.43, 0.24};
    memcpy(body + 0x47C0, pole, sizeof(pole));
    if (g_solver) g_solver(body + 0x45A8, nullptr);
    float turns[3][9];
    if (g_spine) g_spine(who, turns[0], turns[1], turns[2], 0);
    return 9;
}

static uint8_t* row_of_beer() { return reinterpret_cast<uint8_t*>(g_game + 0xDC9F10 + g_row * 200); }

static void fill_row()
{
    DWORD old = 0;
    VirtualProtect(row_of_beer(), 200, PAGE_WRITECOPY, &old);
    memset(row_of_beer(), 0, 200);
    memcpy(row_of_beer() + 0x54, kRow14, sizeof(kRow14));
    float left = -0.23f;
    uint32_t flags = 6;
    memcpy(row_of_beer() + 0x94, &left, 4);
    memcpy(row_of_beer() + 0xC4, &flags, 4);
    g_row = 38;
    VirtualProtect(row_of_beer(), 200, PAGE_WRITECOPY, &old);
    memset(row_of_beer(), 0, 200);
    memcpy(row_of_beer() + 0x54, kRow38, sizeof(kRow38));
    int most = 40;
    memcpy(row_of_beer() + 0x40, &most, 4);
    flags = 2;
    memcpy(row_of_beer() + 0xC4, &flags, 4);
    g_row = 14;
}

static void rim_place(const float* hand, const float* row_turn, const float* kick, double side, double* out)
{
    double a = row_turn[0] + kick[0], b = row_turn[1] + kick[1], c = row_turn[2] + kick[2];
    double v[3] = {-0.034, side, -0.101};
    auto spin = [&](int i, int j, double by) {
        double p = v[i], q = v[j];
        v[i] = p * std::cos(by) - q * std::sin(by);
        v[j] = p * std::sin(by) + q * std::cos(by);
    };
    spin(1, 2, a);
    spin(2, 0, b);
    spin(0, 1, c);
    out[0] = hand[0] + v[1];
    out[1] = hand[1] - v[2];
    out[2] = hand[2] - v[0];
}

static bool effects()
{
    drunk::Sound plain, low, high, fade;
    std::vector<float> untouched = through(plain, 440, 0, 0.2);
    double off = 0;
    for (size_t i = 0; i < untouched.size() / 2; ++i) off = std::max(off, std::fabs(untouched[i * 2] - 0.5 * std::sin(static_cast<double>(i) * 2.0 * 3.14159265358979 * 440 / 44100.0)));
    std::vector<float> bass = through(low, 120, 1, 4), treble = through(high, 6000, 1, 4);
    size_t late = 44100 * 2 * 2;
    double kept = loud(bass, late, bass.size()) / 0.3536, lost = loud(treble, late, treble.size()) / 0.3536;
    through(fade, 440, 0, 0.1);
    std::vector<float> in = through(fade, 200, 1, 2), out = through(fade, 200, 0, 4);
    double jump = 0, peak = 0;
    for (const std::vector<float>* s : {&in, &out})
        for (size_t i = 2; i < s->size(); ++i) jump = std::max(jump, static_cast<double>(std::fabs((*s)[i] - (*s)[i - 2]))), peak = std::max(peak, static_cast<double>(std::fabs((*s)[i])));
    bool sound = off < 1e-6 && kept > 0.3 && kept < 1.7 && lost < 0.12 && jump < 0.045 && peak < 1.0;
    printf("drunk sound: nothing changes when sober (%.7f): at full strength a low tone keeps %.0f%%, a high one %.0f%%, no jump going in or out (%.3f), peak %.2f: %s\n", off, kept * 100, lost * 100, jump, peak, sound ? "yes" : "NO");

    drunk::Sound echo, none;
    std::vector<float> burst(44100 * 2 * 3, 0.0f), dry;
    for (size_t i = 0; i < 44100 * 2; ++i) burst[i] = 0.0f;
    for (size_t i = 0; i < 2205; ++i) burst[(44100 + i) * 2] = burst[(44100 + i) * 2 + 1] = static_cast<float>(0.5 * std::sin(static_cast<double>(i) * 2.0 * 3.14159265358979 * 400 / 44100.0));
    dry = burst;
    echo.process(burst.data(), 44100 * 3, 2, 44100, 1.0);
    none.process(dry.data(), 44100 * 3, 2, 44100, 0.0);
    auto part = [&](const std::vector<float>& s, double from) { size_t a = static_cast<size_t>((1.0 + from) * 44100) * 2; return loud(s, a, a + 8820); };
    double said = part(burst, 0.0), once = part(burst, 0.33), twice = part(burst, 0.66), between = part(burst, 0.18), plain_after = part(dry, 0.33);
    bool echoes = once > said * 0.5 && twice > said * 0.25 && twice < once && between < once * 0.3 && plain_after < 1e-6;
    printf("drunk echo: a short tone comes back after a third of a second at %.0f%% and again at %.0f%%, quiet between them (%.0f%%), no echo when sober: %s\n", once / said * 100, twice / said * 100, between / said * 100, echoes ? "yes" : "NO");

    drunk::Drift drift;
    double way = 0, farthest = 0, nod = 0, tall = 0, quick = 0, before = 0;
    int turned_back = 0;
    for (int i = 0; i < 60 * 120; ++i) {
        drunk::Turn by = drift.step(1.0 / 60.0);
        way += by.yaw, nod += by.pitch;
        quick = std::max(quick, std::fabs(by.yaw - before));
        before = by.yaw;
        farthest = std::max(farthest, std::fabs(way));
        tall = std::max(tall, std::fabs(nod));
        if (i % 600 == 599) turned_back += std::fabs(way) < 0.05;
    }
    bool drifts = farthest > 1.5 && tall < 0.12 && quick < 0.001 && turned_back <= 1;
    printf("drunk drift: in two minutes the view goes up to %.1f rad off and is not led back (%d of 12 looks near the start), up and down at most %.2f, no jerk (%.4f): %s\n", farthest, turned_back, tall, quick, drifts ? "yes" : "NO");

    drunk::Hands hands, sober, seated;
    int slips = 0, left = 0, right = 0, loose = 0, back = 0, seat_back = 0, seat_slip = 0, ticks = 0, in_slip = 0, sober_slips = 0;
    for (uint64_t now = 1000; now < 121000; now += 16, ++ticks) {
        if (hands.step(1.0, now, true) && hands.slip() != drunk::kNone) {
            ++slips;
            (hands.slip() == drunk::kLeft ? left : hands.slip() == drunk::kRight ? right : hands.slip() == drunk::kLoose ? loose : back)++;
        }
        in_slip += hands.slip() != drunk::kNone;
        sober.step(0.0, now, true);
        seated.step(1.0, now, false);
        seat_slip += seated.slip() != drunk::kNone;
        seat_back += seated.slip() == drunk::kBack || (seated.keys(0) != 0);
        sober_slips += sober.slip() != drunk::kNone;
    }
    hands.set(drunk::kLeft);
    bool keys = hands.keys(4) == 5 && hands.keys(6) == 5 && hands.keys(0) == 1 && hands.keys(0x80) == 0x81;
    hands.set(drunk::kBack);
    keys = keys && hands.keys(4) == 8 && hands.keys(0) == 8;
    hands.set(drunk::kRight);
    keys = keys && hands.keys(5) == 6;
    hands.set(drunk::kLoose);
    keys = keys && hands.keys(0x84) == 0x80;
    hands.set(drunk::kNone);
    keys = keys && hands.keys(5) == 5;
    bool fair = slips > 50 && slips < 200 && left > 10 && right > 10 && loose > 3 && back > 3 && sober_slips == 0 && in_slip * 100 / ticks > 50 && in_slip * 100 / ticks < 80 && seat_back == 0 && seat_slip < in_slip;
    printf("drunk hands: in two minutes at full strength %d slips (%d left, %d right, %d let go, %d back), %d%% of the time, in a seat %d%% and never by itself, sober none; other keys are left alone: %s\n", slips, left, right, loose, back, in_slip * 100 / ticks, seat_slip * 100 / ticks, keys && fair ? "yes" : "NO");
    return sound && echoes && drifts && keys && fair;
}
static swml_callback g_party = nullptr;
static int g_events_calls = 0;
static uintptr_t events_stub(void*, void*, void*, void*, void*, void*)
{
    ++g_events_calls;
    return 7;
}
struct Sprayed {
    int calls = 0;
    void* holder = nullptr;
    void* options = nullptr;
    float damage = 0, scale = 0;
    int skip = -1, wet = -1;
    double place[3] = {};
    float way[3] = {};
};
static Sprayed g_sprayed;
static void blood_stub(void* holder, void* options, float damage, float scale, uint8_t skip, const double* place, const float* way, uint8_t wet)
{
    ++g_sprayed.calls;
    g_sprayed.holder = holder, g_sprayed.options = options;
    g_sprayed.damage = damage, g_sprayed.scale = scale;
    g_sprayed.skip = skip, g_sprayed.wet = wet;
    memcpy(g_sprayed.place, place, sizeof(g_sprayed.place));
    memcpy(g_sprayed.way, way, sizeof(g_sprayed.way));
}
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
    if (!strcmp(topic, "roadworks_core.party_routes")) {
        g_party = cb;
        *handle = 9;
        return SWML_OK;
    }
    if (!strcmp(topic, "roadworks_core.drink")) {
        g_drink = cb;
        *handle = 10;
        return SWML_OK;
    }
    if (!strcmp(topic, "roadworks_core.stab")) {
        g_stab = cb;
        *handle = 8;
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
static swml_result asset_read_stub(swml_mod*, const char* relative, void* out, uint32_t capacity, uint32_t* needed)
{
    *needed = 0;
    std::wstring path = g_mod_dir + L"\\assets\\" + std::wstring(relative, relative + strlen(relative));
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return SWML_NOT_FOUND;
    DWORD size = GetFileSize(file, nullptr), got = 0;
    *needed = size;
    swml_result result = SWML_BUFFER_SMALL;
    if (capacity >= size) result = ReadFile(file, out, size, &got, nullptr) && got == size ? SWML_OK : SWML_IO_ERROR;
    CloseHandle(file);
    return result;
}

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
    uint8_t used = 0;
    uint8_t rest[15] = {};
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

static int g_map_draws = 0;
static void map_draw_stub(void*, void*, void*, void*, uintptr_t, void*) { ++g_map_draws; }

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
    else if (name == "sound mix") *original = reinterpret_cast<void*>(&mix_stub);
    else if (name == "player input") *original = reinterpret_cast<void*>(&send_stub);
    else if (name == "player input event") *original = reinterpret_cast<void*>(&push_stub);
    else if (name == "inventory slot") *original = reinterpret_cast<void*>(&slot_stub);
    else if (name == "inventory part") *original = reinterpret_cast<void*>(&part_stub);
    else if (name == "map drawing") *original = reinterpret_cast<void*>(&map_draw_stub);
    else if (name == "arm pose") *original = reinterpret_cast<void*>(&pose_stub);
    else if (name == "model loader") *original = reinterpret_cast<void*>(&load_stub);
    else if (name == "head turn") {
        *original = reinterpret_cast<void*>(&spine_stub);
        g_spine = reinterpret_cast<uintptr_t (*)(void*, float*, float*, float*, uint8_t)>(detour);
    }
    else if (name == "character drawing") *original = reinterpret_cast<void*>(&figure_stub);
    else if (name == "held model") *original = reinterpret_cast<void*>(&held_stub);
    else if (name == "arm solver") {
        *original = reinterpret_cast<void*>(&solve_stub);
        g_solver = reinterpret_cast<uintptr_t (*)(void*, void*)>(detour);
    }
    else if (name == "server events") *original = reinterpret_cast<void*>(&events_stub);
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
    fill_row();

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
    v4.asset_read = &asset_read_stub;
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
    auto serve = [&](int item) {
        g_can = item;
        for (const Hooked& h : g_hooks) {
            if (h.what != "model loader") continue;
            auto load = reinterpret_cast<uintptr_t (*)(void*, void*, const MeshPath*, void**)>(h.detour);
            for (const char* name : {"meshes/equipment_handitem_flaregun_ammo.mesh", "meshes/equipment_handitem_smg_ammo.mesh", "meshes/equipment_handitem_c4_detonator.mesh"}) {
                MeshPath path{name, static_cast<uint32_t>(strlen(name)), static_cast<uint32_t>(strlen(name)) + 1};
                load(nullptr, nullptr, &path, g_shelf + 0xDC + (strstr(name, "smg") ? 38 : strstr(name, "c4") ? 32 : 14));
            }
        }
    };
    serve(14);
    auto find = [&](const char* what, uintptr_t rva) -> void* {
        for (const Hooked& h : g_hooks)
            if (h.what == what && reinterpret_cast<uintptr_t>(h.target) - g_game == rva) return h.detour;
        printf("FAILED: no hook \"%s\" at game+0x%llx\n", what, static_cast<unsigned long long>(rva));
        return nullptr;
    };
    void* g_detour = find("map update", 0x70A770);
    void* draw_detour = find("map drawing", 0x70CD60);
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

    State state(0x1200);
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
                        g_hello_payload[0] == 1 && g_hello_payload[1] == 3 && g_hello_peer == 4242;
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
        Case cases[6] = {{"C-4 Explosive", "Traffic Cone", 0x7A5, "", nullptr},
                         {"Dog Whistle", "Knife", 0x887, "", nullptr},
                         {"[$[action_equipment_use]] Use whistle", "[$[action_equipment_use]] Use knife", 0x888, "", nullptr},
                         {"Uranium Ingot", "Wheat", 0x8A8, "", nullptr},
                         {"Flaregun Ammo", "Beer", 0x74B, "", nullptr},
                         {"[$[action_equipment_use]] Reload flaregun", "[$[action_equipment_use]] Drink", 0x766, "", nullptr}};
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
        Listed listed[6] = {{"C4 Explosive", "Traffic Cone", 0xDCB748, "", nullptr},
                            {"Dog Whistle", "Knife", 0xDCD818, "", nullptr},
                            {"[$[action_equipment_use]] Use whistle", "[$[action_equipment_use]] Use knife", 0xDCD838, "", nullptr},
                            {"[$[action_equipment_use]] Place", "[$[action_equipment_use]] Place", 0xDCB768, "", nullptr},
                            {"Flaregun Ammo", "Beer", 0xDCAA00, "", nullptr},
                            {"[$[action_equipment_use]] Reload flaregun", "[$[action_equipment_use]] Drink", 0xDCAA20, "", nullptr}};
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
            for (int i = 0; i < 6; ++i) {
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
        bool smg = placed;
        if (placed) {
            Case own[2] = {{"SMG Ammo", "Beer", 0x7D7, "", nullptr}, {"[$[action_equipment_use]] Reload", "", 0x7DD, "", nullptr}};
            for (Case& c : own) {
                c.text = reinterpret_cast<GameText*>(image + 0xDDEA10 + static_cast<size_t>(c.id) * 24);
                DWORD old = 0;
                VirtualProtect(c.text, 24, PAGE_WRITECOPY, &old);
                strcpy_s(c.buffer, c.from);
                c.text->key = find_text(c.from);
                smg = smg && c.text->key;
                c.text->data = c.buffer;
                c.text->size = static_cast<uint32_t>(strlen(c.from));
                c.text->room = c.text->size + 1;
            }
            GameCopy* rows[2] = {reinterpret_cast<GameCopy*>(image + 0xDC9F10 + 38 * 200), reinterpret_cast<GameCopy*>(image + 0xDC9F10 + 38 * 200 + 0x20)};
            char kept[2][64];
            for (int i = 0; i < 2; ++i) {
                strcpy_s(kept[i], own[i].from);
                *rows[i] = GameCopy{kept[i], static_cast<uint32_t>(strlen(own[i].from)), 64};
            }
            auto reads = [&](bool ours) {
                return strcmp(own[0].buffer, ours ? "Beer" : "SMG Ammo") == 0 && strcmp(own[1].buffer, own[1].from) == 0 && strcmp(kept[0], ours ? "Beer" : "SMG Ammo") == 0 &&
                       strcmp(kept[1], ours ? "[$[action_equipment_use]] Drink" : own[1].from) == 0 && rows[1]->size == strlen(kept[1]);
            };
            auto pass = [&](int can, int on) {
                serve(can);
                on_roadworks(on);
                Sleep(600);
                hook(blank.data(), nullptr, nullptr, nullptr, nullptr);
            };
            pass(14, 1);
            smg = smg && reads(false) && strcmp(cases[4].buffer, "Beer") == 0;
            pass(38, 1);
            smg = smg && reads(true) && strcmp(cases[4].buffer, "Flaregun Ammo") == 0 && strcmp(cases[5].buffer, cases[5].from) == 0 && strcmp(cases[0].buffer, "Traffic Cone") == 0;
            {
                Case extra[2] = {{"C-4 Detonator", "Breathalyzer", 0x7A6, "", nullptr}, {"[$[action_equipment_use]] Detonate", "[$[action_equipment_use]] Test", 0x7DB, "", nullptr}};
                GameText was[2];
                for (int i = 0; i < 2; ++i) {
                    Case& c = extra[i];
                    c.text = reinterpret_cast<GameText*>(image + 0xDDEA10 + static_cast<size_t>(c.id) * 24);
                    DWORD old = 0;
                    VirtualProtect(c.text, 24, PAGE_WRITECOPY, &old);
                    was[i] = *c.text;
                    strcpy_s(c.buffer, c.from);
                    *c.text = GameText{find_text(c.from), c.buffer, static_cast<uint32_t>(strlen(c.from)), static_cast<uint32_t>(strlen(c.from)) + 1};
                }
                uint8_t* row32 = image + 0xDC9F10 + 32 * 200;
                uint8_t* row14 = image + 0xDC9F10 + 14 * 200;
                DWORD old = 0;
                VirtualProtect(row32, 200, PAGE_WRITECOPY, &old);
                GameCopy before[2] = {*reinterpret_cast<GameCopy*>(row32), *reinterpret_cast<GameCopy*>(row32 + 0x20)};
                char own_name[64] = "C4 Detonator", own_hint[64] = "[$[action_equipment_use]] Detonate";
                *reinterpret_cast<GameCopy*>(row32) = GameCopy{own_name, 12, 13};
                *reinterpret_cast<GameCopy*>(row32 + 0x20) = GameCopy{own_hint, static_cast<uint32_t>(strlen(own_hint)), 64};
                auto most = [&] { int32_t n; memcpy(&n, row14 + 0x40, 4); return n; };
                const int32_t four = 4, before_most = most();
                memcpy(row14 + 0x40, &four, 4);
                int32_t most_was = most();
                auto vanilla = [&] {
                    return strcmp(extra[0].buffer, extra[0].from) == 0 && strcmp(extra[1].buffer, extra[1].from) == 0 && strcmp(own_name, "C4 Detonator") == 0 && strcmp(own_hint, extra[1].from) == 0 &&
                           strcmp(cases[4].buffer, "Flaregun Ammo") == 0 && strcmp(listed[4].buffer, "Flaregun Ammo") == 0 && most() == most_was;
                };
                bool kept_names = vanilla();
                g_has_pack = g_has_meter = true;
                pass(38, 1);
                auto placed_at = [&](const float* want, int flags) {
                    float now_at[7];
                    memcpy(now_at, row14 + 0x54, sizeof(now_at));
                    for (int i = 0; i < 7; ++i)
                        if (std::fabs(now_at[i] - want[i]) > 1e-6f) return false;
                    return row14[0xC4] == flags;
                };
                static const float kCarried[7] = {1.0f, 0.10f, -0.45f, 0.08f, 0.0f, 1.5707964f, 0.0f}, kCanned[7] = {1.0f, 0.0f, 0.015f, 0.3f, 0.0f, -0.3f, 0.1f};
                bool carried = placed_at(kCarried, 2);
                uint8_t* shelf = reinterpret_cast<uint8_t*>(g_shelf);
                auto shape = [&](int side, int id) { return shelf + (side ? 0x7BD0 : 0x1618) + id * 0xA8; };
                for (int side = 0; side < 2; ++side)
                    for (int id : {9, 14}) memset(shape(side, id), id, 0xA8), shape(side, id)[0] = 1;
                std::vector<uint8_t> body(0x5000, 0), bag(0x400, 0);
                uint8_t* bag_at = bag.data();
                memcpy(&body[0x258], &bag_at, sizeof(bag_at));
                auto in_bag = [&](int id) { memcpy(&bag[0x24C], &id, 4); };
                const double up = 0.5, c = std::cos(up), s = std::sin(up);
                const float aim[9] = {1, 0, 0, 0, static_cast<float>(c), static_cast<float>(-s), 0, static_cast<float>(s), static_cast<float>(c)}, joint[3] = {-0.156f, 0.010f, 0.035f};
                memcpy(&body[0x4520], aim, sizeof(aim));
                memcpy(&body[0x45A8 + 48], joint, sizeof(joint));
                auto pose = reinterpret_cast<uintptr_t (*)(void*)>(find("arm pose", 0x53E620));
                auto figure = reinterpret_cast<uintptr_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t)>(find("character drawing", 0x720D00));
                auto model = reinterpret_cast<void** (*)(void*, const uint8_t*)>(find("held model", 0x7200F0));
                auto fist = [&] {
                    g_fist_seen[0] = g_fist_seen[1] = -1;
                    figure(1, reinterpret_cast<uint64_t>(body.data()), 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, reinterpret_cast<uint64_t>(g_shelf));
                    bool back = true;
                    for (int side = 0; side < 2; ++side) back = back && shape(side, 14)[5] == 14 && shape(side, 9)[5] == 9;
                    return back && g_fist_seen[0] == g_fist_seen[1] ? g_fist_seen[0] : -1;
                };
                auto hangs = [&] {
                    HeldItem one{14, 0, 6};
                    void** mesh = model(g_shelf, reinterpret_cast<const uint8_t*>(&one));
                    return mesh != g_shelf + 0xDC + 14 && *mesh == g_mesh_refs[4];
                };
                in_bag(14);
                pose(body.data());
                float hand[3], kick[3];
                memcpy(hand, &body[0x4514], 12);
                memcpy(kick, &body[0x44D0], 12);
                double low = hand[1] * c + hand[2] * s, ahead = -hand[1] * s + hand[2] * c, far_out = std::sqrt(hand[0] * hand[0] + low * low + ahead * ahead);
                bool down = low < -0.40 && hand[0] > 0.08f && hand[0] < 0.11f && ahead > 0.06 && ahead < 0.09 && far_out < 0.4365 && std::fabs(kick[1] - up) < 1e-4 && kick[0] == 0.0f && kick[2] == 0.0f;
                bool closed = fist() == 9 && hangs();
                in_bag(13);
                pose(body.data());
                memcpy(kick, &body[0x44D0], 12);
                bool let_go = kick[1] == 0.0f && fist() == 14;
                in_bag(14);
                bool on = reads(true) && strcmp(cases[4].buffer, "Beer 6 Pack") == 0 && strcmp(cases[5].buffer, "[$[action_equipment_use]] Put down") == 0 && strcmp(listed[4].buffer, "Beer 6 Pack") == 0 &&
                          strcmp(listed[5].buffer, "[$[action_equipment_use]] Put down") == 0 && strcmp(extra[0].buffer, "Breathalyzer") == 0 && strcmp(extra[1].buffer, "[$[action_equipment_use]] Test") == 0 &&
                          strcmp(own_name, "Breathalyzer") == 0 && strcmp(own_hint, "[$[action_equipment_use]] Test") == 0 && most() == 6;
                g_has_pack = false;
                pass(14, 1);
                carried = carried && placed_at(kCanned, 2);
                bool other = strcmp(cases[4].buffer, "Beer") == 0 && strcmp(listed[4].buffer, "Beer") == 0 && strcmp(extra[0].buffer, "Breathalyzer") == 0 && most() == most_was;
                g_has_meter = false;
                pass(38, 1);
                carried = carried && placed_at(kRow14, 6);
                kept_names = kept_names && vanilla();
                g_has_pack = g_has_meter = true;
                pass(38, 1);
                pass(38, 0);
                kept_names = kept_names && vanilla();
                carried = carried && placed_at(kRow14, 6);
                let_go = let_go && fist() == 14 && !hangs();
                printf("beer: the 6 pack hangs straight down beside the leg when looking up: %s (%.2f %.2f %.2f, turned %.2f), the fist closes only while it is drawn: %s, and lets go: %s\n", down ? "yes" : "NO", hand[0], low, ahead, kick[1], closed ? "yes" : "NO", let_go ? "yes" : "NO");
                smg = smg && down && closed && let_go;
                g_has_pack = g_has_meter = false;
                serve(38);
                printf("beer: the 6 pack is carried by its handle in one hand, a can as before, and the item is the game's own again elsewhere: %s\n", carried ? "yes" : "NO");
                smg = smg && carried;
                printf("names: the 6 pack and the breathalyzer read right where the server has them: %s, beside the older beer: %s, and the game's own names stay elsewhere: %s (most in a pack %d)\n", on ? "yes" : "NO", other ? "yes" : "NO", kept_names ? "yes" : "NO", most_was);
                smg = smg && on && other && kept_names;
                for (int i = 0; i < 2; ++i) *extra[i].text = was[i];
                memcpy(row14 + 0x40, &before_most, 4);
                *reinterpret_cast<GameCopy*>(row32) = before[0];
                *reinterpret_cast<GameCopy*>(row32 + 0x20) = before[1];
            }
            pass(0, 1);
            smg = smg && reads(false) && strcmp(cases[4].buffer, "Flaregun Ammo") == 0 && strcmp(cases[0].buffer, "Traffic Cone") == 0;
            pass(38, 1);
            pass(38, 0);
            smg = smg && reads(false) && strcmp(cases[4].buffer, "Flaregun Ammo") == 0;
            static char last[4][64];
            for (int i = 0; i < 2; ++i) {
                strcpy_s(last[i], own[i].from), strcpy_s(last[i + 2], own[i].from);
                own[i].text->data = last[i], rows[i]->data = last[i + 2];
            }
            serve(14);
            on_roadworks(-1);
        }
        printf("names: where SMG ammo is the beer only that item reads Beer and Drink, other ammo keeps Reload, flaregun ammo its own name, and a server without the can changes neither: %s\n", smg ? "yes" : "NO");
        bool ok_names = placed && swapped && back && small_kept && back_again && list_swapped && list_back && list_kept && smg;
        printf("names: on a Roadworks server the game's texts read %s, %s, %s, %s: %s; off it they are the game's own again: %s; a text with too little room is left "
               "alone: %s\n",
               cases[0].to, cases[1].to, cases[3].to, cases[4].to, swapped ? "yes" : "NO", back && back_again ? "yes" : "NO", small_kept ? "yes" : "NO");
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
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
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
            bool beer = alpha(items_now, 1024, 76 + 32, 76 + 21) > 200 && alpha(items_now, 1024, 76 + 3, 76 + 3) < 30 && alpha(items_now, 1024, 76 + 60, 76 + 60) < 30;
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
            int strays = outside(items_before, items_now, {292, 292, 580, 148, 220, 220, 76, 76}) + outside(map_before, map_now, {});
            picture(items_now, 1024, 72, 72, 648, 364, L"icons_items.bmp");
            int painted = same_levels(items) + same_levels(map);
            serve(38);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            for (int i = 0; i < 3; ++i) g_present(window.dc, nullptr);
            std::vector<uint8_t> items_smg = texels(items, 0);
            bool moved = alpha(items_smg, 1024, 508 + 32, 220 + 21) > 200 && alpha(items_smg, 1024, 508 + 3, 220 + 3) < 30 && outside(items_before, items_smg, {292, 292, 580, 148, 220, 220, 508, 220}) == 0;
            g_has_pack = g_has_meter = true;
            serve(38);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            for (int i = 0; i < 3; ++i) g_present(window.dc, nullptr);
            std::vector<uint8_t> items_more = texels(items, 0);
            picture(items_more, 1024, 72, 72, 648, 364, L"icons_more.bmp");
            bool more = alpha(items_more, 1024, 76 + 32, 76 + 14) > 200 && alpha(items_more, 1024, 76 + 32, 76 + 49) < 30 && alpha(items_more, 1024, 508 + 32, 148 + 9) > 200 && alpha(items_more, 1024, 508 + 32, 148 + 39) < 30 &&
                        outside(items_before, items_more, {292, 292, 580, 148, 220, 220, 508, 220, 76, 76, 508, 148}) == 0;
            g_has_pack = g_has_meter = false;
            printf("icons: the 6 pack and the breathalyzer have their own where the server has them: %s\n", more ? "yes" : "NO");
            moved = moved && more;
            serve(14);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            printf("icons: where SMG ammo is the beer its icon is the can and flaregun ammo has its own again: %s\n", moved ? "yes" : "NO");
            beer = beer && moved;
            on_roadworks(0);
            for (int i = 0; i < 3; ++i) g_present(window.dc, nullptr);
            int restored = same_levels(items) + same_levels(map);
            on_roadworks(-1);
            ok_icons = clean == all && knife && cone && wheat && beer && small && strays == 0 && all - painted >= 5 && restored == all && bound == static_cast<GLint>(decoy);
            printf("icons: on a Roadworks server the game's sheets show a knife %s, a cone %s, wheat on a spare tile %s, a beer %s, also in the small sizes %s (%d of %d sizes "
                   "changed), nothing else on the sheets changed (%d pixels), the game's own texture choice is kept %s, and off the server the sheets are "
                   "the game's own again (%d of %d sizes): %s\n",
                   knife ? "yes" : "NO", cone ? "yes" : "NO", wheat ? "yes" : "NO", beer ? "yes" : "NO", small ? "yes" : "NO", all - painted, all, strays,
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
        {
            auto sips = reinterpret_cast<int (*)(int)>(GetProcAddress(dll, "rwc_sips"));
            auto heard = reinterpret_cast<int (*)(void*, int)>(GetProcAddress(dll, "rwc_knife"));
            auto on_roadworks = reinterpret_cast<void (*)(int)>(GetProcAddress(dll, "rwc_on_roadworks"));
            auto slot_detour = reinterpret_cast<void* (*)(void*, void*, uint32_t, const HeldItem*)>(find("inventory slot", 0x62A9D0));
            bool ok_beer = sips && heard && on_roadworks && slot_detour;
            if (ok_beer) {
                auto show = [&](int left, int used) {
                    HeldItem beer{14, 0, left};
                    beer.used = static_cast<uint8_t>(used);
                    slot_detour(nullptr, nullptr, 3, &beer);
                };
                auto about = [&](int want) { return std::abs(sips(-1) - want * 1000 + 300) < 450; };
                auto grab = [&] {
                    glViewport(0, 0, W, H);
                    for (int y = 0; y < 8; ++y)
                        for (int x = 0; x < 8; ++x) {
                            glEnable(GL_SCISSOR_TEST);
                            glScissor(x * W / 8, y * H / 8, W / 8 + 1, H / 8 + 1);
                            glClearColor((x + y) % 2 ? 0.8f : 0.2f, x / 8.0f, y / 8.0f, 1.0f);
                            glClear(GL_COLOR_BUFFER_BIT);
                        }
                    glDisable(GL_SCISSOR_TEST);
                    std::vector<uint8_t> was(size_t(W) * H * 4), now(was.size());
                    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, was.data());
                    hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                    g_present(window.dc, nullptr);
                    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, now.data());
                    int changed = 0;
                    for (int y = 0; y < H / 2; ++y)
                        for (int x = 0; x < W / 2; ++x) {
                            size_t i = (size_t(y) * W + x) * 4;
                            if (std::abs(was[i] - now[i]) + std::abs(was[i + 1] - now[i + 1]) + std::abs(was[i + 2] - now[i + 2]) > 12) ++changed;
                        }
                    return changed * 100 / (W / 2 * (H / 2));
                };
                auto settle = [&] {
                    for (int i = 0; i < 24; ++i) {
                        Sleep(200);
                        grab();
                    }
                };
                while (glGetError() != GL_NO_ERROR) {}
                on_roadworks(1);
                hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                sips(0);
                int sounds = heard(nullptr, 5);
                show(4, 0);
                show(4, 1);
                show(4, 1);
                bool opened = heard(nullptr, 5) == sounds + 1 && heard(nullptr, 6) == 1 && heard(nullptr, 1) == heard(nullptr, 2) && heard(nullptr, 1) > 300;
                bool one = about(1);
                show(4, 0);
                show(4, 1);
                show(3, 1);
                bool still_one = about(1);
                show(3, 0);
                Sleep(1100);
                show(3, 1);
                bool two = about(2);
                bool gulped = heard(nullptr, 5) == sounds + 2 && heard(nullptr, 6) == 2;
                show(0, 0);
                Sleep(1100);
                show(0, 1);
                bool empty = about(2);
                show(2, 0);
                Sleep(2100);
                show(1, 0);
                bool taken = about(3);
                show(4, 0);
                show(8, 0);
                Sleep(250);
                show(4, 0);
                show(3, 0);
                show(5, 0);
                show(4, 0);
                bool piled = about(3);
                printf("beer: picking up a can on top of another counts no sip: %s\n", piled ? "yes" : "NO");
                taken = taken && piled;
                sips(1);
                settle();
                int fine = grab();
                sips(14);
                settle();
                GLint program = -1, texture = -1;
                int drunk = grab();
                glGetIntegerv(0x8B8D, &program);
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
                GLenum gl = glGetError();
                uint8_t closed = state[0x4F8];
                state[0x4F8] = closed ? 0 : 1;
                int on_map = grab();
                state[0x4F8] = closed;
                on_roadworks(0);
                int off = grab(), left = sips(-1);
                sounds = heard(nullptr, 5);
                show(3, 0);
                Sleep(1100);
                show(3, 1);
                bool silent = heard(nullptr, 5) == sounds;
                show(3, 0);
                on_roadworks(-1);
                hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                printf("beer: a fresh bottle plays the opening sound %s, the next sip the gulp %s, off a Roadworks server nothing %s\n", opened ? "yes" : "NO", gulped ? "yes" : "NO", silent ? "yes" : "NO");
                bool counted = opened && gulped && silent && one && still_one && two && empty && taken;
                ok_beer = counted && fine == 0 && drunk > 15 && on_map < drunk / 2 && off == 0 && left == 0 && gl == GL_NO_ERROR && program == 0 && texture == 0;
                printf("beer: a press counts one sip, holding it or pressing again within a second none, an empty bottle none, a round gone without a press one: %s "
                       "(%d%d%d%d%d); the screen after one sip changes %d%%, with three and more %d%%, on the big map %d%%, off a Roadworks server %d%% with the sips "
                       "forgotten (%d); gl error 0x%x, program %d, texture %d: %s\n",
                       counted ? "yes" : "NO", one, still_one, two, empty, taken, fine, drunk, on_map, off, left, gl, program, texture, ok_beer ? "yes" : "NO");
            } else printf("beer: the test could not reach the mod's beer code: NO\n");
            if (!ok_beer) ++failures;
        }
        for (int kBeer : {14, 38}) {
            g_row = kBeer;
            const float* own_row = kBeer == 14 ? kRow14 : kRow38;
            const uint8_t own_flags = kBeer == 14 ? 6 : 2;
            serve(kBeer);
            printf("beer in the hand, item %d\n", kBeer);
            auto arm = reinterpret_cast<uintptr_t (*)(void*)>(find("arm pose", 0x53E620));
            auto sips = reinterpret_cast<int (*)(int)>(GetProcAddress(dll, "rwc_sips"));
            auto on_roadworks = reinterpret_cast<void (*)(int)>(GetProcAddress(dll, "rwc_on_roadworks"));
            auto slot_detour = reinterpret_cast<void* (*)(void*, void*, uint32_t, const HeldItem*)>(find("inventory slot", 0x62A9D0));
            bool ok_hold = arm && sips && on_roadworks && slot_detour && g_drink;
            if (ok_hold) {
                struct Person {
                    std::vector<uint8_t> body = std::vector<uint8_t>(0x5000, 0), bag = std::vector<uint8_t>(0x400, 0);
                    Person(bool own, int item, double x, double y, double z)
                    {
                        uint8_t* b = bag.data();
                        memcpy(&body[0x258], &b, sizeof(b));
                        body[0x2438] = own;
                        double at[3] = {x, y, z};
                        memcpy(&body[0x47A8], at, sizeof(at));
                        int picked = 3;
                        memcpy(&bag[0x240], &picked, 4);
                        hold(item);
                        look(0);
                        stand(false, 0.7);
                    }
                    void hold(int item, int left = 3)
                    {
                        memcpy(&bag[0x24C + 0x1C * 3], &item, 4);
                        memcpy(&bag[0x24C + 0x1C * 3 + 8], &left, 4);
                    }
                    void pick(int slot) { memcpy(&bag[0x240], &slot, 4); }
                    int held() const
                    {
                        int id;
                        memcpy(&id, &bag[0x24C + 0x1C * 3], 4);
                        return id;
                    }
                    float raised() const
                    {
                        float v;
                        memcpy(&v, &body[0x4568 + 0x14], 4);
                        return v;
                    }
                    void look(double pitch)
                    {
                        float m[9] = {1, 0, 0, 0, static_cast<float>(std::cos(pitch)), static_cast<float>(-std::sin(pitch)), 0, static_cast<float>(std::sin(pitch)), static_cast<float>(std::cos(pitch))};
                        memcpy(&body[0x4520], m, sizeof(m));
                    }
                    void stand(bool woman, double turned)
                    {
                        float arm[3] = {woman ? -0.132f : -0.156f, woman ? 0.018f : 0.010f, woman ? 0.045f : 0.035f};
                        double c = std::cos(turned), s = std::sin(turned), chest[12] = {-c, 0, s, 0, 0, 1, 0, 0, -s, 0, -c, 0};
                        memcpy(&body[0x45A8 + 48], arm, sizeof(arm));
                        memcpy(&body[0x4728], chest, sizeof(chest));
                    }
                    void head(bool woman, double pitch, double turned, double* out) const
                    {
                        double right = woman ? 0.132 : 0.156, up = woman ? 0.152 : 0.177, ahead = woman ? 0.027 : 0.017;
                        double x = -right * std::cos(turned) + ahead * std::sin(turned), z = right * std::sin(turned) + ahead * std::cos(turned);
                        out[0] = x;
                        out[1] = up * std::cos(pitch) - z * std::sin(pitch);
                        out[2] = up * std::sin(pitch) + z * std::cos(pitch);
                    }
                    void game_step()
                    {
                        float k[3], r[3];
                        memcpy(k, &body[0x44D0], 12);
                        for (float& f : k) f *= 0.9f;
                        memcpy(&body[0x44D0], k, 12);
                        memcpy(r, row_of_beer() + 0x58, 12);
                        memcpy(&body[0x4514], r, 12);
                    }
                    bool elbow_low(double turned) const
                    {
                        double pole[3], c = std::cos(turned), s = std::sin(turned);
                        memcpy(pole, &body[0x47C0], sizeof(pole));
                        double right = pole[0] - (0.156 * c - 0.035 * s), up = pole[1] - 0.010, ahead = pole[2] - (-0.156 * s - 0.035 * c);
                        return right > 0.15 && right < 0.5 && up < -0.2 && up > -0.6 && ahead > 0.0 && ahead < 0.45;
                    }
                    bool elbow_kept() const
                    {
                        double pole[3];
                        memcpy(pole, &body[0x47C0], sizeof(pole));
                        return pole[0] == 0.25 && pole[1] == -0.43 && pole[2] == 0.24;
                    }
                    double turned_by() const
                    {
                        double most = 0;
                        for (int i = 0; i < 3; ++i) most = std::max(most, static_cast<double>(std::fabs(kick()[i])));
                        return most;
                    }
                    const float* hand() const { return reinterpret_cast<const float*>(&body[0x4514]); }
                    const float* kick() const { return reinterpret_cast<const float*>(&body[0x44D0]); }
                };
                auto turn = [] { return reinterpret_cast<const float*>(row_of_beer() + 0x64); };
                auto number = [](size_t at) { float f; memcpy(&f, row_of_beer() + at, 4); return f; };
                auto pass = [&] { hook(state.data(), nullptr, nullptr, nullptr, nullptr); };
                on_roadworks(0);
                pass();
                bool left_alone = memcmp(row_of_beer() + 0x54, own_row, sizeof(kRow14)) == 0 && row_of_beer()[0xC4] == own_flags;
                on_roadworks(1);
                pass();
                auto most_smg = [] { int n; memcpy(&n, reinterpret_cast<uint8_t*>(g_game + 0xDC9F10 + 38 * 200) + 0x40, 4); return n; };
                bool counts = most_smg() == (kBeer == 38 ? 4 : 40);
                bool one_hand = number(0x54) == 1.0f && number(0x58) == 0.0f && number(0x94) == 0.0f && row_of_beer()[0xC4] == 2 && std::fabs(number(0x68) + (kBeer == 14 ? 0.3f : 0.5f)) < 1e-6;

                Person me(true, kBeer, px, 71.5, pz), friend_near(false, kBeer, px + 3, 71.5, pz), friend_far(false, kBeer, px + 4.3, 71.5, pz), gunman(false, 13, px + 3.1, 71.5, pz);
                Person* all[] = {&me, &friend_near, &friend_far, &gunman};
                auto run = [&](int ms, double* most, double* slowest) {
                    ULONGLONG until = GetTickCount64() + ms;
                    double was = me.turned_by();
                    do {
                        for (int i = 0; i < 4; ++i) {
                            all[i]->game_step();
                            arm(all[i]->body.data());
                            if (most) most[i] = std::max(most[i], all[i]->turned_by());
                        }
                        if (slowest) *slowest = std::max(*slowest, std::fabs(me.turned_by() - was));
                        was = me.turned_by();
                        Sleep(15);
                    } while (GetTickCount64() < until);
                };
                auto press = [&](int left, int used) {
                    HeldItem beer{kBeer, 0, left};
                    beer.used = static_cast<uint8_t>(used);
                    slot_detour(nullptr, nullptr, 3, &beer);
                };
                auto load = reinterpret_cast<uintptr_t (*)(void*, void*, const MeshPath*, void**)>(find("model loader", 0x270C50));
                auto held = reinterpret_cast<void** (*)(void*, const uint8_t*)>(find("held model", 0x7200F0));
                bool pops = load && held;
                if (pops) {
                    const char* shut = kBeer == 14 ? "meshes/equipment_handitem_flaregun_ammo.mesh" : "meshes/equipment_handitem_smg_ammo.mesh";
                    const char other[] = "meshes/equipment_handitem_flare.mesh";
                    void** place = g_shelf + 0xDC + kBeer;
                    auto shown = [&](int id, int left) {
                        HeldItem item{id, 0, left};
                        void** mesh = held(g_shelf, reinterpret_cast<const uint8_t*>(&item));
                        return mesh == g_shelf + 0xDC + id ? 0 : *mesh == g_mesh_refs[1] ? 1 : -1;
                    };
                    auto load_can = [&] {
                        MeshPath path{shut, static_cast<uint32_t>(strlen(shut)), static_cast<uint32_t>(strlen(shut)) + 1};
                        return load(nullptr, nullptr, &path, place) == 5 && *place == g_mesh_refs[kBeer == 14 ? 0 : 2];
                    };
                    MeshPath flare{other, sizeof(other) - 1, sizeof(other)};
                    void* unused = nullptr;
                    g_loads = 0;
                    pops = load(nullptr, nullptr, &flare, &unused) == 5 && g_loads == 1 && load_can() && g_loads == (kBeer == 14 ? 4 : 3);
                    pops = pops && shown(kBeer, 4) == 0 && shown(kBeer, 3) == 1 && shown(kBeer, 1) == 1 && shown(kBeer, 0) == 1 && shown(13, 3) == 0 && shown(kBeer == 14 ? 38 : 14, 3) == 0;
                    g_has_open = false;
                    pops = pops && load_can() && shown(kBeer, 2) == 0;
                    g_has_open = true;
                    pops = pops && load_can() && shown(kBeer, 2) == 1;
                    on_roadworks(0);
                    pass();
                    pops = pops && shown(kBeer, 2) == 0;
                    on_roadworks(1);
                    pass();
                }
                printf("beer in the hand: a full can is shut and one somebody drank from is open, other items and other servers are left alone, a server without the open can keeps it shut: %s\n", pops ? "yes" : "NO");
                press(0, 0);
                sips(0);
                double still[4] = {}, mine[4] = {}, theirs[4] = {}, fresh[4] = {}, jump = 0, off = 0;
                double before[4] = {};
                run(100, before, nullptr);
                run(2000, nullptr, nullptr);
                run(100, still, nullptr);
                printf("beer in the hand: arms still coming down from the round before %.2f %.2f, then %.2f %.2f\n", before[0], before[1], still[0], still[1]);
                press(3, 0);
                press(3, 1);
                run(600, mine, &jump);
                bool elbow = me.elbow_low(0.7), others = friend_near.elbow_kept();
                auto spine = reinterpret_cast<uintptr_t (*)(void*, float*, float*, float*, uint8_t)>(find("head turn", 0x53A6A0));
                auto leaned = [&](Person& who) {
                    float m[3][9];
                    if (!spine || spine(who.body.data(), m[0], m[1], m[2], 0) != 11 || m[0][4] != 1.0f || m[1][4] != 1.0f) return -99.0;
                    float plain[9];
                    head_of(who.body.data(), plain);
                    double same = 0, over = 0;
                    for (int i = 0; i < 3; ++i) same += m[2][3 + i] * plain[3 + i], over += m[2][3 + i] * plain[6 + i];
                    return std::atan2(over, same) * 57.29578;
                };
                double mine_back = leaned(me), others_back = leaned(friend_near);
                for (int k = 0; k < 24; ++k) {
                    double pitch = k % 3 * 0.9 - 0.9, turned = k / 3 % 4 * 0.35;
                    bool woman = k >= 12;
                    me.look(pitch);
                    me.stand(woman, turned);
                    g_head_up = k % 2 ? -pitch * 0.5 : 0.0;
                    me.game_step();
                    arm(me.body.data());
                    me.game_step();
                    arm(me.body.data());
                    double rim[3];
                    rim_place(me.hand(), turn(), me.kick(), woman && kBeer == 14 ? -0.052 : -0.047, rim);
                    double head[3];
                    me.head(woman, pitch, turned, head);
                    double back = g_head_up + std::max(0.0, -0.1745 - pitch - g_head_up) * 0.85 + 0.3142 * std::clamp((1.0472 - pitch - g_head_up) / 0.6981, 0.0, 1.0), far_out = woman ? 0.099 : 0.106;
                    double lip_up = head[1] - 0.030 * std::cos(back) + far_out * std::sin(back), lip_out = head[2] + far_out * std::cos(back) + 0.030 * std::sin(back);
                    off = std::max(off, std::fabs(std::hypot(rim[0] - head[0], rim[1] - lip_up, rim[2] - lip_out) - 0.0278));
                }
                g_head_up = 0;
                me.look(0);
                me.stand(false, 0.7);
                for (int i = 0; i < 2; ++i) {
                    me.game_step();
                    arm(me.body.data());
                }
                press(3, 0);
                run(1700, nullptr, &jump);
                bool elbows = g_solver && elbow && others && me.elbow_kept();
                bool heads = std::fabs(mine_back - 18.0) < 0.5 && others_back == 0.0 && leaned(me) == 0.0;
                bool back = me.turned_by() == 0.0 && std::fabs(me.hand()[2] - 0.3f) < 1e-6 && std::fabs(me.hand()[0]) < 1e-6;
                {
                    std::vector<uint8_t> lens(0x400, 0);
                    static const double eye[3] = {0.02, 0.27, 0.06};
                    static bool right_call = true;
                    float closest = 0.1f, farthest = 1024.0f;
                    auto see = +[](void* who, double* out, uint8_t moves, uint8_t smooth) {
                        right_call = right_call && who && moves == 1 && smooth == 1;
                        memcpy(out, eye, sizeof(eye));
                        return out;
                    };
                    auto use_eye = reinterpret_cast<int (*)(void*)>(GetProcAddress(dll, "rwc_eye"));
                    bool known = use_eye && use_eye(reinterpret_cast<void*>(see));
                    me.body[0x44B4] = 1;
                    memcpy(&lens[0x26C], &closest, 4);
                    memcpy(&lens[0x270], &farthest, 4);
                    auto closeness = [&] { float f; memcpy(&f, &lens[0x26C], 4); return f; };
                    auto sip_seen_from = [&](double behind, double* rim, float* close) {
                        double place[3] = {eye[0], eye[1], eye[2] - behind};
                        memcpy(&lens[0x68], place, sizeof(place));
                        press(3, 0);
                        press(3, 1);
                        ULONGLONG until = GetTickCount64() + 700;
                        do {
                            me.game_step();
                            arm(me.body.data());
                            hook(state.data(), nullptr, nullptr, nullptr, lens.data());
                            Sleep(15);
                        } while (GetTickCount64() < until);
                        rim_place(me.hand(), turn(), me.kick(), -0.047, rim);
                        *close = closeness();
                        press(3, 0);
                        until = GetTickCount64() + 1900;
                        do {
                            me.game_step();
                            arm(me.body.data());
                            hook(state.data(), nullptr, nullptr, nullptr, lens.data());
                            Sleep(15);
                        } while (GetTickCount64() < until);
                    };
                    double first[3], third[3];
                    float near_first = 0, near_third = 0;
                    sip_seen_from(0.05, first, &near_first);
                    float after_first = closeness();
                    sip_seen_from(3.0, third, &near_third);
                    double cs = std::cos(0.7), sn = std::sin(0.7), joint[3] = {0.156 * cs - 0.035 * sn, 0.010, -0.156 * sn - 0.035 * cs};
                    double ahead = first[2] + joint[2] - eye[2], under = first[1] + joint[1] - eye[1], apart = std::hypot(first[0] - third[0], first[1] - third[1], first[2] - third[2]);
                    bool good = known && right_call && near_first == 0.03f && after_first == 0.1f && near_third == 0.1f && apart > 0.02 && std::fabs(ahead) < 0.08 && under < -0.03 && under > -0.12;
                    printf("beer in the hand: in first person the can is drunk before the eyes (%.0f mm under, %.0f mm ahead) and the camera sees from %.0f mm, from %.0f mm after it and in third person: %s\n", -under * 1000, ahead * 1000,
                           near_first * 1000, after_first * 1000, good ? "yes" : "NO");
                    me.look(1.0);
                    double up_place[3] = {eye[0], eye[1], eye[2]};
                    memcpy(&lens[0x68], up_place, sizeof(up_place));
                    float lowered[2] = {}, close_up[2] = {};
                    for (int k = 0; k < 2; ++k) {
                        for (int i = 0; i < 20; ++i) {
                            me.game_step();
                            arm(me.body.data());
                            hook(state.data(), nullptr, nullptr, nullptr, lens.data());
                            Sleep(15);
                        }
                        lowered[k] = me.hand()[1];
                        close_up[k] = closeness();
                        up_place[2] -= 3.0;
                        memcpy(&lens[0x68], up_place, sizeof(up_place));
                    }
                    me.look(0);
                    bool rests = std::fabs(lowered[0] - lowered[1] + 0.10f) < 0.001f && close_up[0] == 0.03f && close_up[1] == 0.1f;
                    printf("beer in the hand: held still and looking up in first person the can is lower by %.0f mm, not in third person: %s\n", (lowered[1] - lowered[0]) * 1000, rests ? "yes" : "NO");
                    elbows = elbows && good && rests;
                    pass();
                    run(200, nullptr, nullptr);
                }
                std::vector<uint8_t> p(14, 0);
                float v[3] = {static_cast<float>(px + 3.2), 71.0f, static_cast<float>(pz)};
                p[0] = 1;
                memcpy(&p[2], v, sizeof(v));
                deliver(g_drink, "roadworks_core.drink", p);
                run(500, theirs, nullptr);
                friend_near.hold(0);
                friend_near.game_step();
                arm(friend_near.body.data());
                bool dropped = friend_near.turned_by() == 0.0;
                auto figure = reinterpret_cast<uintptr_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t)>(find("character drawing", 0x720D00));
                auto in_hand = [&](Person& who) {
                    g_drawn_id = -1;
                    bool whole = figure && figure(1, reinterpret_cast<uint64_t>(who.body.data()), 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 1500000000077ull) == 1500000000077ull;
                    return whole ? g_drawn_id : -2;
                };
                auto sip_to = [&](Person& who, int left_before, int left_after) {
                    who.hold(kBeer, left_before);
                    run(50, nullptr, nullptr);
                    press(0, 0);
                    sips(0);
                    press(left_before, 0);
                    press(left_before, 1);
                    who.hold(left_after ? kBeer : 0, left_after);
                };
                double last_most[3] = {}, last_gone[3] = {};
                sips(0);
                sip_to(me, 1, 0);
                run(700, last_most, nullptr);
                bool last_kept = last_most[0] > 0.9 && me.held() == 0 && in_hand(me) == kBeer && g_drawn_left == 0 && me.held() == 0 && me.raised() == 1.0f && leaned(me) > 10.0;
                run(1700, nullptr, nullptr);
                bool last_ends = in_hand(me) == 0 && me.turned_by() == 0.0 && leaned(me) == 0.0;
                me.hold(kBeer, 2);
                run(50, nullptr, nullptr);
                me.hold(0, 0);
                run(50, last_gone, nullptr);
                bool last_drop = in_hand(me) == 0 && last_gone[0] == 0.0;
                sips(0);
                sip_to(me, 2, 1);
                run(600, nullptr, nullptr);
                me.hold(0, 0);
                run(30, nullptr, nullptr);
                last_drop = last_drop && in_hand(me) == 0 && me.turned_by() == 0.0;
                sips(0);
                sip_to(me, 1, 0);
                run(400, nullptr, nullptr);
                last_drop = last_drop && in_hand(me) == kBeer;
                me.pick(4);
                run(30, nullptr, nullptr);
                last_drop = last_drop && in_hand(me) == 0 && me.turned_by() == 0.0;
                me.pick(3);
                run(30, nullptr, nullptr);
                last_drop = last_drop && in_hand(me) == 0;
                auto near_case = [&](int before, int after, bool gone_first) {
                    friend_near.hold(0, 0);
                    run(30, nullptr, nullptr);
                    friend_near.hold(kBeer, before);
                    run(50, nullptr, nullptr);
                    if (gone_first) friend_near.hold(after ? kBeer : 0, after), run(80, nullptr, nullptr);
                    p[1] = 0;
                    deliver(g_drink, "roadworks_core.drink", p);
                    if (!gone_first) friend_near.hold(after ? kBeer : 0, after);
                    run(700, nullptr, nullptr);
                    int shown = in_hand(friend_near);
                    if (after) friend_near.hold(0, 0), run(30, nullptr, nullptr), shown = in_hand(friend_near);
                    return shown;
                };
                bool last_near = near_case(1, 0, true) == kBeer && near_case(1, 0, false) == kBeer && near_case(2, 1, true) == 0 && near_case(2, 1, false) == 0;
                printf("beer in the hand: the can stays up to the end of the last sip %s, is gone after it %s, a dropped can or another slot shows none %s, the same for somebody else %s\n", last_kept ? "yes" : "NO", last_ends ? "yes" : "NO",
                       last_drop ? "yes" : "NO", last_near ? "yes" : "NO");
                me.hold(kBeer, 4);
                run(50, nullptr, nullptr);
                sips(0);
                press(4, 0);
                press(4, 1);
                run(450, fresh, nullptr);
                bool waits = fresh[0] == 0.0;
                run(800, fresh, nullptr);
                press(4, 0);
                on_roadworks(0);
                pass();
                bool put_back = memcmp(row_of_beer() + 0x54, own_row, sizeof(kRow14)) == 0 && row_of_beer()[0xC4] == own_flags && std::fabs(number(0x94) + (kBeer == 14 ? 0.23f : 0.0f)) < 1e-6;
                counts = counts && most_smg() == 40;
                int calls = g_posed;
                bool passes = arm(me.body.data()) == 9 && g_posed == calls + 1;
                on_roadworks(-1);
                pass();
                double lifted = 0.9;
                bool only_me = still[0] == 0 && mine[0] > lifted && mine[1] == 0 && mine[2] == 0 && mine[3] == 0;
                bool only_near = theirs[0] == 0 && theirs[1] > lifted && theirs[2] == 0 && theirs[3] == 0;
                bool opens = waits && fresh[0] > lifted;
                ok_hold = pops && last_kept && last_ends && last_drop && last_near && elbows && heads && counts && left_alone && one_hand && only_me && off < 0.004 && jump < 0.25 && back && only_near && dropped && opens && put_back && passes;
                printf("beer in the hand: the elbow stays low while drinking %s, the head leans back %.0f degrees and only the drinker's %s\n", elbows ? "yes" : "NO", mine_back, heads ? "yes" : "NO");
                printf("beer in the hand: the count is out of 4 on a Roadworks server and the game's own 40 elsewhere %s\n", counts ? "yes" : "NO");
                printf("beer in the hand: both hands off a Roadworks server %s, one on it %s, both again afterwards %s; a sip lifts only the own can %s, its rim %.0f mm from the "
                       "place before the mouth at worst, on both bodies, looking ahead, up and down and with the chest turned, biggest step %.2f rad, back in place after %s; somebody else's sip lifts only theirs %s, gone when "
                       "the can is put away %s; a fresh can waits for the opening %s: %s\n",
                       left_alone ? "yes" : "NO", one_hand ? "yes" : "NO", put_back ? "yes" : "NO", only_me ? "yes" : "NO", off * 1000, jump, back ? "yes" : "NO",
                       only_near ? "yes" : "NO", dropped ? "yes" : "NO", opens ? "yes" : "NO", ok_hold && passes ? "yes" : "NO");
            } else printf("beer in the hand: the test could not reach the mod's code: NO\n");
            if (!ok_hold) ++failures;
        }
        g_row = 14;
        serve(14);
        {
            if (!effects()) ++failures;
            auto tipsy = reinterpret_cast<void (*)(void*, void*, void*, double, int)>(GetProcAddress(dll, "rwc_tipsy"));
            auto type = reinterpret_cast<const void* (*)(const char*)>(GetProcAddress(dll, "rwc_type"));
            auto heard = reinterpret_cast<int (*)(void*, int)>(GetProcAddress(dll, "rwc_knife"));
            void (*mix)(void*, void*, const void*, uint32_t) = nullptr;
            uintptr_t (*send)(void*, void*, void*) = nullptr;
            for (const Hooked& h : g_hooks) {
                if (h.what == "sound mix") mix = reinterpret_cast<decltype(mix)>(h.detour);
                if (h.what == "player input") send = reinterpret_cast<decltype(send)>(h.detour);
                if (h.what == "player input event") g_push_detour = reinterpret_cast<decltype(g_push_detour)>(h.detour);
            }
            bool ok_drunk = tipsy && type && heard && mix && send && g_push_detour && g_drink;
            if (ok_drunk) {
                const void* game_type = type(".?AUc_game_state_simulation@@");
                g_keys_type = type(".?AUc_client_to_server_request_set_input_buttons@@");
                g_stick_type = type(".?AUc_client_to_server_request_set_input_move@@");
                ok_drunk = game_type && g_keys_type && g_stick_type;
                uint8_t* sim = state.game.data();
                std::vector<uint8_t> self(kInputPlace + 16, 0), device(0x400, 0);
                memcpy(self.data() + kInputPlace, &sim, sizeof(sim));
                memcpy(sim, &game_type, sizeof(game_type));
                sim[0x1A20] = 4;
                float ahead = 1.0f;
                memcpy(sim + 0x1A54, &ahead, 4);

                tipsy(reinterpret_cast<void*>(&mix_stub), reinterpret_cast<void*>(&send_stub), reinterpret_cast<void*>(&push_stub), 0, 0);
                g_sent = Sent{};
                bool quiet = send(self.data(), nullptr, nullptr) == 5 && g_sent.keys == 0 && g_sent.stick == 0;
                tipsy(nullptr, nullptr, nullptr, 1.0, 1);
                sim[0x1A61] = sim[0x1A63] = 1;
                send(self.data(), nullptr, nullptr);
                bool slipped = g_sent.keys >= 1 && g_sent.stick >= 1;
                tipsy(nullptr, nullptr, nullptr, 1.0, 0);
                int changes = 0;
                uint64_t last = 4;
                for (int i = 0; i < 500 && changes < 2; ++i) {
                    Sleep(10);
                    send(self.data(), nullptr, nullptr);
                    if (g_sent.held != last) ++changes, last = g_sent.held;
                }
                bool real = sim[0x1A20] == 4 && memcmp(sim + 0x1A54, &ahead, 4) == 0;
                tipsy(nullptr, nullptr, nullptr, 0, 1);
                send(self.data(), nullptr, nullptr);
                bool back = g_sent.held == 4 && g_sent.x == 0.0f && g_sent.y == 1.0f;
                printf("drunk keys: sober sends nothing extra %s, a slip reaches the sent keys %s, the real keys stay as they are %s, sober again sends them as they are %s\n",
                       quiet ? "yes" : "NO", slipped && changes == 2 ? "yes" : "NO", real ? "yes" : "NO", back ? "yes" : "NO");

                uint32_t rate = 44100, format = 5, channels = 2;
                memcpy(device.data() + 0xC, &rate, 4);
                memcpy(device.data() + 0x334, &format, 4);
                memcpy(device.data() + 0x338, &channels, 4);
                std::vector<float> out(44100 * 2 * 2);
                auto run = [&] { for (size_t i = 0; i < out.size() / 2; i += 441) mix(device.data(), &out[i * 2], nullptr, 441); return loud(out, out.size() / 2, out.size()); };
                double clear = run();
                tipsy(nullptr, nullptr, nullptr, 1.0, 0);
                double muffled = run();
                format = 2;
                memcpy(device.data() + 0x334, &format, 4);
                double unknown = run();
                tipsy(nullptr, nullptr, nullptr, 0, 0);
                bool mixed = clear > 0.35 && muffled < 0.05 && unknown > 0.35;
                printf("drunk mix: a 5000 Hz tone is %.3f sober and %.3f drunk, an unknown sound form is left alone (%.3f): %s\n", clear, muffled, unknown, mixed ? "yes" : "NO");

                auto view = [&](size_t at) { float v; memcpy(&v, sim + at, 4); return v; };
                uint8_t closed = state[0x4F8];
                auto swing = [&](double level, uint8_t map) {
                    float zero = 0;
                    memcpy(sim + 0xF98, &zero, 4);
                    memcpy(sim + 0xF9C, &zero, 4);
                    state[0x4F8] = map;
                    tipsy(nullptr, nullptr, nullptr, level, 0);
                    float most = 0;
                    for (int i = 0; i < 60; ++i) Sleep(16), hook(state.data(), nullptr, nullptr, nullptr, nullptr), most = std::max(most, std::fabs(view(0xF98)) + std::fabs(view(0xF9C)));
                    return most;
                };
                float drunk_view = swing(1, 1), sober_view = swing(0, 1), map_view = swing(1, 0);
                state[0x4F8] = closed;
                tipsy(nullptr, nullptr, nullptr, 0, 0);
                bool looked = drunk_view > 0.05f && drunk_view < 1.2f && sober_view == 0 && map_view == 0;
                printf("drunk view: drifts %.3f in a second, sober %.3f, with the big map open %.3f: %s\n", drunk_view, sober_view, map_view, looked ? "yes" : "NO");

                auto sip_at = [&](double x, double z, uint8_t fresh) {
                    std::vector<uint8_t> p(14);
                    float v[3] = {static_cast<float>(x), 71.2f, static_cast<float>(z)};
                    p[0] = 1, p[1] = fresh;
                    memcpy(p.data() + 2, v, sizeof(v));
                    deliver(g_drink, "roadworks_core.drink", p);
                };
                set_matrix(px, 71.8, pz, 0.0);
                hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                int before = heard(nullptr, 5);
                sip_at(px + 4, pz, 0);
                bool near_by = heard(nullptr, 5) == before + 1 && heard(nullptr, 6) == 2 && heard(nullptr, 2) > heard(nullptr, 1);
                sip_at(px + 4, pz, 1);
                near_by = near_by && heard(nullptr, 5) == before + 2 && heard(nullptr, 6) == 1;
                sip_at(px + 30, pz, 0);
                bool far_off = heard(nullptr, 5) == before + 2;
                printf("drink nearby: heard 4 m to the right, louder on that side, opening and sip apart %s, not at 30 m %s\n", near_by ? "yes" : "NO", far_off ? "yes" : "NO");
                memset(sim, 0, 8);
                ok_drunk = ok_drunk && quiet && slipped && changes == 2 && real && back && mixed && looked && near_by && far_off;
            } else printf("drunk: the test could not reach the mod's code: NO\n");
            if (!ok_drunk) ++failures;
        }
        {
            auto knife = reinterpret_cast<int (*)(void*, int)>(GetProcAddress(dll, "rwc_knife"));
            auto types = reinterpret_cast<void (*)(const void**, const void**)>(GetProcAddress(dll, "rwc_knife_types"));
            using EventsFn = uintptr_t (*)(void*, void*, void*, void*, void*, void*);
            EventsFn events = nullptr;
            for (const Hooked& h : g_hooks)
                if (h.what == "server events") events = reinterpret_cast<EventsFn>(h.detour);
            bool ok_knife = knife && types && events && g_stab;
            if (ok_knife) {
                const void *simulation_type = nullptr, *scene_type = nullptr;
                types(&simulation_type, &scene_type);
                size_t holder = static_cast<size_t>(knife(nullptr, 0)), inner = static_cast<size_t>(knife(nullptr, 4));
                knife(reinterpret_cast<void*>(&blood_stub), 0);
                std::vector<uint8_t> game_state(holder + 64, 0), simulation(0x100, 0), scene(0x100, 0);
                int options = 0;
                memcpy(simulation.data(), &simulation_type, sizeof(void*));
                memcpy(scene.data(), &scene_type, sizeof(void*));
                void* at = simulation.data();
                memcpy(game_state.data() + holder, &at, sizeof(at));
                at = scene.data();
                memcpy(simulation.data() + inner, &at, sizeof(at));
                auto stab = [&](double x, double y, double z, float damage, size_t size) {
                    std::vector<uint8_t> p(size, 0);
                    float v[7] = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), 1.0f, 0.0f, 0.0f, damage};
                    p[0] = 1;
                    memcpy(&p[1], v, std::min(sizeof(v), size - 1));
                    deliver(g_stab, "roadworks_core.stab", p);
                };
                set_matrix(px, 71.8, pz, 90.0);
                hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                int before = knife(nullptr, 5);
                stab(px, 71.2, pz - 3, 35.0f, 29);
                int heard = knife(nullptr, 5) - before, left = knife(nullptr, 1), right = knife(nullptr, 2);
                bool waits = g_sprayed.calls == 0;
                uintptr_t passed = events(game_state.data(), nullptr, nullptr, nullptr, nullptr, &options);
                bool sprayed = g_sprayed.calls == 1 && g_sprayed.holder == simulation.data() + inner && g_sprayed.options == &options && g_sprayed.damage == 50.0f &&
                               g_sprayed.scale == 1.0f && g_sprayed.skip == 0 && g_sprayed.wet == 0 && std::fabs(g_sprayed.place[0] - px) < 0.01 &&
                               std::fabs(g_sprayed.place[1] - 71.2) < 0.01 && std::fabs(g_sprayed.place[2] - (pz - 3)) < 0.01 && g_sprayed.way[0] == 1.0f;
                events(game_state.data(), nullptr, nullptr, nullptr, nullptr, &options);
                bool once = g_sprayed.calls == 1 && passed == 7 && g_events_calls == 2;
                auto drain = [&] {
                    for (int i = 0; i < 12; ++i) {
                        Sleep(40);
                        events(game_state.data(), nullptr, nullptr, nullptr, nullptr, &options);
                    }
                };
                drain();
                int spurts = g_sprayed.calls;
                once = once && spurts == 5;
                stab(px - 300, 71.2, pz, 35.0f, 29);
                bool quiet = knife(nullptr, 5) - before == heard;
                events(game_state.data(), nullptr, nullptr, nullptr, nullptr, &options);
                drain();
                bool far_blood = g_sprayed.calls == 2 * spurts;
                stab(px + 3, 71.2, pz, 35.0f, 28);
                stab(px + 3, 71.2, pz, std::numeric_limits<float>::quiet_NaN(), 29);
                events(game_state.data(), nullptr, nullptr, nullptr, nullptr, &options);
                bool bad = g_sprayed.calls == 2 * spurts && knife(nullptr, 5) - before == heard;
                stab(px + 3, 71.2, pz, 35.0f, 29);
                int ahead_left = knife(nullptr, 1), ahead_right = knife(nullptr, 2);
                Sleep(2200);
                events(game_state.data(), nullptr, nullptr, nullptr, nullptr, &options);
                bool stale = g_sprayed.calls == 2 * spurts;
                memcpy(simulation.data(), &scene_type, sizeof(void*));
                stab(px + 3, 71.2, pz, 35.0f, 29);
                events(game_state.data(), nullptr, nullptr, nullptr, nullptr, &options);
                bool other = g_sprayed.calls == 2 * spurts;
                bool sound = heard == 1 && right > left && left > 0 && quiet && ahead_left == ahead_right && ahead_left > 0;
                ok_knife = sound && waits && sprayed && once && far_blood && bad && stale && other;
                printf("knife: the stab sound from the mod's files is played once for a hit 3 m to the right, left %d right %d of 1000, the same in both ears "
                       "for a hit straight ahead (%d, %d), and not for a hit 300 m away: %s; a hit's blood waits for the game's event code and is sprayed "
                       "%d times there with the game's scene and options: %s; a second hit is sprayed too: %s; a bad message does nothing: %s; a hit 2 s old "
                       "shows no blood: %s; an unknown scene is left alone: %s\n",
                       left, right, ahead_left, ahead_right, sound ? "yes" : "NO", spurts, waits && sprayed && once ? "yes" : "NO", far_blood ? "yes" : "NO",
                       bad ? "yes" : "NO", stale ? "yes" : "NO", other ? "yes" : "NO");
            } else {
                printf("knife: the test could not reach the mod's knife code\n");
            }
            if (!ok_knife) ++failures;
        }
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

        if (routes) routes(1);
        std::vector<uint8_t> leg(21, 0);
        float lf[4] = {static_cast<float>(px + 40), static_cast<float>(pz), jx, jz};
        leg[0] = 1;
        memcpy(&leg[1], lf, sizeof(lf));
        leg[17] = 0, leg[18] = 255, leg[19] = 0;
        Box before_party = spot(0, 255, 0);
        deliver(g_party, "roadworks_core.party_routes", leg);
        Box member;
        for (int i = 0; i < 40 && member.n < 200; ++i) {
            Sleep(100);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            member = spot(0, 255, 0);
        }
        leg[17] = 9;
        leg.push_back(0);
        deliver(g_party, "roadworks_core.party_routes", leg);
        leg.pop_back();
        Sleep(400);
        hook(state.data(), nullptr, nullptr, nullptr, nullptr);
        Box party_kept = spot(0, 255, 0);
        deliver(g_party, "roadworks_core.party_routes", std::vector<uint8_t>(1, 0));
        Box left_party = member;
        for (int i = 0; i < 30 && left_party.n > 0; ++i) {
            Sleep(100);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            left_party = spot(0, 255, 0);
        }
        if (routes) routes(0);
        bool ok_party = g_party && before_party.n == 0 && member.n >= 30 && party_kept.n == member.n && left_party.n == 0;
        printf("party: a member's way to where they are going is drawn from the member, %d px (none before: %s), a bad message keeps it (%d px), and it goes "
               "when the list is empty: %s\n",
               member.n, before_party.n == 0 ? "yes" : "NO", party_kept.n, ok_party ? "yes" : "NO");
        if (!ok_party) ++failures;
        auto goal = [&](double fx, double fz, double tx, double tz) {
            std::vector<uint8_t> one(21, 0);
            float v[4] = {static_cast<float>(fx), static_cast<float>(fz), static_cast<float>(tx), static_cast<float>(tz)};
            one[0] = 1;
            memcpy(&one[1], v, sizeof(v));
            one[17] = 0, one[18] = 255, one[19] = 0;
            deliver(g_party, "roadworks_core.party_routes", one);
            Box seen;
            for (int i = 0; i < 10; ++i) {
                Sleep(60);
                hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                seen = spot(0, 255, 0);
            }
            return seen;
        };
        Box near_goal = goal(px + 60, pz + 10, px + 60, pz);
        Box far_goal = goal(px + 2000, pz + 10, px + 2000, pz);
        deliver(g_party, "roadworks_core.party_routes", std::vector<uint8_t>(1, 0));
        Box no_goal;
        for (int i = 0; i < 10; ++i) {
            Sleep(60);
            hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            no_goal = spot(0, 255, 0);
        }
        bool ok_goal = near_goal.n > far_goal.n && far_goal.n > 10 && near_goal.min_x > self.cx + 10 && far_goal.min_x > self.cx + 30 && no_goal.n == 0;
        printf("party: where a member is going has a dot on the minimap and the ring lit that way: %d px near, %d px of ring alone for one 2 km off, x %d to %d and "
               "%d to %d (you are at %.0f), %d once the list is empty: %s\n",
               near_goal.n, far_goal.n, near_goal.min_x, near_goal.max_x, far_goal.min_x, far_goal.max_x, self.cx * 1.0, no_goal.n, ok_goal ? "yes" : "NO");
        if (!ok_goal) ++failures;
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
            {
                deliver(g_waypoints, "roadworks_core.waypoints", clear);
                view[0] = 1 / half_w, view[12] = -px / half_w;
                memcpy(state.data() + 0x7A0, view, sizeof(view));
                auto settle = [&](bool open) {
                    state[0x4F8] = 1;
                    for (int i = 0; i < 8; ++i) Sleep(100), hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                    state[0x4F8] = open ? 0 : 1;
                    hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                };
                settle(true);
                Box unset = spot(90, 90, 90);
                double pin[3] = {px + 420, 5.0, pz + 160};
                memcpy(state.data() + 0xAE8, pin, sizeof(pin));
                state[0x5D4] = 1;
                settle(true);
                Box grey = spot(90, 90, 90);
                int on_pin = 0;
                auto under = [&](size_t which, bool chat) {
                    glViewport(0, 0, W, H);
                    glClearColor(0.35f, 0.5f, 0.7f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    reinterpret_cast<void (*)(void*, void*, void*, void*, uintptr_t, void*)>(draw_detour)(state.data(), nullptr, state.data() + which, nullptr, 0, nullptr);
                    if (chat) {
                        glEnable(GL_SCISSOR_TEST);
                        glScissor(grey.min_x, grey.min_y, (grey.max_x - grey.min_x) / 2, grey.max_y - grey.min_y + 1);
                        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
                        glClear(GL_COLOR_BUFFER_BIT);
                        glDisable(GL_SCISSOR_TEST);
                    }
                    std::vector<uint8_t> now(size_t(W) * H * 4);
                    int before = 0, after = 0;
                    on_pin = 0;
                    for (int pass = 0; pass < 2; ++pass) {
                        if (pass) g_present(window.dc, nullptr);
                        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, now.data());
                        for (size_t k = 0; k < now.size(); k += 4)
                            if (std::abs(now[k] - 90) < 3 && std::abs(now[k + 1] - 90) < 3 && std::abs(now[k + 2] - 90) < 3) ++(pass ? after : before);
                    }
                    return std::make_pair(before, after);
                };
                std::pair<int, int> open_map = under(0x5D8, false), chat = under(0x5D8, true), elsewhere = under(0x100, false);
                GLenum wrong = glGetError();
                state[0x5D4] = 0;
                settle(true);
                Box taken = spot(90, 90, 90);
                state[0x5D4] = 1;
                settle(false);
                Box small = spot(90, 90, 90);
                state[0x5D4] = 0;
                settle(true);
                bool ok_pin = unset.n == 0 && grey.n > 300 && grey.min_x < W / 2 + 12 && small.n > 50 && taken.n == 0;
                printf("waypoint: none on the map draws nothing (%d px), your own one gets a grey way, %d px from x %d to %d, %d on the minimap, and it goes with the waypoint (%d px): %s\n",
                       unset.n, grey.n, grey.min_x, grey.max_x, small.n, taken.n, ok_pin ? "yes" : "NO");
                if (!ok_pin) ++failures;
                bool ok_under = wrong == 0 && open_map.first == grey.n && open_map.second == grey.n && chat.first > 50 && chat.first < grey.n && chat.second == chat.first &&
                                elsewhere.first == 0 && elsewhere.second == grey.n && g_map_draws == 3;
                printf("big map: the way is drawn right after the game's map (%d px, %d at the end of the frame), what the game draws after it stays on top (%d, %d), and a map "
                       "on a screen in the world is left alone (%d, then %d): %s\n",
                       open_map.first, open_map.second, chat.first, chat.second, elsewhere.first, elsewhere.second, ok_under ? "yes" : "NO");
                if (!ok_under) ++failures;
                state[0x4F8] = 1;
                hook(state.data(), nullptr, nullptr, nullptr, nullptr);
                deliver(g_waypoints, "roadworks_core.waypoints", job);
                for (int i = 0; i < 8; ++i) Sleep(100), hook(state.data(), nullptr, nullptr, nullptr, nullptr);
            }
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
        std::vector<uint8_t> camera(0x400, 0);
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
