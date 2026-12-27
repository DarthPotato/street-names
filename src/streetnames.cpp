// Street Names 0.8.2: the street you're on, in the bottom right corner, GTA V style.
//
// How the game names streets: PATHFIND::GET_STREET_NAME_AT_COORD gives a road's code (the joaat of its key in
// common.rpf/data/levels/americas/locationnamelookups.meta, <RoadNames>), and that road's text key
// (STREET_..._NAME) names it in the game's text. The plugin has the game's 409 roads and 66 waters built in as <code> <text key
// hash> <name> (tools/make_table.py, then tools/table_to_inc.py); a StreetNames.txt next to the .asi overrides them. Some
// codes have no name anywhere in the game: those count as no street, and are only logged.
// Rivers, lakes, bays and the ocean have codes too, but the native never gives them: the plugin finds the water you're
// swimming in or boating on from the outlines the game's own map has (waters.h). It then takes the street's place.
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
// 5. The font, its shadow and the spot on the screen are settings. Fonts: fonts.h.
//
// Settings: StreetNames.ini and the ViceMenu and Kerosene pages. Remove StreetNames.asi from the mods folder to take it out (a plugin reload, Insert, or a
// restart removes its markers).
#include "natives.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "files.h"
#include "fonts.h"
#include "menu_switch.h"
#include "waters.h"

