// Offline test of the built StreetNames.asi, with the stand-in ViceHook.dll beside this .exe. run.exe WORKFOLDER ASI [FONTFILE] [PICTURE]
// Each case is a fresh folder and a fresh load; time is a fake clock, 50 ms a frame.
#include "standin.h"
#include "../sdk/kerosene/kerosene_addon.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
namespace fs = std::filesystem;

static DWORD g_now = 100000;
static DWORD WINAPI fakeTick() { return g_now; }
static int g_bad = 0, g_good = 0;
static void check(bool ok, const char* what) { ok ? ++g_good : ++g_bad; if (!ok) printf("  FAIL %s\n", what); }

static fs::path g_work, g_asi, g_font, g_background;
static bool g_old = false;  // a ViceHook without createFont
constexpr uint32_t kCaravel = 0x00352E82, kEgret = 0x0A0D6A5C, kLakeLeonida = 0x6648F290, kNameless = 0x2CE6D75A, kReported = 0x78164412, kI404 = 0xC10DC0E0;

struct Plugin {
    fs::path dir;
    HMODULE dll = nullptr;
    Standin& s = *standin();
    Plugin(const char* name, const char* ini = nullptr, bool font = false, const char* names = nullptr) : dir(g_work / name) {
        printf("%s\n", name);
        fs::remove_all(dir);
        fs::create_directories(dir);
        fs::copy_file(g_asi, dir / "StreetNames.asi");
        if (ini) std::ofstream(dir / "StreetNames.ini", std::ios::binary) << ini;
        if (names) std::ofstream(dir / "StreetNames.txt", std::ios::binary) << names;
        if (font) fs::copy_file(g_font, dir / g_font.filename());
        void* test = s.testFiber;
        s = Standin();
        s.testFiber = test;
        dll = LoadLibraryW((dir / "StreetNames.asi").c_str());
        if (!dll) { printf("  can't load it (%lu)\n", GetLastError()); exit(2); }
        auto* base = (uint8_t*)dll;  // its clock is ours
        auto* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        auto* imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
        for (; imp->Name; ++imp)
            for (auto* t = (ULONG_PTR*)(base + imp->FirstThunk); *t; ++t)
                if (*t == (ULONG_PTR)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetTickCount")) {
                    DWORD was;
                    VirtualProtect(t, sizeof *t, PAGE_READWRITE, &was);
                    *t = (ULONG_PTR)&fakeTick;
                }
        s.scriptFiber = CreateFiber(0, [](void*) { standin()->script(); }, nullptr);
    }
    ~Plugin() { DeleteFiber(s.scriptFiber); FreeLibrary(dll); }
    void run(int ms) { for (; ms > 0; ms -= 50) { g_now += 50; s.draws.clear(); SwitchToFiber(s.scriptFiber); } }
    void reveal() { s.reveal = true; run(50); s.reveal = false; }
    const Draw* find(const char* text) { const Draw* d = nullptr; for (auto& x : s.draws) if (x.text == text) d = &x; return d; }  // the last: over its shadow
    int count(const char* text) { int n = 0; for (auto& x : s.draws) n += x.text == text; return n; }
    bool hasCode() { for (auto& x : s.draws) if (x.text.find("0x") != std::string::npos) return true; return false; }
    Item* item(const char* label) { for (auto& i : s.items) if (i.label == label) return &i; return nullptr; }
    void use(const char* label, int v) { Item* i = item(label); if (i) i->callback(1, (int)(i - &s.items[0]), v, i->ctx); else check(false, label); }
    std::string ini(const char* key) { char v[260]; GetPrivateProfileStringA("StreetNames", key, "(none)", v, 260, (dir / "StreetNames.ini").string().c_str()); return v; }
    bool noted(const char* part) { for (auto& n : s.notes) if (n.find(part) != std::string::npos) return true; return false; }
    bool logged(const char* part) { for (auto& n : s.log) if (n.find(part) != std::string::npos) return true; return false; }
};
// Kerosene's side: the items the plugin adds, and the tick it registers.
struct Kero {
    struct It { std::string label; int value; void (KEROSENE_CALL* used)(void*, int32_t); void* user; };
    std::vector<It> items;
    KeroTickFn tick = nullptr;
    void* tickUser = nullptr;
    int removed = 0;
    uint32_t state = 0;
};
static Kero g_k;
static KeroItem keroAdd(const char* label, int v, void (KEROSENE_CALL* used)(void*, int32_t), void* user) { g_k.items.push_back({label, v, used, user}); return (KeroItem)g_k.items.size(); }
static int32_t KEROSENE_CALL keroValue(void*, KeroItem i, int32_t v) { g_k.items[(size_t)i - 1].value = v; return KEROSENE_OK; }
static KeroseneApiV1 keroApi() {
    g_k = Kero();
    KeroseneApiV1 a{};
    a.abi_major = KEROSENE_ADDON_ABI_MAJOR;
    a.register_tick = [](void*, KeroTickFn fn, void* user) -> int32_t { g_k.removed += !fn; g_k.tick = fn; g_k.tickUser = user; return KEROSENE_OK; };
    a.abi_minor = 1;
    a.size = offsetof(KeroseneApiV1, get_state) + sizeof a.get_state;
    a.get_state = [](void*) -> uint32_t { return g_k.state; };
    a.menu_create = [](void*, const char*) -> KeroMenu { return (KeroMenu)1; };
    a.add_toggle = [](void*, KeroMenu, const char* l, const char*, int32_t v, auto used, void* user) -> KeroItem { return keroAdd(l, v, used, user); };
    a.add_int = [](void*, KeroMenu, const char* l, const char*, int32_t v, int32_t, int32_t, int32_t, const char*, auto used, void* user) -> KeroItem { return keroAdd(l, v, used, user); };
    a.add_list = [](void*, KeroMenu, const char* l, const char*, const char* const*, uint32_t, int32_t v, auto used, void* user) -> KeroItem { return keroAdd(l, v, used, user); };
    a.item_set_toggle = a.item_set_int = a.item_set_list = keroValue;
    return a;
}
static bool near_(float a, float b) { return fabsf(a - b) < 0.0005f; }

