// The plugin's settings, shown in the menus the player has:
//   ViceMenu > Plugins (ViceHook's menu pages, ViceHook 0.12.0 and newer; looked up, so older ones just don't get it)
//   Kerosene > Addons  (Kerosene's addon API; Kerosene finds the plugin by the three exports at the end)
// Include it once. Define kMenuMod, kMenuItems and kMenuItemCount, call menuAdd() when the script starts, menuSync()
// after a setting changed some other way, and menuLeave() from the plugin's unload handler.
#pragma once
#include <windows.h>
#include <cstdio>
#include <string>
#include "main.h"
#include "../sdk/kerosene/kerosene_addon.h"
#include "kerosene_off.h"

struct MenuMod {
    const char *id, *name, *version;  // its Kerosene addon id, its name (the page's title), its version
};
struct MenuItem {
    enum Kind { Switch, Choice, Number } kind;
    const char *label, *description;
    int (*get)();           // the setting now (read from the settings file, if that hasn't happened yet)
    void (*set)(int value);  // the player changed it: use it and save it. On the script thread
    const char* const* (*options)(int* count);  // Choice: their names, the same ones each time. The value is the index
    int min, max, step;                          // Number
};
constexpr int kMaxMenuItems = 8;
extern const MenuMod kMenuMod;
extern const MenuItem kMenuItems[];
extern const int kMenuItemCount;  // at most kMaxMenuItems

namespace menuitems {
constexpr int kNothing = INT_MIN;
inline int g_page = 0, g_item[kMaxMenuItems];
inline BOOL (*g_itemSet)(int, int, int) = nullptr;
inline const KeroseneApiV1* g_kero = nullptr;
inline KeroItem g_keroItem[kMaxMenuItems] = {};
inline bool g_keroTicks = false;  // Kerosene calls us every frame: its items are changed there, on its own fiber
inline int g_keroWant[kMaxMenuItems];  // the value each item should get there; kNothing: nothing to do
inline void keroSet(int i, int value) {
    const KeroseneApiV1* const kero = g_kero;  // read once: menuLeave() can come from another thread (VISE)
    if (!kero || !g_keroItem[i]) return;
    const MenuItem::Kind k = kMenuItems[i].kind;
    (k == MenuItem::Switch ? kero->item_set_toggle : k == MenuItem::Choice ? kero->item_set_list : kero->item_set_int)(kero->context, g_keroItem[i], value);
}
}  // namespace menuitems

inline void menuSync() {
    using namespace menuitems;
    for (int i = 0; i < kMenuItemCount; ++i) {
        const int v = kMenuItems[i].get();
        if (g_itemSet && g_page > 0 && g_item[i] >= 0) g_itemSet(g_page, g_item[i], v);
        if (g_keroTicks) g_keroWant[i] = v;
        else keroSet(i, v);
    }
}