namespace {

const wchar_t kIni[] = L"StreetNames.ini", kSection[] = L"StreetNames";
bool g_mapDots = false;    // StreetNames.ini [StreetNames] map_dots
bool g_rawDpad = false;    // StreetNames.ini [StreetNames] trigger=dpad
bool g_waypoint = false;   // StreetNames.ini [StreetNames] waypoint (1: also show the waypoint's street)
bool g_showWaypoint = false;  // a menu just switched it on: show it
bool g_onTurn = false;     // StreetNames.ini [StreetNames] on_turn (1: also show it when you turn onto another street)
bool g_showStreet = false;    // a menu just changed something: show the street
int g_font = 0;            // StreetNames.ini [StreetNames] font: fonts::kChoices' index, or fonts::kCount: g_ownFont
std::wstring g_ownFont;    // a font= that isn't one of those: a font file or any family in Windows
bool g_fontChanged = true;  // make it in the loop
int g_shadow = 1;          // StreetNames.ini [StreetNames] shadow: kShadows' index
int g_x = 100, g_y = 100;  // StreetNames.ini [StreetNames] x and y: 0 left and top, 100 right and bottom
int g_size = 100;          // StreetNames.ini [StreetNames] size: percent, kSmallest to kLargest
constexpr int kSmallest = 50, kLargest = 200;
bool g_placeMoved = false;  // a menu moved or resized it: saved once it stays put, not at each step
DWORD g_placeChanged = 0;   // when it last did
const char* const kShadows[] = {"Off", "Normal", "Strong"};
constexpr int kShadowCount = 3;
HMODULE g_module = nullptr;
constexpr uint32_t kRevealHud = 0xCF8A4ECAu;  // joaat("INPUT_REVEAL_HUD")

constexpr uint64_t kStreetNative = 0x4B3E1B3FD14BEF8Dull;  // PATHFIND::GET_STREET_NAME_AT_COORD
constexpr int kMaxMarkers = 16;
constexpr DWORD kQueryMs = 250;
constexpr DWORD kHoldMs = 4000;  // how long the last street stays shown when the game gives none
constexpr DWORD kShowMs = 6000;  // how long the corner shows after getting in a vehicle or d-pad down
constexpr DWORD kTurnMs = 1000;  // this long on another street before it counts as turned onto
constexpr DWORD kFadeMs = 1000;  // its last second fades out
constexpr DWORD kSaveMs = 1000;  // the place is saved this long after its last change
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

// On the screen, unless Kerosene's clean recording mode is on or the mod is off there.
void tell(const char* text) {
    if (!kerooff::quiet()) showNotification(text);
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

// One line of StreetNames.txt: code, tab, label, tab, name in UTF-8. Exactly that, or a damaged line would put rubbish in a good name's place.
bool parseLine(char* line, uint32_t* code, uint32_t* label, char** name) {
    for (uint32_t* n : {code, label}) {
        const size_t digits = strspn(line, "0123456789abcdefABCDEF");
        if (!digits || digits > 8 || line[digits] != '\t') return false;
        *n = strtoul(line, nullptr, 16);
        line += digits + 1;
    }
    line[strcspn(line, "\r\n")] = 0;
    *name = line;
    return *code && *line && !strchr(line, '\t') && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, line, -1, nullptr, 0) > 0;
}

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
    char line[255 + 2];  // as long as a line may be, its end and a zero
    bool rest = false;  // still in a line that didn't fit
    for (int lines = 0; lines < 50000 && fgets(line, sizeof line, f); ++lines) {  // a file for this has about 500: a huge one mustn't stop the game
        if (!lines && !strncmp(line, "\xEF\xBB\xBF", 3)) memmove(line, line + 3, strlen(line + 3) + 1);  // an editor's mark for UTF-8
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
    return g_count;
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

// The code when it has a name, else 0: the game also has codes for roads and waters it never names (logged once each).
uint32_t named(uint32_t code, const Vector3& at) {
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

// ---- The game -------------------------------------------------------------------------------------------------
struct Answer {
    uint32_t street = 0, crossing = 0;
};

Answer streetAt(const Vector3& at) {
    // The game writes one cell into each; 32 bytes each leaves room if it writes more.
    alignas(16) uint64_t street[4] = {}, crossing[4] = {};
    PATHFIND::GET_STREET_NAME_AT_COORD(at, (Any)(uintptr_t)street, (Any)(uintptr_t)crossing);
    return {named((uint32_t)street[0], at), named((uint32_t)crossing[0], at)};
}

// The named water the player is on, 0: none. Swimming or in a boat it goes before a road nearby (a bridge overhead, a quay);
// wading, and in anything else that's in the water, only where there's NO ROAD.
uint32_t waterOf(Ped me, bool seated, const Vector3& at, bool noRoad, DWORD now) {
    static bool wet = false;  // a boat is out of the water for a moment on each wave
    static DWORD wetAt = 0;
    Entity what = me;
    bool boat = false;
    if (seated) {
        what = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
        // GET_ENTITY_MODEL and IS_THIS_MODEL_A_BOAT with the game's whole 64-bit model key: natives.h cuts it to 32.
        boat = what.valid() && vh::invoke<BOOL>(0xA48BC4EA86630383ull, vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, what));
    }
    if (!what.valid()) return 0;
    if (ENTITY::IS_ENTITY_IN_WATER(what)) { wet = true; wetAt = now; }
    else if (!boat || !wet || now - wetAt >= kHoldMs) { wet = false; return 0; }
    if (!noRoad && !boat && (seated || !PED::IS_PED_SWIMMING(me))) return 0;
    const uint32_t code = waters::at(at.x, at.y);
    return find(code) ? code : 0;
}

int g_markers[kMaxMarkers] = {};
int g_next = 0;
int g_waypointMarker = 0;

int namedMarker(const Vector3& at, uint32_t style, uint32_t code) {
    int id = mapMarkerAdd(at, style);
    const Street* s = find(code);
    if (id && s && s->label) mapMarkerName(id, s->label);
    return id;
}

void dropMarker(const Vector3& at, uint32_t code) {
    if (!g_mapDots) return;
    if (g_markers[g_next]) mapMarkerRemove(g_markers[g_next]);
    g_markers[g_next] = namedMarker(at, VH_MARKER_FRIENDLY, code);
    g_next = (g_next + 1) % kMaxMarkers;
}

// ---- Drawing --------------------------------------------------------------------------------------------------
fonts::Face g_face;
constexpr float kLeft = 0.015f, kRight = 0.985f;  // the text stays between these
constexpr float kTop = 0.055f, kBottom = 0.885f;  // the street's line, highest and lowest
constexpr float kStreetSize = 0.030f;

// What was said about the font at the start. A message stays for 4.5 s and the save is still fading in then, so it's said
// once more, with the first name shown kAgainMs or later.
std::string g_again;
constexpr DWORD kAgainMs = 15000;

// The font the settings ask for. A font that can't be had is said, and Plain drawn.
void makeFont() {
    static bool first = true;
    const bool atStart = first;
    first = false;
    g_again.clear();  // another font since: no longer true
    const auto say = [&](const std::string& text) {
        logf("%s", text.c_str());
        tell(text.c_str());
        if (atStart) g_again = text;
    };
    const bool own = g_font >= fonts::kCount;
    const fonts::Choice& c = fonts::kChoices[own ? fonts::kPlain : g_font];
    const std::wstring name = own ? g_ownFont : g_font == fonts::kViceCity ? fonts::bundled(g_module) : g_font == fonts::kSignPainter ? fonts::signPainter() : c.family ? c.family : L"";
    const std::string shown = own ? fonts::utf8(g_ownFont) : c.name;
    const bool made = fonts::make(name, c, &g_face);
    if (g_font == fonts::kViceCity && !made) {  // on the screen too: it looks as if the update did nothing
        const char* why = !fonts::api().createFont ? "needs ViceHook 0.15 or newer. Kerosene 0.14 or newer brings it" :
                          name.empty() ? "couldn't be written next to StreetNames.asi" : "can't be read";
        say(std::string("Street Names: the new font ") + why + ". Until then: Plain.");
    }
    if (made || g_font == fonts::kViceCity || g_font == fonts::kPlain) {
        logf("font: %s%s%s (x%.2f)", shown.c_str(), g_font == fonts::kSignPainter ? ", from " : "",
             g_font == fonts::kSignPainter ? fonts::utf8(name).c_str() : "", g_face.scale);
        return;
    }
    DWRITE_FONT_METRICS m;
    std::string why;
    if (g_font == fonts::kSignPainter && name.empty()) why = "Street Names: SignPainter isn't on this PC. Put its font file next to StreetNames.asi and choose it again.";
    else if (!fonts::api().createFont && (fonts::isFile(name) || fonts::installed(name.c_str(), 400, &m))) why = "Street Names: the font " + shown + " needs ViceHook 0.15 or newer.";
    else why = "Street Names: the font " + shown + " isn't on this PC or can't be read.";
    say(why);
}

// How wide it's drawn, in 0..1 of the window. Kept for a second (the window can change its size). SLOT: which line.
float widthOf(int slot, const char* text, float size) {
    static struct { char text[112]; int font; float size, width; DWORD at; } kept[3] = {};
    auto& k = kept[slot];
    const DWORD now = GetTickCount();
    if (k.width <= 0 || k.font != g_face.id || k.size != size || now - k.at > 1000 || strcmp(k.text, text)) {
        strncpy_s(k.text, text, _TRUNCATE);
        k.font = g_face.id;
        k.size = size;
        k.at = now;
        k.width = g_face.id && fonts::api().getTextWidthFont ? fonts::api().getTextWidthFont(text, size, g_face.id) : getTextWidth(text, size);
    }
    return k.width;
}

void drawOnce(const char* text, float x, float y, float size, uint32_t rgba, int align) {
    if (g_face.id) fonts::api().drawTextFont(text, x, y, size, rgba, align, g_face.id);
    else drawText(text, x, y, size, rgba, align);
}

// TOP and SIZE are for Plain in the bottom right corner; the settings move and scale from there. alpha 0..1
// scales the colour's own alpha (and the shadow's).
void drawShadowed(int slot, const char* text, float top, float size, uint32_t rgba, float alpha) {
    const uint32_t a = (uint32_t)((rgba & 0xFF) * alpha);
    if (!a || !text[0]) return;
    std::string wider;
    if (g_face.tight && slot != 1) text = (wider = text).insert(2, 1, ' ').c_str();  // "at ..." and "to ..."
    const float k = g_size / 100.0f, over = k > 1 ? k - 1 : 0;  // larger text gets more room at both ends of the screen
    const float z = size * g_face.scale * k;
    const float street = kBottom + fonts::Face().rise * kStreetSize;  // the street's baseline: the others keep their distance from it
    const float base = street + (top + fonts::Face().rise * size - street) * g_face.larger * k - 0.0252f * over;
    const float y = base - g_face.rise * z - (kBottom - kTop - 0.075f * over) * (100 - g_y) / 100.0f;
    float x = kRight;
    int align = 2;
    if (g_x < 100) {  // in between, the space left over is split, so a long name never leaves the screen
        const float room = kRight - kLeft - widthOf(slot, text, z);
        x = kLeft + (room > 0 ? room * g_x / 100.0f : 0);
        align = 0;
    }
    const float d = size * k;  // the same for every font, however much it's scaled
    const auto dark = [&](float dx, float dy, uint32_t strength) { drawOnce(text, x + d * dx, y + d * dy, z, (uint32_t)(strength * alpha), align); };
    if (g_shadow == 2) {  // an outline (x is in widths: 9/16 of a height), and the shadow further out
        dark(0.075f, 0.13f, 0x90);
        for (int i = 0; i < 4; ++i) dark(i & 1 ? 0.028f : -0.028f, i & 2 ? 0.05f : -0.05f, 0xD0);
    }
    if (g_shadow) dark(0.06f, 0.07f, 0xB0);
    drawOnce(text, x, y, z, (rgba & 0xFFFFFF00u) | a, align);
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

const char* const* fontNames(int* count) {  // for the menus: the choices, and the player's own when font= has one
    static const char* names[fonts::kCount + 1];
    static std::string own;
    for (int i = 0; i < fonts::kCount; ++i) names[i] = fonts::kChoices[i].name;
    if (own.empty()) own = fonts::utf8(g_ownFont);
    names[fonts::kCount] = own.c_str();
    *count = fonts::kCount + !own.empty();
    return names;
}

int percent(const wchar_t* key, int least, int most) {
    const std::wstring t = files::iniText(kIni, kSection, key, L"100");
    const int v = t.empty() ? 100 : _wtoi(t.c_str());
    return v < least ? least : v > most ? most : v;
}

// Windows reads and writes a settings file in the PC's own code page, or in UTF-16. Saved as UTF-8 by an editor, a font's name with an accent
// or in another alphabet comes out as rubbish, and with the editor's mark in front of it even the first [section] isn't found. Such a file
// is made UTF-16, with everything that's in it. Any other file is left alone.
void fromUtf8() {
    std::string all;
    FILE* f = files::open(kIni, L"rb");
    if (!f) return;
    char piece[4096];
    for (size_t n; all.size() < 65536 && (n = fread(piece, 1, sizeof piece, f)) > 0;) all.append(piece, n);
    const bool whole = feof(f) && !ferror(f);
    fclose(f);
    const bool mark = !all.compare(0, 3, "\xEF\xBB\xBF");
    if (!whole || all.find('\0') != std::string::npos || (!mark && std::none_of(all.begin(), all.end(), [](char c) { return c & 0x80; }))) return;
    all.erase(0, mark ? 3 : 0);
    if (all.empty()) return;
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, all.data(), (int)all.size(), nullptr, 0);
    if (n <= 0) return;  // not UTF-8: the PC's own code page
    std::wstring wide(n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, all.data(), (int)all.size(), &wide[0], n);
    wide.insert(0, 1, L'\xFEFF');
    const std::wstring name = std::wstring(kIni) + L".new";
    f = files::open(name.c_str(), L"wb");
    if (!f) return;
    const bool written = fwrite(wide.data(), sizeof(wchar_t), wide.size(), f) == wide.size();
    const bool ok = fclose(f) == 0 && written && MoveFileExW(files::path(name.c_str()).c_str(), files::path(kIni).c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(files::path(name.c_str()).c_str());
    logf(ok ? "StreetNames.ini was UTF-8: saved as UTF-16, which Windows can read" : "StreetNames.ini is UTF-8 and couldn't be changed: letters with accents may be wrong");
}

void readSettings() {  // once: Kerosene can ask before the script starts
    static bool read = false;
    if (read) return;
    read = true;
    fromUtf8();
    const auto text = [](const wchar_t* key, const wchar_t* otherwise) { return files::iniText(kIni, kSection, key, otherwise); };
    g_waypoint = _wtoi(text(L"waypoint", L"0").c_str()) != 0;
    g_onTurn = _wtoi(text(L"on_turn", L"0").c_str()) != 0;
    g_x = percent(L"x", 0, 100);
    g_y = percent(L"y", 0, 100);
    g_size = percent(L"size", kSmallest, kLargest);
    const std::string shadow = fonts::utf8(text(L"shadow", L"normal"));
    for (int i = 0; i < kShadowCount; ++i)
        if (!_stricmp(shadow.c_str(), kShadows[i])) g_shadow = i;
    const std::wstring font = text(L"font", L"default");
    g_font = font.empty() || !_wcsicmp(font.c_str(), L"default") ? fonts::kViceCity : fonts::kCount;
    for (int i = 0; i < fonts::kCount; ++i)
        if (!_stricmp(fonts::utf8(font).c_str(), fonts::kChoices[i].name)) g_font = i;
    if (g_font == fonts::kCount) g_ownFont = font;
    WIN32_FILE_ATTRIBUTE_DATA there;  // a file from an older version: add the new lines, so they can be found there
    if (!files::info(kIni, &there)) return;
    const wchar_t* const added[][2] = {{L"on_turn", L"0"}, {L"font", L"Vice City"}, {L"size", L"100"}, {L"shadow", L"normal"}, {L"x", L"100"}, {L"y", L"100"}};
    for (const auto& line : added)
        if (text(line[0], L"").empty()) files::iniWrite(kIni, kSection, line[0], line[1]);
}

void save(const wchar_t* key, const wchar_t* value) {
    if (!files::iniWrite(kIni, kSection, key, value)) {
        logf("couldn't save StreetNames.ini (error %lu)", GetLastError());
        tell("Street Names: couldn't save the setting (read-only folder?). It counts until you close the game.");
    }
}

void savePlace() {
    if (!g_placeMoved) return;
    g_placeMoved = false;
    save(L"x", std::to_wstring(g_x).c_str());
    save(L"y", std::to_wstring(g_y).c_str());
    save(L"size", std::to_wstring(g_size).c_str());
    logf("place: %d, %d, size %d (menu)", g_x, g_y, g_size);
}

// Switched off in Kerosene (kerosene_off.h): nothing on the screen or the map until it's on again.
bool switchedOff() {
    static bool was = false;
    const bool off = kerooff::now();
    if (off != was) {
        was = off;
        logf("switched %s in Kerosene", off ? "off" : "on");
        for (int& id : g_markers) { if (off && id) mapMarkerRemove(id); id = off ? 0 : id; }
        if (off && g_waypointMarker) mapMarkerRemove(g_waypointMarker);
        if (off) g_waypointMarker = 0;
    }
    return off;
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
                  "trigger=game\n"
                  "; font: Vice City (the default), Plain, SignPainter (needs its font file next to StreetNames.asi), Segoe Script,\n"
                  "; Segoe Print, Ink Free, Gabriola, Comic Sans, Franklin Gothic, Bahnschrift, Impact or Georgia (also in ViceMenu and Kerosene).\n"
                  "; Or any other font in Windows by its name, or a font file next to StreetNames.asi (MyFont.ttf)\n"
                  "font=Vice City\n"
                  "; size: 50 to 200, in percent (also in ViceMenu and Kerosene)\n"
                  "size=100\n"
                  "; shadow: off, normal or strong (also in ViceMenu and Kerosene)\n"
                  "shadow=normal\n"
                  "; x and y: where it is on the screen, 0 to 100. x: 0 = left, 100 = right. y: 0 = top, 100 = bottom\n"
                  "x=100\n"
                  "y=100\n", f);
            fclose(f);
        }
    }
    readSettings();
    g_mapDots = _wtoi(files::iniText(kIni, kSection, L"map_dots", L"0").c_str()) != 0;
    g_rawDpad = _wcsicmp(files::iniText(kIni, kSection, L"trigger", L"game").c_str(), L"dpad") == 0;
    logf("0.8.2 loaded (ViceHook %06X, game %u): %d names (%d from StreetNames.txt)", getHookVersion(), getGameVersion(), n, g_fromFile);
    if (!nativeExists(kStreetNative)) {
        logf("this game has no GET_STREET_NAME_AT_COORD: nothing to do");
        showNotification("Street Names: the street native isn't in this game");
        for (;;) WAIT(1000);
    }
    kerooff::now();  // off already?
    tell(g_rawDpad ? "Street Names 0.8.2: on (shows on d-pad down)" : "Street Names 0.8.2: on (shows with the game's HUD)");
    logf("map dots: %s; trigger: %s (StreetNames.ini)", g_mapDots ? "on" : "off", g_rawDpad ? "raw d-pad" : "the game's reveal-HUD action");

