// Street Names 0.7.3: the street you're on, in the bottom right corner, GTA V style.
//
// How the game names streets: PATHFIND::GET_STREET_NAME_AT_COORD gives a road's code (the joaat of its key in
// common.rpf/data/levels/americas/locationnamelookups.meta, <RoadNames>), and that road's text key
// (STREET_..._NAME) names it in the game's text. The plugin has the game's 409 roads built in as <code> <text key
// hash> <name> (tools/make_table.py, then tools/table_to_inc.py); a StreetNames.txt next to the .asi overrides them.
//
// 1. Four times a second: the street (and at a junction the crossing street) at the player's spot. As in GTA V it
//    shows in the bottom right corner for a few seconds, then fades: when you get into a vehicle, and when the game
//    reveals its HUD (its INPUT_REVEAL_HUD action: d-pad down, or the key it's mapped to; menus and the phone take that
//    button for themselves, so they don't trigger it). StreetNames.ini trigger=dpad uses the raw d-pad instead (not
//    while the phone is out). With on_turn=1 (off by default) also when you turn onto another street in a vehicle. A moment without a street (a junction, a car park) keeps the last one for a while.
// 2. Optional (waypoint=1; off by default): the street your waypoint is on, above that ("to NW 3rd St"), with the street, and
//    for a few seconds after you set it. Nothing is drawn while the phone is out.
// 3. Optional (StreetNames.ini, [StreetNames] map_dots=1; off by default): on the map, a small blue marker where you
//    entered each street (the newest 16), and one on the waypoint, named with the street's text key, so hovering it
//    on the pause map shows the street's name.
// 4. StreetNames.log, next to this .asi: each new street, and codes the table doesn't have.
//
// Settings: StreetNames.ini and the ViceMenu and Kerosene pages. Remove StreetNames.asi from the mods folder to take it out (a plugin reload, Insert, or a
// restart removes its markers).
#include "natives.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "files.h"
#include "menu_switch.h"

namespace {

const wchar_t kIni[] = L"StreetNames.ini", kSection[] = L"StreetNames";
bool g_mapDots = false;    // StreetNames.ini [StreetNames] map_dots
bool g_rawDpad = false;    // StreetNames.ini [StreetNames] trigger=dpad
bool g_waypoint = false;   // StreetNames.ini [StreetNames] waypoint (1: also show the waypoint's street)
bool g_showWaypoint = false;  // a menu just switched it on: show it
bool g_onTurn = false;     // StreetNames.ini [StreetNames] on_turn (1: also show it when you turn onto another street)
bool g_showStreet = false;    // a menu just switched it on: show the street
HMODULE g_module = nullptr;
constexpr uint32_t kRevealHud = 0xCF8A4ECAu;  // joaat("INPUT_REVEAL_HUD")

constexpr uint64_t kStreetNative = 0x4B3E1B3FD14BEF8Dull;  // PATHFIND::GET_STREET_NAME_AT_COORD
constexpr int kMaxMarkers = 16;
constexpr DWORD kQueryMs = 250;
constexpr DWORD kHoldMs = 4000;  // how long the last street stays shown when the game gives none
constexpr DWORD kShowMs = 6000;  // how long the corner shows after getting in a vehicle or d-pad down
constexpr DWORD kTurnMs = 1000;  // this long on another street before it counts as turned onto
constexpr DWORD kFadeMs = 1000;  // its last second fades out
constexpr WORD kDpadDown = 0x0002;  // XINPUT_GAMEPAD_DPAD_DOWN

void logf(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    static FILE* f = files::open(L"StreetNames.log", L"a");  // stays open: opening it takes longer than writing to it
    if (f) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d  %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, line);
        fflush(f);
    }
    char tagged[540];
    snprintf(tagged, sizeof tagged, "[StreetNames] %s", line);
    logLine(tagged);
}

