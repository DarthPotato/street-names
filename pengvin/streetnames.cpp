// Street Names 0.8.2 for PengVIn (native Linux): the street you're on, in the bottom right corner, GTA V style.
//
// The same rules as src/streetnames.cpp, which explains them; that one is for ViceHook on Windows. What differs here:
// - PengVIn calls tick() on the game's script thread, once a frame, and overlay() on its drawing thread. tick() decides what
//   to show and leaves it in g_shown; overlay() draws that. tick() stands still while the game does (a load, the pause
//   menu): then what's in g_shown gets old, and nothing is drawn.
// - The settings are PengVIn's own (its launcher shows and keeps them), so there is no .ini.
// - The mod draws its letters itself (text.h) and brings both fonts. "Own font file": the first .ttf, .otf or .ttc in the
//   mod's folder.
// - No map dots, no ViceMenu or Kerosene page.
// A StreetNames.txt in the mod's folder replaces or adds single names, as on Windows.
#include "pengvin_abi.h"

#include <dirent.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <strings.h>
#include <time.h>

#include <atomic>
#include <initializer_list>

#include "../src/waters.h"
#include "text.h"

#define VERSION "0.8.2"

// The font files, built in. FONT_DIR and PENGVIN_DIR come from the build.
#define BUILT_IN(name, file) \
    __asm__(".section " SECTION "\n.balign 16\n" name ":\n.incbin \"" file "\"\n" name "End:\n.byte 0\n.text\n")
#ifdef _WIN32  // only for the tests
#define SECTION ".rdata,\"dr\""
#else
#define SECTION ".rodata"
#endif
BUILT_IN("snViceCity", FONT_DIR "/Yellowtail-Regular.ttf");
BUILT_IN("snPlain", PENGVIN_DIR "/third_party/Selawik-Semibold.ttf");
extern "C" {
__attribute__((visibility("hidden"))) extern const uint8_t snViceCity[], snViceCityEnd[], snPlain[], snPlainEnd[];
}