    logf("ViceMenu page: %s", menuAdd(g_module) ? "added" : "this ViceHook has no menu pages");
    Answer mine, shown;
    const DWORD started = GetTickCount();
    DWORD lastQuery = 0, lastSeen = 0;
    bool lastHaveWay = false;
    Vector3 lastWayAt;
    uint32_t lastMarked = 0, wayStreet = 0;
    Turn turn;
    Ped who = {};  // the player at the last look
    char streetLine[96] = "", crossLine[112] = "", wayLine[112] = "";
    bool sample = false;  // a setting changed where there's no street: something to look at
    DWORD showUntil = 0, wayUntil = 0;
    bool wasSeated = false, wasDown = false, wasPhone = false, wayWaits = false;

    for (;;) {
        if (switchedOff()) {
            if (g_placeMoved && GetTickCount() - g_placeChanged >= kSaveMs) savePlace();  // ViceMenu's page still works
            showUntil = wayUntil = 0;
            turn = {};
            who = {};
            sample = false;
            wasSeated = wayWaits = g_showStreet = g_showWaypoint = lastHaveWay = false;
            shown = {};
            lastMarked = 0;
            streetLine[0] = crossLine[0] = wayLine[0] = 0;
            WAIT(250);
            continue;
        }
        DWORD now = GetTickCount();
        if (now - lastQuery >= kQueryMs) {
            lastQuery = now;
            Ped me = PLAYER::PLAYER_PED_ID();
            if (!(me == who)) {  // a load, or another character: a new start, perhaps in a car already
                who = me;
                wasSeated = false;
                turn = {};
                shown = {};
                lastMarked = 0;
                streetLine[0] = crossLine[0] = 0;
            }
            if (me.valid()) {
                Vector3 at = ENTITY::GET_ENTITY_COORDS(me, TRUE);
                mine = streetAt(at);
                bool seated = PED::IS_PED_SITTING_IN_ANY_VEHICLE(me) != 0;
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
                        if (a.street != shown.street)
                            logf("on %s (0x%08X) at %.1f, %.1f, %.1f", nameOf(a.street), a.street, at.x, at.y, at.z);
                        snprintf(streetLine, sizeof streetLine, "%s", nameOf(a.street));
                        if (a.crossing)
                            snprintf(crossLine, sizeof crossLine, "at %s", nameOf(a.crossing));
                        else
                            crossLine[0] = 0;
                        shown = a;
                    }
                    if (a.street != lastMarked) {
                        dropMarker(at, a.street);
                        lastMarked = a.street;
                    }
                    lastSeen = now;
                }
            }
            if (shown.street && now - lastSeen > kHoldMs) {
                shown = {};
                lastMarked = 0;  // back on the same street later: a new marker
                streetLine[0] = crossLine[0] = 0;
            }
            bool haveWay = HUD::IS_WAYPOINT_ACTIVE() != 0;
            if (haveWay) {
                Vector3 w = MAP::_GET_WAYPOINT_COORDS();
                if (!lastHaveWay || w.x != lastWayAt.x || w.y != lastWayAt.y) {
                    Answer wa = streetAt(w);
                    wayStreet = wa.street ? wa.street : wa.crossing;
                    if (wayStreet)
                        snprintf(wayLine, sizeof wayLine, "to %s", nameOf(wayStreet));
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
        if (g_fontChanged) { g_fontChanged = false; makeFont(); }
        if (g_placeMoved && now - g_placeChanged >= kSaveMs) savePlace();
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
        if (g_showStreet) { g_showStreet = false; showUntil = now + kShowMs; sample = true; }
        if (wayWaits) { wayWaits = false; wayUntil = now + kShowMs; }
        float a = shownAlpha(showUntil, now);
        if (a <= 0) sample = false;
        if (kerooff::g_clean) { WAIT(0); continue; }  // Kerosene's clean recording mode
        float aw = a > shownAlpha(wayUntil, now) ? a : shownAlpha(wayUntil, now);
        const float y = kBottom;
        if (g_waypoint && aw > 0) drawShadowed(0, wayLine, y - 0.032f, 0.020f, 0xFFFFFFFFu, aw);
        if (a > 0) {
            if (!g_again.empty() && now - started >= kAgainMs) {
                logf("said again: the font");
                tell(g_again.c_str());
                g_again.clear();
            }
            drawShadowed(1, sample && !streetLine[0] ? "Street Names" : streetLine, y, kStreetSize, 0xFFFFFFFFu, a);
            drawShadowed(2, crossLine, y + 0.036f, 0.020f, 0xE0E0E0FFu, a);
        }
        WAIT(0);
    }
}

}  // namespace