// ---- The table ------------------------------------------------------------------------------------------------
struct Street {
    uint32_t code, label;
    char name[64];
};
constexpr int kMaxStreets = 2048;
Street g_streets[kMaxStreets];
int g_count = 0;

struct BuiltInStreet {
    uint32_t code, label;
    const char* name;
};
const BuiltInStreet kBuiltInStreets[] = {
#include "streets.inc"
};
int g_fromFile = 0;

// The built-in names; lines of a StreetNames.txt replace or add single ones.
int loadTable() {
    for (const BuiltInStreet& b : kBuiltInStreets) {
        if (g_count >= kMaxStreets) break;
        Street& s = g_streets[g_count++];
        s.code = b.code;
        s.label = b.label;
        strncpy_s(s.name, b.name, _TRUNCATE);
    }
    FILE* f = files::open(L"StreetNames.txt", L"r");
    if (!f) return g_count;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        unsigned code = 0, label = 0;
        int used = 0;
        if (sscanf_s(line, "%x\t%x\t%n", &code, &label, &used) < 2 || used <= 0) continue;
        char* name = line + used;
        name[strcspn(name, "\r\n")] = 0;
        if (!code || !name[0]) continue;
        int i = 0;
        while (i < g_count && g_streets[i].code != code) ++i;
        if (i >= kMaxStreets) break;
        Street& s = g_streets[i];
        s.code = code;
        s.label = label;
        strncpy_s(s.name, name, _TRUNCATE);
        if (i == g_count) ++g_count;
        ++g_fromFile;
    }
    fclose(f);
    return g_count;
}

const Street* find(uint32_t code) {
    if (!code) return nullptr;
    for (int i = 0; i < g_count; ++i)
        if (g_streets[i].code == code) return &g_streets[i];
    return nullptr;
}

// A name to show: the table's, or the code when the table lacks it (logged once).
const char* nameOf(uint32_t code, char* buf, size_t cap) {
    if (const Street* s = find(code)) return s->name;
    static uint32_t told[64];
    static int nTold = 0;
    bool known = false;
    for (int i = 0; i < nTold; ++i) known |= told[i] == code;
    if (!known && nTold < 64) {
        told[nTold++] = code;
        logf("code 0x%08X isn't in the table", code);
    }
    snprintf(buf, cap, "street 0x%08X", code);
    return buf;
}

// ---- The game -------------------------------------------------------------------------------------------------
struct Answer {
    uint32_t street = 0, crossing = 0;
};

Answer streetAt(const Vector3& at) {
    // The game writes one cell into each; 32 bytes each leaves room if it writes more.
    alignas(16) uint64_t street[4] = {}, crossing[4] = {};
    PATHFIND::GET_STREET_NAME_AT_COORD(at, (Any)(uintptr_t)street, (Any)(uintptr_t)crossing);
    return {(uint32_t)street[0], (uint32_t)crossing[0]};
}

int g_markers[kMaxMarkers] = {};
int g_next = 0;
int g_waypointMarker = 0;

int namedMarker(const Vector3& at, uint32_t style, uint32_t code) {
    int id = mapMarkerAdd(at, style);
    const Street* s = find(code);
    if (id && s) mapMarkerName(id, s->label);
    return id;
}

void dropMarker(const Vector3& at, uint32_t code) {
    if (!g_mapDots) return;
    if (g_markers[g_next]) mapMarkerRemove(g_markers[g_next]);
    g_markers[g_next] = namedMarker(at, VH_MARKER_FRIENDLY, code);
    g_next = (g_next + 1) % kMaxMarkers;
}

// ---- Drawing --------------------------------------------------------------------------------------------------
// alpha 0..1 scales the colour's own alpha (and the shadow's).
void drawShadowed(const char* text, float y, float size, uint32_t rgba, float alpha) {
    const float x = 0.985f;
    uint32_t a = (uint32_t)((rgba & 0xFF) * alpha), sa = (uint32_t)(0xB0 * alpha);
    if (!a) return;
    drawText(text, x + size * 0.06f, y + size * 0.07f, size, sa, 2);
    drawText(text, x, y, size, (rgba & 0xFFFFFF00u) | a, 2);
}