static void tests() {
    {
        Plugin p("Kerosene, and a reload while it's there");
        const KeroseneApiV1 api = keroApi();
        auto init = (int32_t(KEROSENE_CALL*)(const KeroseneApiV1*))GetProcAddress(p.dll, "kerosene_addon_init");
        check(init && init(&api) == KEROSENE_OK, "its page is made"); p.run(50); { bool fits = !p.s.items.empty(); int help = 0; for (auto& i : p.s.items) if (i.kind == 5) ++help, fits &= i.label.size() <= 44 && !i.label.empty(); check(fits && help >= 7, "help lines short enough for ViceMenu"); }
        check(g_k.items.size() == 7, "all 7 settings on it");
        p.run(500);
        const auto item = [](const char* l) -> Kero::It& { for (auto& i : g_k.items) if (i.label == l) return i; static Kero::It none; return none = {}; };
        check(item("Size").value == 100 && item("Font").value == 0, "with their values");
        if (item("Size").used) item("Size").used(item("Size").user, 150);
        if (item("Font").used) item("Font").used(item("Font").user, 1);
        p.run(3000);
        check(p.ini("size") == "150" && p.ini("font") == "Plain", "a change there is saved");
        p.use("Size", 80);  // in ViceMenu
        check(item("Size").value == 100 && g_k.tick, "a change in ViceMenu waits for Kerosene's own tick");
        if (g_k.tick) g_k.tick(g_k.tickUser, 0.05);
        check(item("Size").value == 80, "then it's there too");
        check(p.s.leave != nullptr, "an unload handler");
        if (p.s.leave) p.s.leave();
        check(!g_k.tick && g_k.removed == 1, "a reload takes the tick back");
        p.use("Size", 90);
        check(item("Size").value == 80, "and Kerosene is left alone after that");
        if (p.s.leave) p.s.leave();
        check(g_k.removed == 1, "once is enough");
    }
    {
        Plugin p("Kerosene's clean recording mode");
        const KeroseneApiV1 api = keroApi();
        ((int32_t(KEROSENE_CALL*)(const KeroseneApiV1*))GetProcAddress(p.dll, "kerosene_addon_init"))(&api);
        p.s.street = kCaravel; p.s.seated = true; p.run(500); check(p.find("Caravel Ct") != nullptr, "shown");
        g_k.state = KEROSENE_STATE_CLEAN_MODE; if (g_k.tick) g_k.tick(g_k.tickUser, 0.05);
        p.run(50); check(p.s.draws.empty(), "nothing is drawn in it"); p.reveal(); check(p.s.draws.empty(), "nor on demand");
        g_k.state = 0; if (g_k.tick) g_k.tick(g_k.tickUser, 0.05); p.reveal(); check(p.find("Caravel Ct") != nullptr, "and again after it");
        if (p.s.leave) p.s.leave();
    }
    {
        const KeroseneApiV1 api = keroApi();  // Off in Kerosene: its shutdown call
        Plugin p("switched off in Kerosene, and on again", "[StreetNames]\nmap_dots=1\nwaypoint=1\n");
        auto init = (int32_t(KEROSENE_CALL*)(const KeroseneApiV1*))GetProcAddress(p.dll, "kerosene_addon_init"); auto down = (void(KEROSENE_CALL*)())GetProcAddress(p.dll, "kerosene_addon_shutdown");
        init(&api); p.s.street = kCaravel; p.s.seated = p.s.waypoint = true; p.s.wayStreet = kEgret; p.run(500);
        check(p.find("Caravel Ct") && p.s.markersAdded == 2 && !p.s.markersGone, "on, with two dots on the map");
        p.use("Size", 90); down(); p.run(300); check(p.s.draws.empty() && p.s.markersGone == 2, "off: nothing on the screen, no dots"); p.run(1200); check(p.ini("size") == "90", "the size is saved all the same");
        for (int i = 0; i < 10; ++i) { p.use("Up - down", 50 + i); p.run(250); } check(p.ini("y") == "100", "a slider that's moved in ViceMenu meanwhile: not saved at every step"); p.run(1500); check(p.ini("y") == "59", "but after it");
        p.reveal(); p.run(5000); p.reveal(); check(p.s.draws.empty() && p.s.markersAdded == 2, "it stays off");
        p.s.street = 0; init(&api); p.run(500); p.reveal(); check(!p.find("Street Names"), "on again, no street here: no sample text left over"); p.s.street = kCaravel; p.run(500); p.reveal(); check(p.find("Caravel Ct") && p.s.markersAdded == 4, "and its dots are back");
        if (p.s.leave) p.s.leave();
    }
    {   // An addon that's off gets no call at all when the game starts: Kerosene's own settings say it
        const char* const kOff = "addon_disabled=x.y,io.github.darthpotato.streetnames\r\n";
        struct { const char *name, *settings; bool asi, on; } const cases[] = {{"a start while it's off in Kerosene", kOff, true, false}, {"a start while all addons are off", "addons_enabled=0\r\n", true, false},
            {"a start while another addon is off", "addons_enabled=1\r\naddon_disabled=io.github.darthpotato.streetnames2\r\n", true, true}, {"off once, but Kerosene is gone", kOff, false, true}, {"Kerosene without settings yet", nullptr, true, true}};
        for (const auto& c : cases) {
            Plugin p(c.name); if (c.asi) std::ofstream(p.dir / "Kerosene.asi") << "x"; fs::create_directories(p.dir / "Kerosene"); if (c.settings) std::ofstream(p.dir / "Kerosene" / "settings.ini", std::ios::binary) << "# Kerosene settings\r\n" << c.settings;
            p.s.street = kCaravel; p.s.seated = true; p.run(500); check((p.find("Caravel Ct") != nullptr) == c.on && p.s.notes.empty() == !c.on, c.on ? "it's on" : "nothing shown, nothing said");
            if (!c.on) { const KeroseneApiV1 api = keroApi(); ((int32_t(KEROSENE_CALL*)(const KeroseneApiV1*))GetProcAddress(p.dll, "kerosene_addon_init"))(&api); p.run(500); check(p.find("Caravel Ct") != nullptr, "switched on: it's there"); if (p.s.leave) p.s.leave(); }
        }
    }
    {
        Plugin p("clean recording mode, no messages and no sample text after it", "[StreetNames]\nfont=No Such Font\n"); KeroseneApiV1 api = keroApi(); g_k.state = KEROSENE_STATE_CLEAN_MODE;
        ((int32_t(KEROSENE_CALL*)(const KeroseneApiV1*))GetProcAddress(p.dll, "kerosene_addon_init"))(&api); p.run(500); check(p.s.notes.empty(), "nothing said at the start"); p.use("Font", 2); p.run(500); check(p.s.notes.empty() && p.s.draws.empty(), "nor for a font that isn't there");
        p.use("Size", 110); p.run(7000); g_k.state = 0; if (g_k.tick) g_k.tick(g_k.tickUser, 0.05); p.reveal(); check(!p.find("Street Names"), "no sample text left over"); if (p.s.leave) p.s.leave();
    }
    {
        Plugin p("another character, in a car too"); p.s.street = kCaravel; p.s.seated = true; p.run(7000); check(p.s.draws.empty(), "faded"); p.s.person = 2; p.s.street = kEgret; p.run(300); check(p.find("Egret Ln") && !p.find("Caravel Ct"), "shown at once");
        p.run(7000); p.s.person = 1; p.s.street = 0; p.run(300); p.reveal(); check(!p.find("Egret Ln"), "the other one's street doesn't stay");
    }
    {
        Plugin p("moved right before a reload, clock near its turn"); p.run(500);
        const DWORD was = g_now; p.use("Left - right", 30); if (p.s.leave) p.s.leave(); check(p.ini("x") == "30", "saved");
        g_now = 200000; p.use("Up - down", 40); SwitchToFiber(p.s.scriptFiber); check(p.ini("y") == "100", "nor in the same moment"); p.run(500); check(p.ini("y") == "100", "an even moment: not saved while it moves"); p.run(1000); check(p.ini("y") == "40", "saved after"); g_now = was + 100000;
    }
    {
        Plugin p("a load, then in a car"); p.s.street = kCaravel; p.s.seated = true; p.run(7000); check(p.s.draws.empty(), "faded");
        p.s.nobody = true; p.run(6000); p.reveal(); check(!p.find("Caravel Ct"), "nobody there: the old street goes");
        p.s.nobody = false; p.s.street = kEgret; p.run(500); check(p.find("Egret Ln") != nullptr, "in a car again: shown");
    }
    { Plugin p("empty lines in the settings file", "[StreetNames]\nfont=Plain\nx=\ny=\nsize=\n"); p.s.street = kCaravel; p.s.seated = true; p.run(500);
      const Draw* d = p.find("Caravel Ct"); check(d && near_(d->x, 0.985f) && near_(d->y, 0.885f) && near_(d->size, 0.030f), "the usual place and size"); }
    { Plugin p("a font's name in a UTF-8 file", "[StreetNames]\nfont=Caf\xC3\xA9 Nord\n"); p.s.street = kCaravel; p.s.seated = true; p.run(500);
      check(g_old || p.noted("Caf\xC3\xA9 Nord isn't on this PC"), "read right"); p.use("Font", 1); check(p.ini("font") == "Plain", "another one is saved"); p.use("Font", 12); wchar_t v[99]; GetPrivateProfileStringW(L"StreetNames", L"font", L"", v, 99, (p.dir / "StreetNames.ini").c_str()); check(!wcscmp(v, L"Caf\u00E9 Nord"), "and written back as it was"); }
    {   // which settings files are changed, and that nothing in them is lost
        const std::string bom = "\xEF\xBB\xBF"; const auto bytes = [](Plugin& p) { std::ifstream f(p.dir / "StreetNames.ini", std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }; const std::string rest = "waypoint=1\r\non_turn=1\r\nsize=120\r\nshadow=off\r\nx=3\r\ny=4\r\n";
        { Plugin p("UTF-8 with an editor's mark right before the section", (bom + "[StreetNames]\r\n; mine: \xC3\xA9\r\nfont=Plain\r\nmap_dots=1\r\n" + rest).c_str()); p.s.street = kCaravel; p.s.seated = true; p.run(500); const std::string b = bytes(p); const Draw* d = p.find("Caravel Ct");
          check(d && near_(d->size, 0.036f) && p.s.markersAdded == 1, "its settings count, all of them"); check(b.substr(0, 2) == "\xFF\xFE" && b.find(std::string("m\0i\0n\0e\0:\0 \0\xE9\0", 14)) != std::string::npos, "the player's own remark is still there"); check(!fs::exists(p.dir / "StreetNames.ini.new"), "nothing left lying around"); p.use("Size", 80); p.run(1500); check(p.ini("size") == "80", "and it can be written"); }
        { const std::string t = "[StreetNames]\r\n; caf\xE9\r\nfont=Plain\r\n" + rest; Plugin p("the PC's own code page", t.c_str()); p.run(500); check(bytes(p) == t, "left alone"); }
        { const std::string t = "[StreetNames]\r\nfont=Plain\r\n" + rest; Plugin p("plain letters only", t.c_str()); p.run(500); check(bytes(p) == t, "left alone"); }
        { Plugin p("UTF-16 with a name that looks like UTF-8"); std::wstring w = L"\xFEFF[StreetNames]\r\nfont=\u00C2\u00A3 Nord\r\n"; for (char ch : rest) w += ch; std::ofstream(p.dir / "StreetNames.ini", std::ios::binary).write((const char*)w.data(), w.size() * 2); const std::string t = bytes(p); p.run(500); check(bytes(p) == t && (g_old || p.noted("\xC2\xA3 Nord") || p.noted("\xC3\x82\xC2\xA3 Nord")), "left alone"); check(g_old || p.noted("\xC3\x82\xC2\xA3 Nord isn't"), "and read as it is"); }
    }
    {
        Plugin p("a reload without Kerosene");
        p.run(500);
        if (p.s.leave) p.s.leave();
        p.run(500);
        check(p.s.leave != nullptr, "nothing breaks");
    }
    {
        Plugin p("Plain, the look of 0.7.3", "[StreetNames]\nfont=plain\n");
        p.s.street = kCaravel; p.s.crossing = kEgret; p.s.seated = true;
        p.run(500);
        const Draw* d = p.find("Caravel Ct");
        check(d && near_(d->x, 0.985f) && near_(d->y, 0.885f) && near_(d->size, 0.030f) && d->align == 2 && d->font == 0 && d->rgba == 0xFFFFFFFF, "the street, as in 0.7.3");
        d = p.find("at Egret Ln");
        check(d && near_(d->x, 0.985f) && near_(d->y, 0.921f) && near_(d->size, 0.020f) && d->rgba == 0xE0E0E0FF, "the crossing, as in 0.7.3");
        check(p.s.draws.size() == 4, "one shadow each");
        check(!p.s.draws.empty() && near_(p.s.draws[0].x, 0.985f + 0.030f * 0.06f) && near_(p.s.draws[0].y, 0.885f + 0.030f * 0.07f) && p.s.draws[0].rgba == 0xB0, "the shadow, as in 0.7.3");
        p.run(7000); check(p.s.draws.empty(), "gone after 6 s");
        p.reveal(); check(p.find("Caravel Ct") != nullptr, "back with the HUD");
        p.s.phone = true; p.run(100); check(p.s.draws.empty(), "hidden with the phone out");
        check(!p.logged("UNKNOWN"), "natives known to the stand-in"); check(!fs::exists(p.dir / "StreetNames.ttf"), "no font file when it isn't used"); check(!p.noted("the new font"), "and nothing said about it");
    }
    {
        Plugin p("the default look");
        p.s.street = kCaravel; p.s.crossing = kEgret; p.s.seated = true; p.run(500);
        check(p.ini("font") == "Vice City" && p.ini("size") == "100" && p.ini("shadow") == "normal" && p.ini("x") == "100" && p.ini("y") == "100" && p.ini("on_turn") == "0", "settings file made");
        const Draw* d = p.find("Caravel Ct");
        check(d && (g_old ? d->font == 0 : d->font >= 64) && p.s.draws.size() == 4, g_old ? "an old ViceHook: Plain" : "in the font that comes with the mod");
        check(p.noted("the new font needs ViceHook 0.15") == g_old, "an old ViceHook: says on the screen why nothing changed");
        check(d && near_(d->y + standinRise(d->font) * d->size, 0.885f + standinRise(0) * 0.030f), "on the same baseline");
        check(p.find(g_old ? "at Egret Ln" : "at  Egret Ln") != nullptr, "a wider gap after its at"); check(!p.s.draws.empty() && d && near_(p.s.draws[0].y - d->y, 0.030f * 0.07f), "the shadow as far off as Plain's");
        check(fs::exists(p.dir / "StreetNames.ttf") && fs::file_size(p.dir / "StreetNames.ttf") == 62216, "its file is there");
        check(p.s.notes.size() == (g_old ? 2 : 1) && !p.logged("UNKNOWN"), g_old ? "that and the start, nothing else" : "nothing to complain about"); check(p.item("Font") && p.item("Font")->value == 0, "the menu shows it");
        const size_t said = p.s.notes.size();
        p.run(7500); p.reveal(); check(p.s.notes.size() == said, "not again while the save fades in");
        p.run(20000); check(p.s.draws.empty() && p.s.notes.size() == said, "nor while no name shows");
        p.reveal(); check(p.s.notes.size() == said + (g_old ? 1 : 0) && (!g_old || p.s.notes.back().find("the new font needs ViceHook 0.15") != std::string::npos), "an old ViceHook: said once more with the next name");
        for (int i = 0; i < 5; ++i) { p.run(20000); p.reveal(); } check(p.s.notes.size() == said + (g_old ? 1 : 0), "and never after that");
    }
    {
        Plugin p("another font before it's said again"); p.s.street = kCaravel; p.s.seated = true; p.run(3000);
        p.use("Font", 1); p.run(100); const size_t said = p.s.notes.size(); p.run(30000); p.reveal(); check(p.s.notes.size() == said && p.find("Caravel Ct"), "not said again");
        p.use("Font", 0); p.run(100); check(p.s.notes.size() == said + (g_old ? 1 : 0), "picked again: said right away"); p.run(30000); p.reveal(); check(p.s.notes.size() == said + (g_old ? 1 : 0), "and only then");
    }
    {
        Plugin p("a missing font from the settings file", "[StreetNames]\nfont=NoSuchFont.ttf\n"); p.s.street = kCaravel; p.s.seated = true; p.run(500);
        const size_t said = p.s.notes.size(); check(p.noted("NoSuchFont.ttf") && p.find("Caravel Ct"), "said, and Plain drawn"); p.run(20000); p.reveal(); check(p.s.notes.size() == said + 1, "said once more");
    }
    { Plugin p("font=default from an earlier test version", "[StreetNames]\nfont=default\n"); p.s.street = kCaravel; p.s.seated = true; p.run(300);
      check(p.item("Font") && p.item("Font")->value == 0 && p.item("Font")->max == 11, "the first one, and no choice of its own"); }
    {
        Plugin p("codes without a name");
        p.s.street = kReported; p.s.seated = true;
        p.run(500); p.reveal(); check(p.s.draws.empty(), "nothing on nameless water");
        check(p.logged("code 0x78164412"), "the code is in the log");
        p.s.street = kCaravel; p.s.crossing = kNameless; p.run(300); p.reveal();
        check(p.find("Caravel Ct") && !p.hasCode() && p.s.draws.size() == 2, "a street with a nameless crossing");
        p.s.street = kNameless; p.s.crossing = kEgret; p.run(300); p.reveal();
        check(p.find("Egret Ln") && !p.hasCode(), "a nameless street with a crossing: the crossing");
        p.s.street = kReported; p.s.crossing = 0; p.run(3000); p.reveal(); check(p.find("Egret Ln") != nullptr, "the last name is kept for 4 s");
        p.run(2000); p.reveal(); check(p.s.draws.empty(), "then nothing");
        p.use("Waypoint street", 1); p.s.waypoint = true; p.s.wayStreet = kReported; p.run(300); p.reveal(); check(p.s.draws.empty(), "no waypoint line either");
        int told = 0; for (auto& l : p.s.log) told += l.find("code 0x78164412") != std::string::npos; check(told == 1, "logged once");
    }
    {
        Plugin p("on the water");
        const auto at = [&](float x, float y) { p.s.x = x; p.s.y = y; p.run(300); p.reveal(); };
        p.s.inWater = p.s.swimming = true;
        at(2501, -201); check(p.find("Atlantic Ocean") && p.s.draws.size() == 2, "swimming in the ocean");
        at(601, -201); check(p.find("Catalan Bay") != nullptr, "the bay whose shape has another key");
        at(-7501, 3899); check(p.find("Draper Bay") != nullptr, "a bay"); at(-1700, 7100); check(p.find("Lake Tallaloko") != nullptr, "the lake without a text of its own");
        at(-1900, 4700); check(p.find("Lake Leonida") != nullptr, "a lake");
        p.s.street = kI404; p.run(300); p.reveal(); check(p.find("Lake Leonida") && !p.find("I-404"), "swimming under a bridge: still the lake");
        p.s.swimming = false; p.run(300); p.reveal(); check(p.find("I-404") && !p.find("Lake Leonida"), "wading by a road: the road");
        p.s.street = 0; p.run(300); p.reveal(); check(p.find("Lake Leonida") != nullptr, "wading without one: the lake");
        p.s.inWater = false; p.run(6000); p.reveal(); check(p.s.draws.empty(), "on land without a road: nothing, 4 s later");
        p.s.street = kI404; p.s.seated = true; p.run(300); check(p.find("I-404") != nullptr, "driving: the road");
        p.s.inWater = true; p.run(300); check(p.find("I-404") != nullptr, "through a ford too");
        p.s.boat = true; p.run(300); p.reveal(); check(p.find("Lake Leonida") && !p.find("I-404"), "in a boat: the lake");
        p.s.inWater = false; p.run(1000); p.reveal(); check(p.find("Lake Leonida") != nullptr, "also in the air over a wave"); p.run(5000); p.reveal(); check(p.find("I-404") != nullptr, "but not on its trailer");
        check(!p.logged("UNKNOWN"), "natives known to the stand-in");
    }
    {
        Plugin p("from one water to the next", "[StreetNames]\non_turn=1\n");
        p.s.inWater = p.s.boat = p.s.seated = true; p.s.x = 2501; p.s.y = -201; p.run(8000); check(p.s.draws.empty(), "faded");
        p.s.x = 601; p.run(2000); check(p.find("Catalan Bay") != nullptr, "shown on a new water, as on a new street");
    }
    {
        Plugin p("a player's session, swimming, 15 minutes idle, then on", "[StreetNames]\non_turn=1\n");
        p.s.street = kCaravel; p.s.x = 611; p.s.y = 1120; p.run(180000);
        p.s.street = 0; p.s.inWater = p.s.swimming = true; p.s.x = 641; p.s.y = 1016; p.run(300); p.reveal(); check(p.find("Catalan Bay") != nullptr, "in the bay");
        for (int i = 0; i < 80; ++i) { p.use("Font", i % 12); p.run(300); }
        p.use("Font", 0); p.run(15 * 60000); check(p.s.draws.empty(), "faded while idle"); p.reveal(); check(p.find("Catalan Bay") != nullptr, "still there on demand");
        p.s.inWater = p.s.swimming = false; p.s.street = kI404; p.run(300); p.reveal(); check(p.find("I-404") && !p.find("Catalan Bay"), "ashore: the road");
        p.run(8000); p.s.seated = true; p.run(300); check(p.find("I-404") != nullptr, "into a car");
        p.run(8000); p.s.street = kEgret; p.run(2000); check(p.find("Egret Ln") != nullptr, "onto the next road");
    }
    for (DWORD start : {100000u, 0x7FFFFFFFu - 1200000u, 0xFFFFFFFFu - 1200000u}) {  // as it is, 24.8 days on, 49.7 days on
        const DWORD was = g_now;
        g_now = start;
        char name[40]; snprintf(name, sizeof name, "anything goes, clock %08lX", start);
        Plugin p(name, "[StreetNames]\non_turn=1\n");
        unsigned r = 12345;
        const auto roll = [&](unsigned n) { r = r * 1664525u + 1013904223u; return (r >> 16) % n; };
        const uint32_t codes[] = {0, kCaravel, kEgret, kI404, kNameless, kReported, kLakeLeonida};
        bool clean = true, hidden = true, right = true, filled = true;
        for (int round = 0; round < 400; ++round) {
            for (int step = 0; step < 8; ++step) {
                p.s.street = codes[roll(7)]; p.s.crossing = codes[roll(7)]; p.s.wayStreet = codes[roll(7)];
                p.s.seated = roll(2); p.s.boat = p.s.seated && roll(3) == 0; p.s.inWater = roll(3) == 0; p.s.swimming = p.s.inWater && !p.s.seated && roll(2);
                p.s.waypoint = roll(2); p.s.phone = roll(6) == 0; p.s.x = (float)roll(12000) - 6000; p.s.y = (float)roll(12000) - 6000;
                if (roll(4) == 0) p.use("Font", roll(12));
                if (roll(8) == 0) p.use("Size", 50 + roll(151));
                if (roll(3) == 0) p.reveal();
                for (int f = 0; f < 6; ++f) { p.run(50); clean &= !p.hasCode(); hidden &= !p.s.phone || p.s.draws.empty(); for (auto& d : p.s.draws) filled &= !d.text.empty(); }
            }
            p.s.street = kCaravel; p.s.crossing = 0; p.s.seated = p.s.boat = p.s.inWater = p.s.swimming = p.s.phone = p.s.waypoint = false; p.run(5000); p.reveal();
            right &= p.find("Caravel Ct") && !p.find("I-404") && !p.find("Egret Ln");
        }
        check(clean, "never a code"); check(hidden, "never with the phone out"); check(filled, "never an empty line"); check(right, "always right again afterwards");
        g_now = was;
    }
    {
        const DWORD was = g_now;
        g_now = 0x80000000u + 5000000u;
        Plugin p("a boat on land, the PC on for 25 days");
        p.s.boat = p.s.seated = true; p.s.x = 601; p.s.y = -201; p.s.street = kI404; p.run(6000); p.reveal();
        check(p.find("I-404") && !p.find("Catalan Bay"), "the road");
        g_now = was;
    }
    {
        Plugin p("a code of a water from the native");
        p.s.street = kLakeLeonida; p.s.seated = true; p.run(500); check(p.find("Lake Leonida") != nullptr, "has its name too");
    }
    {
        Plugin p("names from StreetNames.txt", nullptr, false, "78164412\t00000001\tMy Pond\n");
        p.s.street = kReported; p.s.seated = true; p.run(500); check(p.find("My Pond") != nullptr, "a code the player named");
    }
    {
        std::string t = "\xEF\xBB\xBF" "78164412\t00000001\tMy Pond\n00352E82 00000001 Spaces\n0A0D6A5C\t\tNo Label\n0A0D6A5C\n0A0D6A5Cxyz\t1\tRubbish\n";
        t += "2CE6D75A\t1\t" + std::string(300, 'x') + "00352E82\t1\tTail\nC10DC0E0\t1\t" + std::string(62, 'a') + "\xC3\xA9\xC3\xA9\n00352E82\t1\tMine";
        Plugin p("a damaged StreetNames.txt", nullptr, false, t.c_str()); p.s.seated = true;
        const auto on = [&](uint32_t c) { p.s.street = c; p.run(300); p.reveal(); };
        on(kReported); check(p.find("My Pond") != nullptr, "the first line, after the mark for UTF-8"); on(kEgret); check(p.find("Egret Ln") != nullptr, "bad lines change nothing");
        on(kCaravel); check(p.find("Mine") != nullptr, "the last line, without an end"); check(p.logged("(3 from StreetNames.txt)"), "three good ones");
        on(kI404); bool whole = false; for (auto& d : p.s.draws) whole |= d.text.compare(0, 62, std::string(62, 'a')) == 0 && (d.text.size() == 62 || d.text.size() % 2 == 0); check(whole, "a long name isn't cut in the middle of a letter");
    }
    {
        Plugin p("a turn past a nameless road", "[StreetNames]\non_turn=1\n");
        p.s.street = kCaravel; p.s.seated = true; p.run(8000); check(p.s.draws.empty(), "faded");
        p.s.street = kNameless; p.run(3000); check(p.s.draws.empty(), "a nameless road isn't a turn");
        p.s.street = kEgret; p.run(2000); check(p.find("Egret Ln") != nullptr, "a named one is");
        check(p.ini("font") == "Vice City" && p.ini("x") == "100" && p.ini("on_turn") == "1", "an older settings file gets the new lines");
    }
    {
        Plugin p("place", "[StreetNames]\nfont=plain\n");
        p.s.street = kCaravel; p.s.crossing = kEgret; p.s.seated = true; p.run(500);
        p.use("Left - right", 0); p.run(100);
        const Draw *a = p.find("Caravel Ct"), *b = p.find("at Egret Ln");
        check(a && b && near_(a->x, 0.015f) && near_(b->x, 0.015f) && a->align == 0, "left edge");
        check(p.ini("x") == "100", "not saved while it moves");
        p.run(1500); check(p.ini("x") == "0", "saved after");
        p.use("Left - right", 50); p.use("Up - down", 0); p.run(100); a = p.find("Caravel Ct");
        check(a && near_(a->x + standinWidth(a->text.c_str(), a->size, a->font) / 2, 0.5f) && near_(a->y, 0.055f), "middle of the top");
        p.use("Up - down", 100); p.use("Left - right", 100); p.run(100); a = p.find("Caravel Ct"); check(a && near_(a->x, 0.985f) && near_(a->y, 0.885f) && a->align == 2, "and back");
    }
    {
        Plugin p("size");
        p.s.street = kCaravel; p.s.crossing = kEgret; p.s.seated = true; p.s.waypoint = true; p.s.wayStreet = kEgret; p.run(300); p.use("Waypoint street", 1);
        for (int font = 0; font < 12; ++font) for (int y = 0; y <= 100; y += 50) {
            p.use("Font", font); p.use("Size", 200); p.use("Up - down", y); p.run(50); bool in = p.s.draws.size() == 6;
            for (auto& d : p.s.draws) { const float base = d.y + standinRise(d.font) * d.size; in &= base < 0.995f && base - 0.72f * 0.02f * 2 > 0; }
            check(in, "all three lines on the screen at 200, top to bottom");
        }
        p.use("Font", 1); p.use("Size", 50); p.run(50); const Draw* d = p.find("Caravel Ct"); check(d && near_(d->size, 0.015f), "half as large"); p.run(1500); check(p.ini("size") == "50", "saved");
        p.use("Size", 100); p.run(50); d = p.find("Caravel Ct"); check(d && near_(d->size, 0.030f) && near_(d->y, 0.885f), "and back");
    }
    { Plugin p("place from the file", "[StreetNames]\nfont=Plain\nx=-20\ny=500\nshadow=OFF\n"); p.s.street = kCaravel; p.s.seated = true; p.run(500);
      const Draw* a = p.find("Caravel Ct"); check(a && near_(a->x, 0.015f) && near_(a->y, 0.885f) && p.s.draws.size() == 1, "kept on the screen, no shadow"); }
    { Plugin p("shadow and a sample", nullptr); p.run(300); p.use("Shadow", 2); p.run(50); check(p.count("Street Names") == 7, "off the road a change shows a sample, with an outline");
      check(p.ini("shadow") == "Strong", "saved"); p.run(7000); p.reveal(); check(p.s.draws.empty(), "only then"); }
    {
        Plugin p("SignPainter without its file");
        p.s.street = kCaravel; p.s.seated = true; p.run(300); p.use("Font", 2); p.run(100);
        const Draw* d = p.find("Caravel Ct");
        check(d && d->font == 0, "Plain is drawn"); check(p.noted("Put its font file next to StreetNames.asi"), "and the player told"); check(p.ini("font") == "SignPainter", "saved");
        if (!g_font.empty() && !g_old) {
            fs::copy_file(g_font, p.dir / g_font.filename()); p.use("Font", 1); p.run(50); p.use("Font", 2); p.run(50);
            d = p.find("Caravel Ct"); check(d && d->font >= 64, "put there while playing: used");
        }
    }
    if (!g_font.empty()) {
        Plugin p("SignPainter with its file", "[StreetNames]\nfont=signpainter\n", true);
        p.s.street = kCaravel; p.s.crossing = kEgret; p.s.seated = true; p.run(300);
        const Draw* d = p.find("Caravel Ct");
        if (g_old) { check(d && d->font == 0, "old ViceHook: Plain"); check(p.noted("needs ViceHook 0.15"), "and says so"); }
        else {
            check(d && d->font >= 64, "used");
            check(d && near_(d->y + standinRise(d->font) * d->size, 0.885f + standinRise(0) * 0.030f), "on the same baseline");
            check(p.s.notes.size() == 1, "nothing to complain about");
        }
        check(p.item("Font") && p.item("Font")->value == 2, "the menu shows it");
    }
    if (!g_font.empty() && !g_old) {
        const std::string ini = "[StreetNames]\nfont=" + g_font.filename().string() + "\n";
        Plugin p("any font file", ini.c_str(), true); p.s.street = kCaravel; p.s.seated = true; p.run(300);
        const Draw* d = p.find("Caravel Ct"); check(d && d->font >= 64, "used");
        const Item* i = p.item("Font"); check(i && i->max == 12 && i->value == 12 && i->options.find(g_font.filename().string()) != std::string::npos, "it's a choice in the menu");
        p.use("Font", 3); p.run(50); p.use("Font", 12); p.run(50); d = p.find("Caravel Ct"); check(d && d->font >= 64 && p.ini("font") == g_font.filename().string(), "and can be chosen again");
    }
    { Plugin p("a family from Windows", "[StreetNames]\nfont=Trebuchet MS\n"); p.s.street = kCaravel; p.s.seated = true; p.run(300); const Draw* d = p.find("Caravel Ct");
      if (g_old) check(d && d->font == 0 && p.noted("needs ViceHook 0.15"), "old ViceHook: says what it needs"); else check(d && d->font >= 64, "used"); }
    { Plugin p("a font that isn't there", "[StreetNames]\nfont=No Such Font\n"); p.s.street = kCaravel; p.s.seated = true; p.run(300); const Draw* d = p.find("Caravel Ct");
      check(d && d->font == 0 && p.noted("No Such Font isn't on this PC"), "Plain, and says so"); }
    {
        Plugin p("every choice"); p.s.street = kCaravel; p.s.seated = true; p.run(300);
        const Item* i = p.item("Font"); check(i && i->max == 11, "12 choices"); int own = 0;
        for (int k = 3; i && k <= i->max; ++k) { p.use("Font", k); p.run(50); const Draw* d = p.find("Caravel Ct"); if (!d) { check(false, "drawn"); continue; } own += d->font != 0;
            if (d->font) check(near_(d->y + standinRise(d->font) * d->size, 0.885f + standinRise(0) * 0.030f), "on the same baseline"); }
        check(own == (g_old ? 3 : 9), "the ones this PC and ViceHook have"); printf("  %d of 9 Windows fonts used\n", own);
        p.use("Font", 1); p.run(50); const Draw* d = p.find("Caravel Ct"); check(d && d->font == 0 && near_(d->size, 0.030f) && near_(d->y, 0.885f), "and back to Plain");
    }
}

static void picture(const wchar_t* out) {  // every choice, one under the other, with its shadow at Normal (left) and Strong (right)
    std::vector<Draw> all;
    Plugin p("picture", nullptr, !g_font.empty());
    p.s.street = 0x056F8628; p.s.crossing = 0x07399DB4; p.s.seated = true; p.run(300);
    const Item* i = p.item("Font");
    for (int k = 0; i && k <= i->max; ++k)
        for (int strong = 0; strong < 2; ++strong) {
            p.use("Font", k); p.use("Shadow", 1 + strong); p.run(50);
            for (Draw d : p.s.draws) { d.y += -0.885f + 0.02f + k * 0.081f; d.x -= strong ? 0 : 0.5f; all.push_back(d); }
        }
    check(standinPicture(&all, g_background.empty() ? nullptr : g_background.c_str(), out), "picture");
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return printf("run.exe WORKFOLDER ASI [FONTFILE or -] [PICTURE] [BACKGROUND]\n"), 2;
    g_work = argv[1]; g_asi = argv[2];
    if (argc > 3 && argv[3][0] != L'-') g_font = argv[3];
    if (argc > 5) g_background = argv[5];
    g_old = !GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "createFont");
    setvbuf(stdout, nullptr, _IONBF, 0);  // a crash must not take the last lines with it
    standin()->testFiber = ConvertThreadToFiber(nullptr);
    tests();
    if (argc > 4) picture(argv[4]);
    printf("%s: %d passed, %d failed%s\n", g_bad ? "FAILED" : "PASS", g_good, g_bad, g_old ? " (ViceHook without createFont)" : "");
    return g_bad != 0;
}