// ---- The settings in ViceMenu and Kerosene ------------------------------------------------------------------------
namespace {
void saved(const char* name, const wchar_t* key, const std::string& value) {
    save(key, std::wstring(value.begin(), value.end()).c_str());
    logf("%s: %s (menu)", name, value.c_str());
}
int waypointGet() { readSettings(); return g_waypoint; }
void waypointSet(int on) { g_waypoint = g_showWaypoint = on != 0; saved("waypoint street", L"waypoint", on ? "1" : "0"); }
int onTurnGet() { readSettings(); return g_onTurn; }
void onTurnSet(int on) { g_onTurn = on != 0; if (on) g_showStreet = true; saved("show on a new street", L"on_turn", on ? "1" : "0"); }
int fontGet() { readSettings(); return g_font; }
void fontSet(int i) {
    if (i < 0 || i > fonts::kCount || (i == fonts::kCount && g_ownFont.empty())) return;
    g_font = i;
    g_fontChanged = g_showStreet = true;
    if (i < fonts::kCount) saved("font", L"font", fonts::kChoices[i].name);
    else save(L"font", g_ownFont.c_str());
}
int shadowGet() { readSettings(); return g_shadow; }
void shadowSet(int i) {
    if (i < 0 || i >= kShadowCount) return;
    g_shadow = i;
    g_showStreet = true;
    saved("shadow", L"shadow", kShadows[i]);
}
const char* const* shadowNames(int* count) { *count = kShadowCount; return kShadows; }
void move(int* to, int v, int least = 0, int most = 100) {
    *to = v < least ? least : v > most ? most : v;
    g_showStreet = true;
    g_placeChanged = GetTickCount();
    g_placeMoved = true;
}
int xGet() { readSettings(); return g_x; }
void xSet(int v) { move(&g_x, v); }
int yGet() { readSettings(); return g_y; }
void ySet(int v) { move(&g_y, v); }
int sizeGet() { readSettings(); return g_size; }
void sizeSet(int v) { move(&g_size, v, kSmallest, kLargest); }
void unloading() {
    menuLeave();
    savePlace();  // moved less than a second ago
}
}  // namespace
#define MOD_ID "io.github.darthpotato.streetnames"
const char* const kerooff::id = MOD_ID;