// The player has the phone out (on foot or in a vehicle).
bool phoneOut() {
    Ped me = PLAYER::PLAYER_PED_ID();
    return me.valid() && (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, TRUE) || PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE));
}

// 1 while shown, fading to 0 over its last kFadeMs, 0 after.
float shownAlpha(DWORD until, DWORD now) {
    if (!until || (int)(until - now) <= 0) return 0.0f;
    DWORD left = until - now;
    return left >= kFadeMs ? 1.0f : (float)left / kFadeMs;
}

// Turning onto another street. Driving through a junction the game can name the other street for a moment, or for as long
// as you wait there: the street you were on is the crossing then. So it counts once that's behind you, for kTurnMs.
struct Turn {
    uint32_t last = 0, next = 0;
    DWORD since = 0;
    bool update(uint32_t street, uint32_t crossing, DWORD now) {
        if (!street || street == last || (last && crossing == last)) { next = 0; return false; }
        if (!last) { last = street; return false; }  // the first one since the start
        if (street != next) { next = street; since = now; return false; }
        if (now - since < kTurnMs) return false;
        last = street;
        next = 0;
        return true;
    }
};

void readSwitches() {
    g_waypoint = _wtoi(files::iniText(kIni, kSection, L"waypoint", L"0").c_str()) != 0;
    g_onTurn = _wtoi(files::iniText(kIni, kSection, L"on_turn", L"0").c_str()) != 0;
    WIN32_FILE_ATTRIBUTE_DATA there;  // a file from an older version: add the new line, so it can be found there
    if (files::info(kIni, &there) && files::iniText(kIni, kSection, L"on_turn", L"").empty()) files::iniWrite(kIni, kSection, L"on_turn", L"0");
}

