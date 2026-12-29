// A stand-in for PengVIn that runs the mod without the game: its own clock, its own world, and a screen it can save as a
// picture. On Linux it loads the finished library as PengVIn does:  ./test libstreetnames.so [folder for pictures]
// On Windows (only to try the code quickly) the mod is compiled in.
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

#include <map>
#include <string>
#include <vector>

#include "pengvin_abi.h"

static int64_t g_ms = 1000000;
#ifdef _WIN32
static int testClock(int, timespec* t) { t->tv_sec = g_ms / 1000; t->tv_nsec = g_ms % 1000 * 1000000; return 0; }
#define clock_gettime testClock
#include "streetnames.cpp"
#undef clock_gettime
#else
#include <dlfcn.h>
#include <string.h>
// The library's calls come here first, as this program's own function goes before libc's.
extern "C" __attribute__((visibility("default"))) int clock_gettime(clockid_t, timespec* t) noexcept { t->tv_sec = g_ms / 1000; t->tv_nsec = g_ms % 1000 * 1000000; return 0; }
#endif

static int g_bad = 0;
#define CHECK(what, ok) do { const bool yes_ = (ok); printf("%s %s\n", yes_ ? "  ok  " : " FAIL ", what); if (!yes_) ++g_bad; } while (0)

static std::string str(pv::Text t) { return std::string((const char*)t.data, t.len); }

// ---- The world
struct World {
    uint64_t ped[2] = {11, 12};
    float at[3] = {100, 200, 5}, way[3] = {500, 600, 7};
    uint32_t street = 0, crossing = 0, wayStreet = 0;
    bool seated = false, phone = false, hud = false, waypoint = false, inWater = false, boat = false, swimming = false, dpad = false, hasStreets = true;
} W;
static int g_unknown = 0;
static bool g_script = true;

static bool nativeExists(uint64_t h) { return h != 0x4B3E1B3FD14BEF8D || W.hasStreets; }
static bool invoke(uint64_t h, const uint64_t* a, size_t n, uint64_t* r, size_t room) {
    if (!g_script || room < 4) { ++g_unknown; return false; }
    const bool me = n >= 2 && a[0] == W.ped[0] && a[1] == W.ped[1], car = n >= 2 && a[0] == 21 && a[1] == 22;
    const auto is = [&](size_t args, bool good, bool v) { if (n != args || !good) ++g_unknown; r[0] = v; return true; };
    switch (h) {
        case 0x6471F11FF69D8A77: r[0] = W.ped[0]; r[1] = W.ped[1]; return n == 0;
        case 0x6C660BB25792A0F9: if (n != 3 || !me) ++g_unknown; memcpy(r, W.at, 12); return true;
        case 0x4B3E1B3FD14BEF8D: {
            float at[4];
            if (n != 4) { ++g_unknown; return false; }
            memcpy(at, a, 16);
            const bool way = at[0] == W.way[0] && at[1] == W.way[1] && at[2] == W.way[2];
            if (!way && (at[0] != W.at[0] || at[1] != W.at[1] || at[2] != W.at[2])) ++g_unknown;
            *(uint64_t*)a[2] = way ? W.wayStreet : W.street;
            *(uint64_t*)a[3] = way ? 0 : W.crossing;
            return true;
        }
        case 0x53BB98DC221A3EDA: return is(2, me || car, W.inWater);
        case 0x6DEF2C9A2589560C: if (!car) ++g_unknown; r[0] = 0x1234567890ABCDEF; return true;
        case 0xA48BC4EA86630383: return is(1, a[0] == 0x1234567890ABCDEF, W.boat);
        case 0xE5D157829F6B52FE: if (n != 3 || !me) ++g_unknown; if (W.seated) { r[0] = 21; r[1] = 22; } return true;
        case 0x124601077D955A79: return is(2, me, W.seated);
        case 0xED6A4B3D621CD89C: return is(2, me, W.swimming);
        case 0x7D0DA88AD501AD08: return is(3, me, W.phone && a[2]);
        case 0x3954A11BDFD4E440: return is(0, true, W.waypoint);
        case 0x3C0878C4D64CF2F8: memcpy(r, W.way, 12); return n == 0;
        case 0xE224B6D0A7FBE8EF: return is(2, a[0] == 0 && a[1] == 0xCF8A4ECA, W.hud);
    }
    ++g_unknown;
    return false;
}