#define MOD_NAME "Street Names"
#define MOD_VERSION "0.8.2"
KEROSENE_ADDON_MANIFEST(MOD_ID, MOD_NAME, MOD_VERSION, 0);  // the same as in kerosene_addon_info: the Workshop reads it from the file
const MenuMod kMenuMod = {MOD_ID, MOD_NAME, MOD_VERSION};
const MenuItem kMenuItems[] = {
    {MenuItem::Switch, "Waypoint street", "On: also shows the street your waypoint is on.", waypointGet, waypointSet},
    {MenuItem::Switch, "Show on a new street", "On: also shows the name when you turn onto another street in a vehicle.", onTurnGet, onTurnSet},
    {MenuItem::Choice, "Font", "SignPainter needs its font file next to StreetNames.asi. Plain: as before 0.8.0.", fontGet, fontSet, fontNames},
    {MenuItem::Number, "Size", "In percent. 100: the normal size.", sizeGet, sizeSet, nullptr, kSmallest, kLargest, 5},
    {MenuItem::Choice, "Shadow", "Strong: with an outline, easier to read on a bright sky.", shadowGet, shadowSet, shadowNames},
    {MenuItem::Number, "Left - right", "0: the left edge of the screen. 100: the right edge.", xGet, xSet, nullptr, 0, 100, 1},
    {MenuItem::Number, "Up - down", "0: the top of the screen. 100: the bottom.", yGet, ySet, nullptr, 0, 100, 1},
};
const int kMenuItemCount = (int)(sizeof kMenuItems / sizeof *kMenuItems);
static_assert(sizeof kMenuItems / sizeof *kMenuItems <= kMaxMenuItems, "menu_switch.h keeps this many");

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        // ViceHook loads a copy from %TEMP%, but GetModuleFileName gives the mods folder's path.
        files::init(module);
        unloadHandlerRegister(module, unloading);
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
    }
    return TRUE;
}