void scriptMain() {
    int n = loadTable();
    WIN32_FILE_ATTRIBUTE_DATA there;
    if (!files::info(kIni, &there)) {  // the first time: a settings file to change
        if (FILE* f = files::open(kIni, L"w")) {
            fputs("; Street Names. Change a line, save, and restart the game.\n"
                  "[StreetNames]\n"
                  "; waypoint: 1 = also show the street your waypoint is on (also a switch in ViceMenu and Kerosene)\n"
                  "waypoint=0\n"
                  "; on_turn: 1 = also show the name when you turn onto another street in a vehicle (also a switch in ViceMenu and Kerosene)\n"
                  "on_turn=0\n"
                  "; map_dots: 1 = a named marker on the map where you entered each street\n"
                  "map_dots=0\n"
                  "; trigger: game = shows with the game's HUD. dpad = shows on d-pad down\n"
                  "trigger=game\n", f);
            fclose(f);
        }
    }
    g_mapDots = _wtoi(files::iniText(kIni, kSection, L"map_dots", L"0").c_str()) != 0;
    g_rawDpad = _wcsicmp(files::iniText(kIni, kSection, L"trigger", L"game").c_str(), L"dpad") == 0;
    readSwitches();
    logf("0.7.3 loaded (ViceHook %06X, game %u): %d streets (%d from StreetNames.txt)", getHookVersion(), getGameVersion(), n, g_fromFile);
    if (!nativeExists(kStreetNative)) {
        logf("this game has no GET_STREET_NAME_AT_COORD: nothing to do");
        showNotification("Street Names: the street native isn't in this game");
        for (;;) WAIT(1000);
    }
    showNotification(g_rawDpad ? "Street Names 0.7.3: on (shows on d-pad down)" : "Street Names 0.7.3: on (shows with the game's HUD)");
    logf("map dots: %s; trigger: %s (StreetNames.ini)", g_mapDots ? "on" : "off", g_rawDpad ? "raw d-pad" : "the game's reveal-HUD action");

    logf("ViceMenu page: %s", menuSwitchAdd(g_module) ? "added" : "this ViceHook has no menu pages");
    Answer mine, shown;
    DWORD lastQuery = 0, lastSeen = 0;
    bool lastHaveWay = false;
    Vector3 lastWayAt;
    uint32_t lastMarked = 0, wayStreet = 0;
    Turn turn;
    char streetLine[96] = "", crossLine[112] = "", wayLine[112] = "";
    DWORD showUntil = 0, wayUntil = 0;
    bool wasSeated = false, wasDown = false, wasPhone = false, wayWaits = false;

    for (;;) {
        DWORD now = GetTickCount();
        if (now - lastQuery >= kQueryMs) {
            lastQuery = now;
            Ped me = PLAYER::PLAYER_PED_ID();
            if (me.valid()) {
                Vector3 at = ENTITY::GET_ENTITY_COORDS(me, TRUE);
                mine = streetAt(at);
                bool seated = PED::IS_PED_SITTING_IN_ANY_VEHICLE(me) != 0;
                if (seated && !wasSeated) showUntil = now + kShowMs;  // just got in
                wasSeated = seated;
                if (turn.update(mine.street, mine.crossing, now) && seated && g_onTurn) {
                    showUntil = now + kShowMs;
                    char b[32];
                    logf("turned onto %s: shown", nameOf(mine.street, b, sizeof b));
                }
                // At a junction the game may give only the crossing: then that's the street.
                Answer a = mine;
                if (!a.street && a.crossing) a = {a.crossing, 0};
                if (a.street) {
                    if (a.street != shown.street || a.crossing != shown.crossing) {
                        char b1[32], b2[32];
                        if (a.street != shown.street)
                            logf("on %s (0x%08X) at %.1f, %.1f, %.1f", nameOf(a.street, b1, sizeof b1), a.street, at.x,
                                 at.y, at.z);
                        snprintf(streetLine, sizeof streetLine, "%s", nameOf(a.street, b1, sizeof b1));
                        if (a.crossing)
                            snprintf(crossLine, sizeof crossLine, "at %s", nameOf(a.crossing, b2, sizeof b2));
                        else
                            crossLine[0] = 0;
                        shown = a;
                    }
                    if (a.street != lastMarked) {
                        dropMarker(at, a.street);
                        lastMarked = a.street;
                    }
                    lastSeen = now;
                } else if (shown.street && now - lastSeen > kHoldMs) {
                    shown = {};
                    lastMarked = 0;  // back on the same street later: a new marker
                    streetLine[0] = crossLine[0] = 0;
                }
            }
            bool haveWay = HUD::IS_WAYPOINT_ACTIVE() != 0;
            if (haveWay) {
                Vector3 w = MAP::_GET_WAYPOINT_COORDS();
                if (!lastHaveWay || w.x != lastWayAt.x || w.y != lastWayAt.y) {
                    Answer wa = streetAt(w);
                    wayStreet = wa.street ? wa.street : wa.crossing;
                    char b[32];
                    if (wayStreet)
                        snprintf(wayLine, sizeof wayLine, "to %s", nameOf(wayStreet, b, sizeof b));
                    else
                        wayLine[0] = 0;  // not on a street: nothing to show
                    logf("waypoint: %s (0x%08X / 0x%08X) at %.1f, %.1f, %.1f", wayLine[0] ? wayLine + 3 : "no street",
                         wa.street, wa.crossing, w.x, w.y, w.z);
                    if (g_waypointMarker) mapMarkerRemove(g_waypointMarker);
                    g_waypointMarker = wayStreet && g_mapDots ? namedMarker(w, VH_MARKER_OBJECTIVE, wayStreet) : 0;
                    lastWayAt = w;
                    wayUntil = now + kShowMs;
                }
            } else if (lastHaveWay) {
                if (g_waypointMarker) mapMarkerRemove(g_waypointMarker);
                g_waypointMarker = 0;
                wayLine[0] = 0;
            }
            lastHaveWay = haveWay;
        }
        if (g_rawDpad) {
            VhPad pad;
            bool down = getPadState(&pad) && (pad.buttons & kDpadDown);
            if (down && !wasDown && !phoneOut()) showUntil = now + kShowMs;  // on the phone, the d-pad is the phone's
            wasDown = down;
        } else if (PAD::IS_CONTROL_JUST_PRESSED(0, kRevealHud)) {  // the game's own "reveal HUD"
            showUntil = now + kShowMs;
            static int told = 0;
            if (told < 5) { ++told; logf("the game's reveal-HUD action fired: showing the street"); }
        }
        // The phone sits in the same corner: nothing is drawn while it's out. A waypoint set on it shows afterwards.
        const bool phone = phoneOut();
        if (phone != wasPhone) {
            static int told = 0;
            if (told < 6) { ++told; logf(phone ? "phone out: hidden" : "phone away"); }
            wasPhone = phone;
        }
        if (phone) {
            if (shownAlpha(wayUntil, now) > 0) wayWaits = true;
            showUntil = wayUntil = 0;
            WAIT(0);
            continue;
        }
        if (g_showWaypoint) { g_showWaypoint = false; showUntil = wayUntil = now + kShowMs; }
        if (g_showStreet) { g_showStreet = false; showUntil = now + kShowMs; }
        if (wayWaits) { wayWaits = false; wayUntil = now + kShowMs; }
        float a = shownAlpha(showUntil, now);
        float aw = a > shownAlpha(wayUntil, now) ? a : shownAlpha(wayUntil, now);
        float y = 0.885f;
        if (g_waypoint && wayLine[0] && aw > 0) drawShadowed(wayLine, y - 0.032f, 0.020f, 0xFFFFFFFFu, aw);
        if (a > 0) {
            if (streetLine[0]) drawShadowed(streetLine, y, 0.030f, 0xFFFFFFFFu, a);
            if (crossLine[0]) drawShadowed(crossLine, y + 0.036f, 0.020f, 0xE0E0E0FFu, a);
        }
        WAIT(0);
    }
}

}  // namespace