// ---- The host
static std::vector<std::string> g_log, g_toasts;
struct Setting { char kind; int64_t v; void* changed; int64_t least, most; size_t options; };
static std::vector<Setting> g_settings;
static std::map<std::string, int> g_ids;
static std::map<std::string, int64_t> g_saved;
static uint32_t add(pv::Text key, Setting s) {
    if (g_saved.count(str(key))) s.v = g_saved[str(key)];
    g_settings.push_back(s);
    g_ids[str(key)] = (int)g_settings.size();
    return (uint32_t)g_settings.size();
}
static void set(const char* key, int64_t v) {
    const int id = g_ids.at(key);
    Setting& s = g_settings[id - 1];
    s.v = v;
    if (s.kind == 'b') ((pv::OnSwitch)s.changed)(0, id, v != 0);
    if (s.kind == 'i') ((pv::OnNumber)s.changed)(0, id, v);
    if (s.kind == 'c') ((pv::OnChoice)s.changed)(0, id, (uint32_t)v);
}
static bool padState(uint32_t slot, pv::Pad* p) { if (slot != 1) return false; p->buttons = W.dpad ? 1u << 7 : 0; return true; }

// ---- The screen
struct Canvas { int w, h; std::vector<uint8_t> px; };
static std::map<uint32_t, Canvas> g_canvases;
static uint32_t g_nextCanvas = 1;
static int g_made = 0, g_drawn = 0, g_texts = 0;
static bool g_refuse = false, g_lose = false;
static int g_w = 1920, g_h = 1080;
static std::vector<float> g_screen;
static int g_box[4];
static void newFrame() {
    g_screen.assign((size_t)g_w * g_h * 3, 0);
    for (int y = 0; y < g_h; ++y) for (int x = 0; x < g_w; ++x) { float* p = &g_screen[3 * ((size_t)y * g_w + x)]; p[0] = 0.35f + 0.4f * y / g_h; p[1] = 0.55f + 0.2f * y / g_h; p[2] = 0.8f; }
    g_drawn = g_texts = 0;
    g_box[0] = g_box[1] = 1 << 20; g_box[2] = g_box[3] = -1;
}
static uint32_t cCreate(uintptr_t, uint32_t w, uint32_t h) { if (g_refuse || !w || !h) return 0; ++g_made; g_canvases[g_nextCanvas] = {(int)w, (int)h, {}}; return g_nextCanvas++; }
static int32_t cUpdate(uintptr_t, uint32_t id, const uint8_t* p, size_t n, uint32_t stride) {
    auto i = g_canvases.find(id);
    if (i == g_canvases.end() || stride != (uint32_t)i->second.w * 4 || n != (size_t)stride * i->second.h) { ++g_unknown; return 0; }
    i->second.px.assign(p, p + n);
    return 1;
}
static int32_t cDraw(uintptr_t, uint32_t id, float x, float y, float w, float h, float r, float g, float b, float a) {
    auto i = g_canvases.find(id);
    if (g_lose || i == g_canvases.end() || i->second.px.empty()) return 0;
    const Canvas& c = i->second;
    if (w != c.w || h != c.h || x != (int)x || y != (int)y) ++g_unknown;
    ++g_drawn;
    for (int j = 0; j < c.h; ++j) for (int k = 0; k < c.w; ++k) {
        const int sx = (int)x + k, sy = (int)y + j;
        const uint8_t* s = &c.px[4 * ((size_t)j * c.w + k)];
        if (s[3] > 200 && s[0] > 128) { if (sx < g_box[0]) g_box[0] = sx; if (sx > g_box[2]) g_box[2] = sx; if (sy < g_box[1]) g_box[1] = sy; if (sy > g_box[3]) g_box[3] = sy; }
        if (sx < 0 || sy < 0 || sx >= g_w || sy >= g_h) continue;
        float* d = &g_screen[3 * ((size_t)sy * g_w + sx)];
        const float t = s[3] / 255.0f * a, tint[3] = {r, g, b};
        for (int m = 0; m < 3; ++m) d[m] = d[m] * (1 - t) + s[m] / 255.0f * tint[m] * t;
    }
    return 1;
}
static void cDestroy(uintptr_t, uint32_t id) { if (!g_canvases.erase(id)) ++g_unknown; }
static void sText(uintptr_t, float, float, pv::Text, float, float, float, float, float, int32_t) { ++g_texts; }
static void savePicture(const char* folder, const char* name) {
    if (!folder) return;
    FILE* f = fopen((std::string(folder) + "/" + name + ".ppm").c_str(), "wb");
    if (!f) return;
    fprintf(f, "P6 %d %d 255\n", g_w, g_h);
    for (float v : g_screen) fputc((int)(v * 255 + 0.5f), f);
    fclose(f);
}