namespace {

const pv::Host* g_host = nullptr;

pv::Text utf8(const char* s) { return {(const uint8_t*)s, strlen(s)}; }

__attribute__((format(printf, 1, 2))) void logf(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    g_host->log(g_host->ctx, pv::Info, utf8(line));
}
void tell(const char* line) { g_host->toast(g_host->ctx, utf8(line), 4500); }

int64_t milliseconds() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// ---- Settings: PengVIn may change one on any thread ---------------------------------------------------------------
enum { ViceCity, Plain, OwnFont, kFonts };
enum { ShadowOff, ShadowNormal, ShadowStrong, kShadows };
std::atomic<bool> g_waypoint{false}, g_onTurn{false}, g_rawDpad{false};
std::atomic<int> g_font{ViceCity}, g_shadow{ShadowNormal}, g_size{100}, g_x{100}, g_y{100};
std::atomic<bool> g_showStreet{false}, g_showWaypoint{false};  // a setting just changed: show it
constexpr int kSmallest = 50, kLargest = 200;

int within(int64_t v, int least, int most) { return v < least ? least : v > most ? most : (int)v; }

void onWaypoint(uintptr_t, uint32_t, bool on) { g_waypoint = on; if (on) g_showWaypoint = true; }
void onTurnSwitch(uintptr_t, uint32_t, bool on) { g_onTurn = on; if (on) g_showStreet = true; }
void onTrigger(uintptr_t, uint32_t, uint32_t i) { g_rawDpad = i == 1; }
void onFont(uintptr_t, uint32_t, uint32_t i) { g_font = i < kFonts ? (int)i : ViceCity; g_showStreet = true; }
void onShadow(uintptr_t, uint32_t, uint32_t i) { g_shadow = i < kShadows ? (int)i : ShadowNormal; g_showStreet = true; }
void onSize(uintptr_t, uint32_t, int64_t v) { g_size = within(v, kSmallest, kLargest); g_showStreet = true; }
void onX(uintptr_t, uint32_t, int64_t v) { g_x = within(v, 0, 100); g_showStreet = true; }
void onY(uintptr_t, uint32_t, int64_t v) { g_y = within(v, 0, 100); g_showStreet = true; }

void addSettings() {
    const pv::Config& c = g_host->config;
    const auto toggle = [&](const char* key, const char* label, const char* about, pv::OnSwitch changed) {
        const uint32_t id = c.addSwitch(c.ctx, utf8(key), utf8(label), utf8(about), false, changed, 0);
        changed(0, id, c.getSwitch(c.ctx, id));
    };
    const auto number = [&](const char* key, const char* label, const char* about, int least, int most, int step, pv::OnNumber changed) {
        const uint32_t id = c.addNumber(c.ctx, utf8(key), utf8(label), utf8(about), 100, least, most, step, changed, 0);
        changed(0, id, c.getNumber(c.ctx, id));
    };
    const auto choice = [&](const char* key, const char* label, const char* about, const pv::Text* options, size_t count, uint32_t usual, pv::OnChoice changed) {
        const uint32_t id = c.addChoice(c.ctx, utf8(key), utf8(label), utf8(about), options, count, usual, changed, 0);
        changed(0, id, c.getChoice(c.ctx, id));
    };
    static const pv::Text triggers[] = {utf8("With the game's HUD"), utf8("D-pad down")};
    static const pv::Text fonts[kFonts] = {utf8("Vice City"), utf8("Plain"), utf8("Own font file")};
    static const pv::Text shadows[kShadows] = {utf8("Off"), utf8("Normal"), utf8("Strong")};
    toggle("waypoint", "Waypoint street", "On: also shows the street your waypoint is on.", onWaypoint);
    toggle("on_turn", "Show on a new street", "On: also shows the name when you turn onto another street in a vehicle.", onTurnSwitch);
    choice("trigger", "Shows", "With the game's HUD: d-pad down, or its key on the keyboard.", triggers, 2, 0, onTrigger);
    choice("font", "Font", "Own font file: put a .ttf or .otf file into the mod's folder and restart the game.", fonts, kFonts, ViceCity, onFont);
    number("size", "Size", "In percent. 100: the normal size.", kSmallest, kLargest, 5, onSize);
    choice("shadow", "Shadow", "Strong: with an outline, easier to read on a bright sky.", shadows, kShadows, ShadowNormal, onShadow);
    number("x", "Left - right", "0: the left edge of the screen. 100: the right edge.", 0, 100, 1, onX);
    number("y", "Up - down", "0: the top of the screen. 100: the bottom.", 0, 100, 1, onY);
    g_showStreet = g_showWaypoint = false;
}

// ---- The mod's folder ---------------------------------------------------------------------------------------------
bool inFolder(const char* name, char* path, size_t room) {
    const pv::Text& d = g_host->modDir;
    const int n = d.len ? snprintf(path, room, "%.*s/%s", (int)d.len, (const char*)d.data, name) : -1;
    return n > 0 && (size_t)n < room;
}

text::Font g_fonts[kFonts];

void loadFonts() {
    if (!g_fonts[ViceCity].load(snViceCity, snViceCityEnd - snViceCity, 1.15f, true) || !g_fonts[Plain].load(snPlain, snPlainEnd - snPlain))
        logf("a built-in font can't be read");
    char folder[4096], path[4096], first[256] = "";
    if (!inFolder("", folder, sizeof folder)) return;
    DIR* d = opendir(folder);
    if (!d) return;
    while (const dirent* e = readdir(d)) {  // the first by name, so it's the same one every time
        const size_t n = strlen(e->d_name);
        const char* end = n > 4 ? e->d_name + n - 4 : "";
        if (n < sizeof first && e->d_name[0] != '.' && (!strcasecmp(end, ".ttf") || !strcasecmp(end, ".otf") || !strcasecmp(end, ".ttc")) &&
            (!first[0] || strcmp(e->d_name, first) < 0)) strcpy(first, e->d_name);
    }
    closedir(d);
    if (!first[0] || !inFolder(first, path, sizeof path)) return;
    FILE* f = fopen(path, "rb");
    if (!f) { logf("font %s: can't be opened", first); return; }
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    rewind(f);
    uint8_t* data = size > 0 && size <= 64 << 20 ? (uint8_t*)malloc(size) : nullptr;  // stays: the font reads from it
    const bool ok = data && fread(data, 1, size, f) == (size_t)size && g_fonts[OwnFont].load(data, size);
    fclose(f);
    if (!ok) free(data);
    logf(ok ? "own font: %s" : "font %s: can't be read", first);
}

// ---- The table: the same as in src/streetnames.cpp ------------------------------------------------------------------
struct Street {
    uint32_t code, label;
    char name[64];
};
constexpr int kMaxStreets = 2048;
Street g_streets[kMaxStreets];
int g_count = 0, g_fromFile = 0;

struct BuiltInStreet {
    uint32_t code, label;
    const char* name;
};
const BuiltInStreet kBuiltInStreets[] = {
#include "../src/streets.inc"
};

bool parseLine(char* line, uint32_t* code, uint32_t* label, char** name) {
    for (uint32_t* n : {code, label}) {
        const size_t digits = strspn(line, "0123456789abcdefABCDEF");
        if (!digits || digits > 8 || line[digits] != '\t') return false;
        *n = (uint32_t)strtoul(line, nullptr, 16);
        line += digits + 1;
    }
    line[strcspn(line, "\r\n")] = 0;
    *name = line;
    return *code && *line && !strchr(line, '\t') && text::valid(line);
}

void loadTable() {
    for (const BuiltInStreet& b : kBuiltInStreets) {
        if (g_count >= kMaxStreets) break;
        Street& s = g_streets[g_count++];
        s.code = b.code;
        s.label = b.label;
        snprintf(s.name, sizeof s.name, "%s", b.name);
    }
    char path[4096];
    FILE* f = inFolder("StreetNames.txt", path, sizeof path) ? fopen(path, "r") : nullptr;
    if (!f) return;
    char line[255 + 2];
    bool rest = false;  // still in a line that didn't fit
    for (int lines = 0; lines < 50000 && fgets(line, sizeof line, f); ++lines) {
        if (!lines && !strncmp(line, "\xEF\xBB\xBF", 3)) memmove(line, line + 3, strlen(line + 3) + 1);
        const bool skip = rest || line[0] == '#';
        rest = !strchr(line, '\n');
        uint32_t code = 0, label = 0;
        char* name = nullptr;
        if (skip || (rest && !feof(f)) || !parseLine(line, &code, &label, &name)) continue;
        int i = 0;
        while (i < g_count && g_streets[i].code != code) ++i;
        if (i >= kMaxStreets) break;
        Street& s = g_streets[i];
        s.code = code;
        s.label = label;
        size_t n = strlen(name);
        if (n >= sizeof s.name) for (n = sizeof s.name - 1; n && (name[n] & 0xC0) == 0x80;) --n;  // not in the middle of a letter
        memcpy(s.name, name, n);
        s.name[n] = 0;
        if (i == g_count) ++g_count;
        ++g_fromFile;
    }
    fclose(f);
}

const Street* find(uint32_t code) {
    if (!code) return nullptr;
    for (int i = 0; i < g_count; ++i)
        if (g_streets[i].code == code) return &g_streets[i];
    return nullptr;
}
const char* nameOf(uint32_t code) {
    const Street* s = find(code);
    return s ? s->name : "";
}

// ---- The game -----------------------------------------------------------------------------------------------------
struct Cells { uint64_t c[4]; };
struct Entity {
    uint64_t a = 0, b = 0;
    bool valid() const { return a || b; }
    bool operator==(const Entity& o) const { return a == o.a && b == o.b; }
};
struct Spot { float x = 0, y = 0, z = 0; };

// An entity and a place are two cells each.
template <class... A>
Cells call(uint64_t native, A... args) {
    const uint64_t in[] = {(uint64_t)args..., 0};
    Cells out = {};
    if (!g_host->natives.invoke(native, in, sizeof...(args), out.c, 4)) out = {};
    return out;
}
template <class... A>
bool yes(uint64_t native, A... args) { return (uint32_t)call(native, args...).c[0] != 0; }
Entity entity(const Cells& r) { return {r.c[0], r.c[1]}; }
Spot spot(const Cells& r) {
    Spot s;
    memcpy(&s, r.c, sizeof s);
    return s;
}

constexpr uint64_t kStreetAt = 0x4B3E1B3FD14BEF8D;       // PATHFIND::GET_STREET_NAME_AT_COORD
constexpr uint64_t kPlayerPed = 0x6471F11FF69D8A77;      // PLAYER::PLAYER_PED_ID
constexpr uint64_t kCoords = 0x6C660BB25792A0F9;         // ENTITY::GET_ENTITY_COORDS
constexpr uint64_t kInWater = 0x53BB98DC221A3EDA;        // ENTITY::IS_ENTITY_IN_WATER
constexpr uint64_t kModel = 0x6DEF2C9A2589560C;          // ENTITY::GET_ENTITY_MODEL
constexpr uint64_t kIsBoat = 0xA48BC4EA86630383;         // VEHICLE::IS_THIS_MODEL_A_BOAT
constexpr uint64_t kVehicleUsed = 0xE5D157829F6B52FE;    // PED::GET_VEHICLE_PED_IS_USING
constexpr uint64_t kSitting = 0x124601077D955A79;        // PED::IS_PED_SITTING_IN_ANY_VEHICLE
constexpr uint64_t kSwimming = 0xED6A4B3D621CD89C;       // PED::IS_PED_SWIMMING
constexpr uint64_t kPhoneTask = 0x7D0DA88AD501AD08;      // PED::IS_PED_RUNNING_MOBILE_PHONE_TASK
constexpr uint64_t kWaypointOn = 0x3954A11BDFD4E440;     // HUD::IS_WAYPOINT_ACTIVE
constexpr uint64_t kWaypointAt = 0x3C0878C4D64CF2F8;     // MAP::_GET_WAYPOINT_COORDS
constexpr uint64_t kJustPressed = 0xE224B6D0A7FBE8EF;    // PAD::IS_CONTROL_JUST_PRESSED
constexpr uint32_t kRevealHud = 0xCF8A4ECA;              // joaat("INPUT_REVEAL_HUD")

constexpr int64_t kQueryMs = 250;
constexpr int64_t kHoldMs = 4000;  // how long the last street stays shown when the game gives none
constexpr int64_t kShowMs = 6000;  // how long the corner shows
constexpr int64_t kTurnMs = 1000;  // this long on another street before it counts as turned onto
constexpr int64_t kFadeMs = 1000;  // its last second fades out
constexpr int64_t kOldMs = 400;    // tick() hasn't come for this long: the game stands still

// The code when it has a name, else 0: the game also has codes for roads and waters it never names (logged once each).
uint32_t named(uint32_t code, const Spot& at) {
    if (!code || find(code)) return code;
    static uint32_t told[64];
    static int nTold = 0;
    for (int i = 0; i < nTold; ++i)
        if (told[i] == code) return 0;
    if (nTold < 64) {
        told[nTold++] = code;
        logf("code 0x%08X at %.1f, %.1f, %.1f has no name: not shown", code, at.x, at.y, at.z);
    }
    return 0;
}

struct Answer { uint32_t street = 0, crossing = 0; };

Answer streetAt(const Spot& at) {
    // The game writes one cell into each; 32 bytes each leaves room if it writes more.
    alignas(16) static uint64_t street[4], crossing[4];
    memset(street, 0, sizeof street);
    memset(crossing, 0, sizeof crossing);
    uint64_t place[2] = {};
    memcpy(place, &at, sizeof at);
    call(kStreetAt, place[0], place[1], (uintptr_t)street, (uintptr_t)crossing);
    return {named((uint32_t)street[0], at), named((uint32_t)crossing[0], at)};
}

// The named water the player is on, 0: none. Swimming or in a boat it goes before a road nearby (a bridge overhead, a quay);
// wading, and in anything else that's in the water, only where there's no road.
uint32_t waterOf(const Entity& me, bool seated, const Spot& at, bool noRoad, int64_t now) {
    static bool wet = false;  // a boat is out of the water for a moment on each wave
    static int64_t wetAt = 0;
    Entity what = me;
    bool boat = false;
    if (seated) {
        what = entity(call(kVehicleUsed, me.a, me.b, 0));
        boat = what.valid() && yes(kIsBoat, call(kModel, what.a, what.b).c[0]);
    }
    if (!what.valid()) return 0;
    if (yes(kInWater, what.a, what.b)) { wet = true; wetAt = now; }
    else if (!boat || !wet || now - wetAt >= kHoldMs) { wet = false; return 0; }
    if (!noRoad && !boat && (seated || !yes(kSwimming, me.a, me.b))) return 0;
    const uint32_t code = waters::at(at.x, at.y);
    return find(code) ? code : 0;
}

bool phoneOut() {
    const Entity me = entity(call(kPlayerPed));
    return me.valid() && (yes(kPhoneTask, me.a, me.b, 1) || yes(kPhoneTask, me.a, me.b, 0));
}

bool dpadDown() {
    for (uint32_t slot = 0; slot < 4; ++slot) {
        pv::Pad pad = {};
        if (g_host->input.pad(slot, &pad) && (pad.buttons & pv::kPadDown)) return true;
    }
    return false;
}

// 1 while shown, fading to 0 over its last kFadeMs, 0 after.
float shownAlpha(int64_t until, int64_t now) {
    const int64_t left = until - now;
    return left <= 0 ? 0.0f : left >= kFadeMs ? 1.0f : (float)left / kFadeMs;
}

// Turning onto another street: see src/streetnames.cpp.
struct Turn {
    uint32_t last = 0, next = 0;
    int64_t since = 0;
    bool update(uint32_t street, uint32_t crossing, int64_t now) {
        if (!street || street == last || (last && crossing == last)) { next = 0; return false; }
        if (!last) { last = street; return false; }
        if (street != next) { next = street; since = now; return false; }
        if (now - since < kTurnMs) return false;
        last = street;
        next = 0;
        return true;
    }
};

// ---- What to show: from tick() to overlay() -------------------------------------------------------------------------
enum { WayLine, StreetLine, CrossLine, kLines };
struct Shown {
    char line[kLines][112] = {};
    float alpha[kLines] = {};
    int64_t at = 0;
};
Shown g_shown;
pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

void show(const Shown& s) {
    pthread_mutex_lock(&g_lock);
    g_shown = s;
    pthread_mutex_unlock(&g_lock);
}

enum { Starting, Running, Nothing } g_state = Starting;

void tick(uintptr_t, uint32_t, double, bool playerReady) {
    if (g_state == Nothing || !playerReady || !g_host->natives.onScriptThread()) return;
    if (g_state == Starting) {
        if (!g_host->natives.exists(kStreetAt)) {
            g_state = Nothing;
            logf("this game has no GET_STREET_NAME_AT_COORD: nothing to do");
            tell("Street Names: the street native isn't in this game");
            return;
        }
        g_state = Running;
        tell(g_rawDpad ? "Street Names " VERSION ": on (shows on d-pad down)" : "Street Names " VERSION ": on (shows with the game's HUD)");
        logf("the player is there: running");
    }

    static Answer mine, shown;
    static int64_t lastQuery = -kQueryMs, lastSeen = 0, showUntil = 0, wayUntil = 0;
    static bool lastHaveWay = false, sample = false, wasSeated = false, wasDown = false, wasPhone = false, wayWaits = false;
    static Spot lastWayAt;
    static Turn turn;
    static Entity who;  // the player at the last look
    static char streetLine[96], crossLine[112], wayLine[112];

    const int64_t now = milliseconds();
    if (now - lastQuery >= kQueryMs) {
        lastQuery = now;
        const Entity me = entity(call(kPlayerPed));
        if (!(me == who)) {  // a load, or another character: a new start, perhaps in a car already
            who = me;
            wasSeated = false;
            turn = {};
            shown = {};
            streetLine[0] = crossLine[0] = 0;
        }
        if (me.valid()) {
            const Spot at = spot(call(kCoords, me.a, me.b, 1));
            mine = streetAt(at);
            const bool seated = yes(kSitting, me.a, me.b);
            if (const uint32_t water = waterOf(me, seated, at, !mine.street && !mine.crossing, now)) mine = {water, 0};
            if (seated && !wasSeated) showUntil = now + kShowMs;  // just got in
            wasSeated = seated;
            if (turn.update(mine.street, mine.crossing, now) && seated && g_onTurn) {
                showUntil = now + kShowMs;
                logf("turned onto %s: shown", nameOf(mine.street));
            }
            // At a junction the game may give only the crossing: then that's the street.
            Answer a = mine;
            if (!a.street && a.crossing) a = {a.crossing, 0};
            if (a.street) {
                if (a.street != shown.street || a.crossing != shown.crossing) {
                    if (a.street != shown.street) logf("on %s (0x%08X) at %.1f, %.1f, %.1f", nameOf(a.street), a.street, at.x, at.y, at.z);
                    snprintf(streetLine, sizeof streetLine, "%s", nameOf(a.street));
                    crossLine[0] = 0;
                    if (a.crossing) snprintf(crossLine, sizeof crossLine, "at %s", nameOf(a.crossing));
                    shown = a;
                }
                lastSeen = now;
            }
        }
        if (shown.street && now - lastSeen > kHoldMs) {
            shown = {};
            streetLine[0] = crossLine[0] = 0;
        }
        const bool haveWay = yes(kWaypointOn);
        if (haveWay) {
            const Spot w = spot(call(kWaypointAt));
            if (!lastHaveWay || w.x != lastWayAt.x || w.y != lastWayAt.y) {
                const Answer wa = streetAt(w);
                const uint32_t street = wa.street ? wa.street : wa.crossing;
                wayLine[0] = 0;  // not on a street: nothing to show
                if (street) snprintf(wayLine, sizeof wayLine, "to %s", nameOf(street));
                logf("waypoint: %s at %.1f, %.1f, %.1f", street ? nameOf(street) : "no street", w.x, w.y, w.z);
                lastWayAt = w;
                wayUntil = now + kShowMs;
            }
        } else {
            wayLine[0] = 0;
        }
        lastHaveWay = haveWay;
    }

    const bool phone = phoneOut();
    if (g_rawDpad) {
        const bool down = dpadDown();
        if (down && !wasDown && !phone) showUntil = now + kShowMs;  // on the phone, the d-pad is the phone's
        wasDown = down;
    } else if (yes(kJustPressed, 0, kRevealHud)) {  // the game's own "reveal HUD"
        showUntil = now + kShowMs;
        static int told = 0;
        if (told < 5) { ++told; logf("the game's reveal-HUD action fired: showing the street"); }
    }
    if (phone != wasPhone) {
        static int told = 0;
        if (told < 6) { ++told; logf("%s", phone ? "phone out: hidden" : "phone away"); }
        wasPhone = phone;
    }
    Shown s;
    s.at = now;
    if (phone) {  // it sits in the same corner. A waypoint set on it shows afterwards
        if (shownAlpha(wayUntil, now) > 0) wayWaits = true;
        showUntil = wayUntil = 0;
        show(s);
        return;
    }
    if (g_showWaypoint.exchange(false)) showUntil = wayUntil = now + kShowMs;
    if (g_showStreet.exchange(false)) { showUntil = now + kShowMs; sample = true; }
    if (wayWaits) { wayWaits = false; wayUntil = now + kShowMs; }
    const float a = shownAlpha(showUntil, now), way = shownAlpha(wayUntil, now);
    if (a <= 0) sample = false;
    if (g_waypoint) {
        s.alpha[WayLine] = a > way ? a : way;
        snprintf(s.line[WayLine], sizeof s.line[0], "%s", wayLine);
    }
    s.alpha[StreetLine] = s.alpha[CrossLine] = a;
    snprintf(s.line[StreetLine], sizeof s.line[0], "%s", sample && !streetLine[0] ? "Street Names" : streetLine);
    snprintf(s.line[CrossLine], sizeof s.line[0], "%s", crossLine);
    show(s);
}

// ---- Drawing: PengVIn's drawing thread ------------------------------------------------------------------------------
constexpr float kLeft = 0.015f, kRight = 0.985f;  // the text stays between these
constexpr float kTop = 0.055f, kBottom = 0.885f;  // the street's line, highest and lowest
constexpr float kStreetSize = 0.030f;
constexpr float kRise = 1.079f;  // from a line's top down to its baseline, in font sizes (Segoe UI's, which the places are for)

struct Look {  // what a line's picture was made for
    char line[116];
    int font, shadow, size, x, y, wide, high;
};
struct Slot {
    Look look;
    uint32_t canvas;
    int width, height;  // the canvas
    float x, y;         // where it goes
    bool made;
};
Slot g_slots[kLines];
int g_failed = 0;  // pictures PengVIn refused, one after the other
constexpr int kGiveUp = 5;

void place(const pv::Surface* s, Slot& slot, const text::Font& font, float top, float size, float grey) {
    const Look& l = slot.look;
    const float k = l.size / 100.0f, over = k > 1 ? k - 1 : 0;  // larger text gets more room at both ends of the screen
    const float z = size * font.scale * k;
    const float street = kBottom + kRise * kStreetSize;  // the street's baseline: the others keep their distance from it
    const float base = street + (top + kRise * size - street) * font.larger * k - 0.0252f * over - (kBottom - kTop - 0.075f * over) * (100 - l.y) / 100.0f;
    const float width = font.width(l.line, z * l.high) / l.wide, room = kRight - kLeft - width;
    const float x = (l.x < 100 ? kLeft + (room > 0 ? room * l.x / 100.0f : 0) : kRight - width) * l.wide, y = roundf(base * l.high);
    const float dx = size * k * l.wide, dy = size * k * l.high;
    text::Shade shades[6];
    int n = 0;
    if (l.shadow == ShadowStrong) {
        shades[n++] = {0.075f * dx, 0.13f * dy, 0x90 / 255.0f};
        for (int i = 0; i < 4; ++i) shades[n++] = {(i & 1 ? 0.028f : -0.028f) * dx, (i & 2 ? 0.05f : -0.05f) * dy, 0xD0 / 255.0f};
    }
    if (l.shadow != ShadowOff) shades[n++] = {0.06f * dx, 0.07f * dy, 0xB0 / 255.0f};

    text::Picture p;
    slot.made = true;  // also when it fails: not again at each frame
    const bool drawn = text::draw(font, l.line, z * l.high, x - floorf(x), grey, shades, n, &p);
    if (slot.canvas && (!drawn || slot.width != p.width || slot.height != p.height)) {
        s->canvasDestroy(s->ctx, slot.canvas);
        slot.canvas = 0;
    }
    if (!drawn) return;
    if (!slot.canvas) slot.canvas = s->canvasCreate(s->ctx, p.width, p.height);
    slot.width = p.width;
    slot.height = p.height;
    slot.x = floorf(x) + p.left;
    slot.y = y + p.top;
    if (slot.canvas && !s->canvasUpdate(s->ctx, slot.canvas, p.rgba, (size_t)p.width * p.height * 4, p.width * 4)) {
        s->canvasDestroy(s->ctx, slot.canvas);
        slot.canvas = 0;
    }
    if (!slot.canvas) {
        slot.made = false;  // once more at the next frame
        if (++g_failed == kGiveUp) logf("PengVIn takes no pictures: its own font from now on");
    }
    p.clear();
}

void overlay(uintptr_t, const pv::Surface* s) {
    if (!s || s->size < sizeof(pv::Surface) || !(s->width >= 64 && s->width <= 32768) || !(s->height >= 64 && s->height <= 32768)) return;
    pthread_mutex_lock(&g_lock);
    const Shown now = g_shown;
    pthread_mutex_unlock(&g_lock);
    if (!now.at || milliseconds() - now.at > kOldMs) return;
    int font = g_font;
    if (!g_fonts[font].ok) font = g_fonts[ViceCity].ok ? ViceCity : Plain;
    const text::Font& f = g_fonts[font];
    static const struct { float down, size, grey; } kLine[kLines] = {{-0.032f, 0.020f, 1}, {0, kStreetSize, 1}, {0.036f, 0.020f, 0xE0 / 255.0f}};
    for (int i = 0; i < kLines; ++i) {
        const float alpha = now.alpha[i];
        if (alpha <= 0 || !now.line[i][0]) continue;
        Look look;
        memset(&look, 0, sizeof look);  // compared byte by byte
        if (f.tight && i != StreetLine) snprintf(look.line, sizeof look.line, "%.2s %s", now.line[i], now.line[i] + 2);  // "at ..." and "to ..."
        else snprintf(look.line, sizeof look.line, "%s", now.line[i]);
        look.font = font;
        look.shadow = g_shadow;
        look.size = g_size;
        look.x = g_x;
        look.y = g_y;
        look.wide = (int)s->width;
        look.high = (int)s->height;
        Slot& slot = g_slots[i];
        if (f.ok && g_failed < kGiveUp) {
            if (!slot.made || memcmp(&slot.look, &look, sizeof look)) {
                slot.look = look;
                place(s, slot, f, kBottom + kLine[i].down, kLine[i].size, kLine[i].grey);
            }
            if (!slot.canvas) continue;
            if (s->canvasDraw(s->ctx, slot.canvas, slot.x, slot.y, (float)slot.width, (float)slot.height, 1, 1, 1, alpha)) { g_failed = 0; continue; }
            slot.canvas = 0;  // PengVIn no longer has it: a new one at the next frame
            slot.made = false;
            if (++g_failed == kGiveUp) logf("PengVIn draws no pictures: its own font from now on");
            continue;
        }
        const float k = look.size / 100.0f, y = kBottom + kLine[i].down * k - (kBottom - kTop) * (100 - look.y) / 100.0f;
        const int side = look.x < 34 ? 0 : look.x < 67 ? 1 : 2;
        const float c = kLine[i].grey, scale = kLine[i].size * k * s->height / 16.0f, off = fmaxf(1, s->height / 720);
        const float x = (kLeft + (kRight - kLeft) * side / 2) * s->width;
        if (look.shadow != ShadowOff) s->text(s->ctx, x + off, y * s->height + off, utf8(look.line), scale, 0, 0, 0, alpha * 0.7f, side);
        s->text(s->ctx, x, y * s->height, utf8(look.line), scale, c, c, c, alpha, side);
    }
}

void shutdown(uintptr_t) {
    g_state = Nothing;
    show(Shown());
}

}  // namespace

extern "C" __attribute__((visibility("default"))) bool pengvin_mod_entry(const pv::Host* host, pv::Callbacks* callbacks) {
    if (!host || !callbacks || host->abi != pv::kAbi || host->size < sizeof(pv::Host) || callbacks->size < sizeof(pv::Callbacks)) return false;
    g_host = host;
    loadTable();
    loadFonts();
    addSettings();
    logf(VERSION " for PengVIn loaded (game %08X): %d names (%d from StreetNames.txt)", host->titleStamp, g_count, g_fromFile);
    if (g_font == OwnFont && !g_fonts[OwnFont].ok) logf("Own font file is chosen, but there is none in the mod's folder that can be read: Vice City instead");
    callbacks->tick = tick;
    callbacks->overlay = overlay;
    callbacks->shutdown = shutdown;
    return true;
}