// ---- The switches in ViceMenu and Kerosene --------------------------------------------------------------------------
namespace {
void readOnce() {  // Kerosene can ask before the script starts
    static bool read = false;
    if (!read) { read = true; readSwitches(); }
}
void saveSwitch(const wchar_t* key, const char* name, bool on) {
    if (!files::iniWrite(kIni, kSection, key, on ? L"1" : L"0")) {
        logf("couldn't save StreetNames.ini (error %lu)", GetLastError());
        showNotification("Street Names: couldn't save the setting (read-only folder?). It counts until you close the game.");
    }
    logf("%s: %s (menu)", name, on ? "on" : "off");
}
bool waypointGet() { readOnce(); return g_waypoint; }
void waypointSet(bool on) { readOnce(); g_waypoint = g_showWaypoint = on; saveSwitch(L"waypoint", "waypoint street", on); }
bool onTurnGet() { readOnce(); return g_onTurn; }
void onTurnSet(bool on) { readOnce(); g_onTurn = g_showStreet = on; saveSwitch(L"on_turn", "show on a new street", on); }
}  // namespace

const MenuMod kMenuMod = {"io.github.darthpotato.streetnames", "Street Names", "0.7.3"};
const MenuSwitch kMenuSwitches[] = {
    {"Waypoint street", "On: also shows the street your waypoint is on.", waypointGet, waypointSet},
    {"Show on a new street", "On: also shows the name when you turn onto another street in a vehicle.", onTurnGet, onTurnSet},
};
const int kMenuSwitchCount = (int)(sizeof kMenuSwitches / sizeof *kMenuSwitches);

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        // ViceHook loads a copy from %TEMP%, but GetModuleFileName gives the mods folder's path.
        files::init(module);
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
    }
    return TRUE;
}