static pv::Callbacks g_cb;
static void run(int ms, bool ready = true) { for (int64_t end = g_ms + ms; g_ms < end; g_ms += 16) g_cb.tick(0, 0, 0.016, ready); }
static void frame() {
    newFrame();
    pv::Surface s = {};
    s.size = 208; s.width = (float)g_w; s.height = (float)g_h; s.text = sText;
    s.canvasCreate = cCreate; s.canvasUpdate = cUpdate; s.canvasDraw = cDraw; s.canvasDestroy = cDestroy;
    g_cb.overlay(0, &s);
}
static bool logged(const char* part) { for (auto& l : g_log) if (l.find(part) != std::string::npos) return true; return false; }
static void quiet() { run(8000); }  // what was shown is gone
static void hud() { W.hud = true; run(16); W.hud = false; run(100); }

int main(int argc, char** argv) {
    const char* pictures = argc > 2 ? argv[2] : nullptr;
    const char* folder = argc > 3 ? argv[3] : ".";
    const char* ownFont = argc > 4 ? argv[4] : nullptr;      // copied into the folder as the player's own font
    const bool broken = argc > 5 && !strcmp(argv[5], "broken");  // half of it
    if (ownFont) {
        FILE* in = fopen(ownFont, "rb"), *out = fopen((std::string(folder) + "/Mine.TTF").c_str(), "wb"), *names = fopen((std::string(folder) + "/StreetNames.txt").c_str(), "wb");
        if (!in || !out || !names) { printf("can't write to %s\n", folder); return 1; }
        std::vector<uint8_t> all(1 << 20);
        all.resize(fread(all.data(), 1, all.size(), in));
        fwrite(all.data(), 1, broken ? all.size() / 2 : all.size(), out);
        fputs("\xEF\xBB\xBF# my names\r\n0054ED3E\t1704E31F\tStra\xC3\x9F" "e \xC3\x9Cn\xC3\xAF\r\n00352E82\t1\tbad \xFF\r\n00352E82 no tabs\r\n", names);
        fclose(in); fclose(out); fclose(names);
    }
    bool (*entry)(const pv::Host*, pv::Callbacks*) = nullptr;
#ifdef _WIN32
    entry = pengvin_mod_entry;
#else
    void* lib = dlopen(argc > 1 ? argv[1] : "./libstreetnames.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) { printf("can't load it: %s\n", dlerror()); return 1; }
    entry = (bool (*)(const pv::Host*, pv::Callbacks*))dlsym(lib, "pengvin_mod_entry");
#endif
    CHECK("the entry point is there", entry != nullptr);
    if (!entry) return 1;

    pv::Host h = {};
    h.abi = 1; h.size = 1216; h.titleStamp = 0x12345678;
    h.modDir = {(const uint8_t*)folder, strlen(folder)};
    h.log = [](uintptr_t, uint8_t, pv::Text t) { g_log.push_back(str(t)); };
    h.toast = [](uintptr_t, pv::Text t, uint32_t) { g_toasts.push_back(str(t)); };
    h.config.addSwitch = [](uintptr_t, pv::Text k, pv::Text, pv::Text, bool d, pv::OnSwitch c, uintptr_t) { return add(k, {'b', d, (void*)c, 0, 1, 0}); };
    h.config.addNumber = [](uintptr_t, pv::Text k, pv::Text, pv::Text, int64_t d, int64_t l, int64_t m, int64_t, pv::OnNumber c, uintptr_t) { return add(k, {'i', d, (void*)c, l, m, 0}); };
    h.config.addChoice = [](uintptr_t, pv::Text k, pv::Text, pv::Text, const pv::Text*, size_t n, uint32_t d, pv::OnChoice c, uintptr_t) { return add(k, {'c', d, (void*)c, 0, (int64_t)n - 1, n}); };
    h.config.getSwitch = [](uintptr_t, uint32_t id) { return g_settings.at(id - 1).v != 0; };
    h.config.getNumber = [](uintptr_t, uint32_t id) { return g_settings.at(id - 1).v; };
    h.config.getChoice = [](uintptr_t, uint32_t id) { return (uint32_t)g_settings.at(id - 1).v; };
    h.natives.exists = nativeExists; h.natives.invoke = invoke; h.natives.onScriptThread = [] { return g_script; };
    h.input.pad = padState;

    pv::Callbacks cb = {};
    cb.size = 64;
    pv::Host other = h;
    other.abi = 2;
    CHECK("another ABI is refused", !entry(&other, &cb));
    other = h; other.size = 200;
    CHECK("a host that's too old is refused", !entry(&other, &cb));
    CHECK("this one is taken", entry(&h, &cb) && cb.tick && cb.overlay && cb.shutdown);
    g_cb = cb;
    CHECK("eight settings", g_settings.size() == 8);
    CHECK("the names are loaded", logged(ownFont ? "475 names (1 from StreetNames.txt)" : "475 names (0 from StreetNames.txt)"));
    if (ownFont) CHECK("the player's own font", logged(broken ? "font Mine.TTF: can't be read" : "own font: Mine.TTF"));
    CHECK("no trouble with the built-in fonts", !logged("built-in font"));

    const uint32_t caravel = 0x00352E82, paradiso = 0x0054ED3E, ne2nd = 0x0070DF99;
    W.street = caravel;
    run(500, false);
    frame();
    CHECK("nothing before the player is there", g_drawn == 0 && g_toasts.empty());
    run(500);
    CHECK("says that it's on", g_toasts.size() == 1);
    frame();
    CHECK("on foot nothing shows by itself", g_drawn == 0);
    CHECK("the street is found", logged("on Caravel Ct"));
    hud(); frame();
    CHECK("the game's HUD: the street shows", g_drawn == 1);
    CHECK("in the bottom right corner", g_box[2] > g_w * 0.96f && g_box[2] <= g_w * 0.99f && g_box[1] > g_h * 0.86f && g_box[3] < g_h * 0.93f);
    savePicture(pictures, "1-street");
    const int made = g_made;
    run(1000); frame(); frame();
    CHECK("the picture is made once", g_made == made && g_drawn == 1);
    W.crossing = ne2nd; run(300); frame();
    CHECK("the crossing too", g_drawn == 2);
    savePicture(pictures, "2-crossing");
    run(4300); frame();
    CHECK("still there, fading", g_drawn == 2);
    run(1000); frame();
    CHECK("gone after 6 seconds", g_drawn == 0);

    W.crossing = 0; quiet();
    W.seated = true; run(400); frame();
    CHECK("getting into a car shows it", g_drawn == 1);
    g_ms += 1000; frame();
    CHECK("the game stands still: nothing is drawn", g_drawn == 0);
    run(16); frame();
    CHECK("and goes on", g_drawn == 1);
    quiet();
    W.street = paradiso; run(3000); frame();
    CHECK("another street: not by itself", g_drawn == 0);
    set("on_turn", 1); quiet();
    W.street = ne2nd; run(900); frame();
    CHECK("on_turn: not at once", g_drawn == 0);
    run(900); frame();
    CHECK("on_turn: after a second", g_drawn == 1 && logged("turned onto NE 2nd St"));
    set("on_turn", 0); quiet();

    hud(); W.phone = true; run(100); frame();
    CHECK("hidden with the phone out", g_drawn == 0);
    W.phone = false; run(100); frame();
    CHECK("and not back by itself", g_drawn == 0);

    W.wayStreet = paradiso; W.waypoint = true; run(300); frame();
    CHECK("waypoint street: off by default", g_drawn == 0);
    set("waypoint", 1); run(100); frame();
    CHECK("switched on: both lines", g_drawn == 2);
    if (ownFont) CHECK("a name from StreetNames.txt", logged("waypoint: Stra\xC3\x9F" "e \xC3\x9Cn\xC3\xAF at"));
    savePicture(pictures, "3-waypoint");
    quiet();
    W.phone = true; run(300); W.way[0] = 501; run(400); W.phone = false; run(100); frame();
    CHECK("a waypoint set on the phone shows afterwards", g_drawn == 1);
    W.waypoint = false; set("waypoint", 0); quiet();

    set("trigger", 1); hud(); frame();
    CHECK("d-pad trigger: not with the HUD", g_drawn == 0);
    W.dpad = true; run(100); frame();
    CHECK("d-pad trigger: on d-pad down", g_drawn == 1);
    W.dpad = false; set("trigger", 0); quiet();

    W.seated = false; W.street = 0; W.at[0] = 9000; quiet();
    set("shadow", 2); run(100); frame();
    CHECK("no street: a sample while you change a setting", g_drawn == 1);
    quiet(); hud(); frame();
    CHECK("no street: nothing with the HUD", g_drawn == 0);
    W.street = 0xDEADBEEF; run(500);
    CHECK("a code without a name is only logged", logged("0xDEADBEEF"));

    W.street = caravel; W.crossing = ne2nd; W.at[0] = 100; quiet();
    for (int font = 0; font < 3; ++font) for (int shadow = 0; shadow < 3; ++shadow) for (int size : {50, 100, 200}) for (int x : {0, 37, 100}) for (int y : {0, 100}) {
        set("font", font); set("shadow", shadow); set("size", size); set("x", x); set("y", y);
        run(32); frame();
        const bool in = g_drawn == 2 && g_box[0] >= 0 && g_box[1] >= 0 && g_box[2] < g_w && g_box[3] < g_h;
        if (!in) { printf(" FAIL  font %d shadow %d size %d at %d, %d: %d lines, %d %d %d %d\n", font, shadow, size, x, y, g_drawn, g_box[0], g_box[1], g_box[2], g_box[3]); ++g_bad; }
        if (x == 100 && y == 100 && size != 50 && font < 2) savePicture(pictures, ("4-font" + std::to_string(font) + "-shadow" + std::to_string(shadow) + "-size" + std::to_string(size)).c_str());
    }
    CHECK("three pictures at most are kept", g_canvases.size() <= 3);
    set("font", 0); set("shadow", 1); set("size", 100); set("x", 100); set("y", 100);
    for (int high : {720, 800, 1440, 2160}) { g_h = high; g_w = high == 800 ? 1280 : high * 16 / 9; run(16); frame(); CHECK("another screen size", g_drawn == 2); }
    g_w = 3440; g_h = 1440; run(16); frame();
    CHECK("an ultrawide screen", g_drawn == 2);
    savePicture(pictures, "5-ultrawide");
    g_w = 1920; g_h = 1080; run(16); frame();

    g_canvases.clear(); g_lose = true; run(16); frame(); g_lose = false; g_canvases.clear();
    run(16); frame();
    CHECK("PengVIn lost the pictures: made again", g_drawn == 2);

    W.street = W.crossing = 0; W.inWater = W.swimming = true; quiet();
    int waters = 0;
    for (float x = -8000; x < 8000 && waters < 3; x += 97) { W.at[0] = x; W.at[1] = 1000; const size_t before = g_log.size(); run(300); waters += g_log.size() > before; }
    CHECK("swimming: the water's name", waters >= 1);
    W.inWater = W.swimming = false;
    W.street = caravel; W.crossing = ne2nd;

    g_refuse = true; g_canvases.clear(); g_lose = true; quiet(); hud();
    for (int i = 0; i < 12; ++i) frame();
    CHECK("no pictures at all: PengVIn's own font", g_texts >= 2 && logged("its own font"));
    g_script = false; run(100); g_script = true;
    CHECK("every call to the game and to PengVIn was right", g_unknown == 0);
    cb.shutdown(0); frame(); run(100); frame();
    CHECK("after the shutdown nothing", g_drawn == 0 && g_texts == 0);
    printf("%s, %d wrong; %zu log lines\n", g_bad ? "NOT RIGHT" : "all right", g_bad, g_log.size());
    if (g_bad) for (auto& l : g_log) printf("   %s\n", l.c_str());
    return g_bad != 0;
}