// Before the plugin goes: Kerosene notices that only once a second, and would call our tick until then. It counts that as a
// fault, and switches an addon off after a few.
inline void menuLeave() {
    using namespace menuitems;
    const KeroseneApiV1* const kero = g_kero;
    g_kero = nullptr;
    g_keroTicks = kerooff::g_clean = false;
    __try {
        if (kero) kero->register_tick(kero->context, nullptr, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {  // Kerosene went first
    }
}

inline void menuUsed(int i, int value) {
    if (i < 0 || i >= kMenuItemCount) return;
    if (value != kMenuItems[i].get()) kMenuItems[i].set(value);
    menuSync();  // the other menu's item too
}

// ViceMenu's page. False: this ViceHook has no menu pages.
inline bool menuAdd(HMODULE self) {
    using namespace menuitems;
    for (int& item : g_item) item = -1;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (!vh) return false;
    auto pageAdd = reinterpret_cast<int (*)(HMODULE, const char*)>(GetProcAddress(vh, "menuPageAdd"));
    auto itemAdd = reinterpret_cast<int (*)(int, const VhMenuItem*)>(GetProcAddress(vh, "menuItemAdd"));
    g_itemSet = reinterpret_cast<BOOL (*)(int, int, int)>(GetProcAddress(vh, "menuItemSet"));
    if (!pageAdd || !itemAdd || (g_page = pageAdd(self, kMenuMod.name)) <= 0) return false;
    bool all = true;
    for (int i = 0; i < kMenuItemCount; ++i) {
        const MenuItem& m = kMenuItems[i];
        VhMenuItem it{};
        it.size = sizeof it;
        it.kind = m.kind == MenuItem::Switch ? VH_ITEM_TOGGLE : m.kind == MenuItem::Choice ? VH_ITEM_CHOICE : VH_ITEM_SLIDER;
        it.label = m.label;
        it.value = m.get();
        it.min = m.kind == MenuItem::Number ? m.min : 0;
        it.max = m.kind == MenuItem::Number ? m.max : 1;
        it.step = m.kind == MenuItem::Number ? m.step : 1;
        std::string names;
        if (m.kind == MenuItem::Choice) {
            int n = 0;
            const char* const* o = m.options(&n);
            for (int k = 0; k < n; ++k) names += (k ? "\n" : "") + std::string(o[k]);
            it.max = n - 1;
            it.options = names.c_str();
        }
        it.callback = [](int, int, int value, void* user) { menuUsed((int)(intptr_t)user, value); };
        it.ctx = reinterpret_cast<void*>((intptr_t)i);
        g_item[i] = itemAdd(g_page, &it);
        all &= g_item[i] >= 0;
        for (std::string left = m.description; !left.empty();) {  // ViceMenu doesn't wrap: about 44 letters fit
            size_t n = left.size() > 44 ? left.rfind(' ', 44) : left.size();
            if (n == std::string::npos) n = left.size();
            const std::string line = left.substr(0, n);
            left.erase(0, n + 1);
            VhMenuItem info{};
            info.size = sizeof info;
            info.kind = VH_ITEM_INFO;
            info.label = line.c_str();
            itemAdd(g_page, &info);
        }
    }
    return all;
}

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 0;
    snprintf(out->id, sizeof out->id, "%s", kMenuMod.id);
    snprintf(out->name, sizeof out->name, "%s", kMenuMod.name);
    snprintf(out->version, sizeof out->version, "%s", kMenuMod.version);
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    using namespace menuitems;
    g_kero = api;
    kerooff::set(false);
    kerooff::g_clean = KEROSENE_API_HAS(api, get_state) && (api->get_state(api->context) & KEROSENE_STATE_CLEAN_MODE);
    for (int& want : g_keroWant) want = kNothing;
    const KeroMenu menu = api->menu_create(api->context, kMenuMod.name);
    for (int i = 0; i < kMenuItemCount; ++i) {
        const MenuItem& m = kMenuItems[i];
        const auto used = [](void* user, int32_t value) { menuUsed((int)(intptr_t)user, value); };
        void* const user = reinterpret_cast<void*>((intptr_t)i);
        if (m.kind == MenuItem::Switch) {
            g_keroItem[i] = api->add_toggle(api->context, menu, m.label, m.description, m.get(), used, user);
        } else if (m.kind == MenuItem::Choice) {
            int n = 0;
            const char* const* o = m.options(&n);
            g_keroItem[i] = api->add_list(api->context, menu, m.label, m.description, o, (uint32_t)n, m.get(), used, user);
        } else {
            g_keroItem[i] = api->add_int(api->context, menu, m.label, m.description, m.get(), m.min, m.max, m.step, "%d", used, user);
        }
    }
    g_keroTicks = api->register_tick(api->context, [](void*, double) {
        const KeroseneApiV1* const kero = g_kero;
        kerooff::g_clean = kero && KEROSENE_API_HAS(kero, get_state) && (kero->get_state(kero->context) & KEROSENE_STATE_CLEAN_MODE);
        for (int i = 0; i < kMenuItemCount; ++i) {
            if (g_keroWant[i] == kNothing) continue;
            keroSet(i, g_keroWant[i]);
            g_keroWant[i] = kNothing;
        }
    }, nullptr) == KEROSENE_OK;
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    menuitems::g_kero = nullptr;
    menuitems::g_keroTicks = kerooff::g_clean = false;
    kerooff::set(true);  // switched off or removed
    for (KeroItem& item : menuitems::g_keroItem) item = 0;
}
}
