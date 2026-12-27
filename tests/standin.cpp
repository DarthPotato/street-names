// A stand-in ViceHook.dll for testing StreetNames.asi without the game: just the calls it uses. It answers the natives
// from Standin and draws text the way VISE's ViceHook does (Direct2D, DirectWrite). OLD_HOOK: without the font calls of 0.15.
#define VICEHOOK_BUILDING
#define STANDIN_API extern "C" __declspec(dllexport)
#include "standin.h"
#include "../sdk/inc/main.h"
#include <d2d1.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cmath>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
using Microsoft::WRL::ComPtr;
constexpr float W = 1920, H = 1080;

static Standin g;
STANDIN_API Standin* standin() { return &g; }

// ---- Natives ----
constexpr uint64_t NATIVE_PLAYER_PED_ID = 0x6471F11FF69D8A77, NATIVE_GET_ENTITY_COORDS = 0x6C660BB25792A0F9, NATIVE_GET_STREET_NAME_AT_COORD = 0x4B3E1B3FD14BEF8D,
                   NATIVE_IS_PED_SITTING_IN_ANY_VEHICLE = 0x124601077D955A79, NATIVE_IS_WAYPOINT_ACTIVE = 0x3954A11BDFD4E440, NATIVE_GET_WAYPOINT_COORDS = 0x3C0878C4D64CF2F8,
                   NATIVE_IS_CONTROL_JUST_PRESSED = 0xE224B6D0A7FBE8EF, NATIVE_IS_PED_RUNNING_MOBILE_PHONE_TASK = 0x7D0DA88AD501AD08,
                   NATIVE_IS_ENTITY_IN_WATER = 0x53BB98DC221A3EDA, NATIVE_IS_PED_SWIMMING = 0xED6A4B3D621CD89C, NATIVE_GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FE,
                   NATIVE_GET_ENTITY_MODEL = 0x6DEF2C9A2589560C, NATIVE_IS_THIS_MODEL_A_BOAT = 0xA48BC4EA86630383;
static uint64_t g_id, g_args[16], g_ret[16];
static int g_n;
void nativeInit(uint64_t id) { g_id = id; g_n = 0; }
void nativePush64(uint64_t c) { if (g_n < 16) g_args[g_n++] = c; }
uint64_t* nativeCall() {
    memset(g_ret, 0, sizeof g_ret);
    const auto spot = [](float x, float y) { const float v[3] = {x, y, 3}; memcpy(g_ret, v, sizeof v); };
    switch (g_id) {
    case NATIVE_PLAYER_PED_ID: g_ret[0] = g.nobody ? 0 : g.person; break;
    case NATIVE_GET_ENTITY_COORDS: spot(g.x, g.y); break;
    case NATIVE_GET_WAYPOINT_COORDS: spot(500, 2); break;
    case NATIVE_GET_STREET_NAME_AT_COORD: {
        float x; memcpy(&x, &g_args[0], 4);
        *(uint64_t*)g_args[2] = x != 500 ? g.street : g.wayStreet;
        *(uint64_t*)g_args[3] = x != 500 ? g.crossing : 0;
        break;
    }
    case NATIVE_IS_PED_SITTING_IN_ANY_VEHICLE: g_ret[0] = g.seated; break;
    case NATIVE_IS_WAYPOINT_ACTIVE: g_ret[0] = g.waypoint; break;
    case NATIVE_IS_CONTROL_JUST_PRESSED: g_ret[0] = g.reveal; break;
    case NATIVE_IS_PED_RUNNING_MOBILE_PHONE_TASK: g_ret[0] = g.phone; break;
    case NATIVE_IS_ENTITY_IN_WATER: g_ret[0] = g.inWater && g_args[0] == (g.seated ? 7u : 1u); break;
    case NATIVE_IS_PED_SWIMMING: g_ret[0] = g.swimming; break;
    case NATIVE_GET_VEHICLE_PED_IS_USING: g_ret[0] = g.seated ? 7 : 0; break;
    case NATIVE_GET_ENTITY_MODEL: g_ret[0] = 0x22E9AE3CD4DC5EFF; break;
    case NATIVE_IS_THIS_MODEL_A_BOAT: g_ret[0] = g.boat && g_args[0] == 0x22E9AE3CD4DC5EFF; break;
    default: g.log.push_back("UNKNOWN NATIVE " + std::to_string(g_id));
    }
    return g_ret;
}
BOOL nativeExists(uint64_t) { return TRUE; }

// ---- The rest ----
void scriptRegister(HMODULE, void (*m)()) { g.script = m; }
void scriptUnregister(HMODULE) { g.script = nullptr; }
void unloadHandlerRegister(HMODULE, void (*h)()) { g.leave = h; }
void scriptWait(DWORD) { SwitchToFiber(g.testFiber); }
void logLine(const char* s) { g.log.push_back(s); }
void showNotification(const char* s) { g.notes.push_back(s); }
uint32_t getGameVersion() { return 1794606036; }
BOOL getPadState(VhPad*) { return FALSE; }
int mapMarkerAdd(Vector3, uint32_t) { return ++g.markersAdded; }
BOOL mapMarkerName(int, uint32_t) { return TRUE; }
BOOL mapMarkerRemove(int) { ++g.markersGone; return TRUE; }
int menuPageAdd(HMODULE, const char*) { g.items.clear(); return 1; }
int menuItemAdd(int, const VhMenuItem* i) {
    g.items.push_back({i->kind, i->label ? i->label : "", i->options ? i->options : "", i->value, i->min, i->max, i->callback, i->ctx});
    return (int)g.items.size() - 1;
}
BOOL menuItemSet(int, int item, int v) { g.items[item].value = v; return TRUE; }

// ---- Text ----
struct Font { std::wstring key, family; ComPtr<IDWriteFontCollection> all; DWRITE_FONT_WEIGHT weight; DWRITE_FONT_STRETCH stretch; };
static std::vector<Font> g_fonts;
static IDWriteFactory3* dw() {
    static ComPtr<IDWriteFactory3> f;
    if (!f) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory3), reinterpret_cast<IUnknown**>(f.GetAddressOf()));
    return f.Get();
}
static std::wstring wide(const char* s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], (int)w.size());
    w.pop_back();
    return w;
}
static ComPtr<IDWriteTextFormat> format(int font, float px) {
    static const struct { const wchar_t* family; DWRITE_FONT_WEIGHT w; DWRITE_FONT_STRETCH s; } own[] = {
        {L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_NORMAL}, {L"Impact", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL},
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STRETCH_CONDENSED}, {L"Bahnschrift", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_SEMI_CONDENSED},
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_LIGHT, DWRITE_FONT_STRETCH_NORMAL}, {L"Georgia", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL}};
    ComPtr<IDWriteTextFormat> f;
    if (font >= 64 && font - 64 < (int)g_fonts.size()) {
        const Font& c = g_fonts[font - 64];
        dw()->CreateTextFormat(c.family.c_str(), c.all.Get(), c.weight, DWRITE_FONT_STYLE_NORMAL, c.stretch, px, L"en-us", &f);
    } else {
        const auto& o = own[font >= 0 && font < 6 ? font : 0];
        dw()->CreateTextFormat(o.family, nullptr, o.w, DWRITE_FONT_STYLE_NORMAL, o.s, px, L"en-us", &f);
    }
    if (f) f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    return f;
}
static float width(const char* s, float size, int font) {
    ComPtr<IDWriteTextLayout> l;
    const std::wstring w = wide(s);
    DWRITE_TEXT_METRICS m{};
    if (FAILED(dw()->CreateTextLayout(w.c_str(), (UINT32)w.size(), format(font, size * H).Get(), 1e6f, 1e6f, &l)) || FAILED(l->GetMetrics(&m))) return 0;
    return m.widthIncludingTrailingWhitespace / W;
}
STANDIN_API float standinRise(int font) {
    ComPtr<IDWriteTextLayout> l;
    DWRITE_LINE_METRICS m{};
    UINT32 n = 0;
    dw()->CreateTextLayout(L"Ag", 2, format(font, 100).Get(), 1e6f, 1e6f, &l);
    l->GetLineMetrics(&m, 1, &n);
    return m.baseline / 100;
}
STANDIN_API float standinWidth(const char* s, float size, int font) { return width(s, size, font); }
void drawText(const char* s, float x, float y, float size, uint32_t c, int a) { g.draws.push_back({s, x, y, size, c, a, 0}); }
void drawTextFont(const char* s, float x, float y, float size, uint32_t c, int a, int f) { g.draws.push_back({s, x, y, size, c, a, f}); }
float getTextWidth(const char* s, float size) { return width(s, size, 0); }
#ifdef OLD_HOOK
uint32_t getHookVersion() { return 0x000C00; }
#else
uint32_t getHookVersion() { return 0x001E00; }
VH_API float getTextWidthFont(const char* s, float size, int font) { return width(s, size, font); }
VH_API int createFont(const char* name, int weight, BOOL) {
    const std::wstring n = wide(name), key = n + L"|" + std::to_wstring(weight);
    for (size_t i = 0; i < g_fonts.size(); ++i) if (g_fonts[i].key == key) return 64 + (int)i;
    Font f{key, n, nullptr, (DWRITE_FONT_WEIGHT)(weight ? weight : 400), DWRITE_FONT_STRETCH_NORMAL};
    if (n.find(L'\\') != std::wstring::npos) {
        ComPtr<IDWriteFontFile> file; ComPtr<IDWriteFontSetBuilder> b; ComPtr<IDWriteFontFaceReference> ref; ComPtr<IDWriteFontFace3> face;
        ComPtr<IDWriteFontSet> set; ComPtr<IDWriteFontCollection1> all; ComPtr<IDWriteLocalizedStrings> names;
        wchar_t family[256];
        if (FAILED(dw()->CreateFontFileReference(n.c_str(), nullptr, &file)) || FAILED(dw()->CreateFontSetBuilder(&b)) ||
            FAILED(dw()->CreateFontFaceReference(file.Get(), 0, DWRITE_FONT_SIMULATIONS_NONE, &ref)) || FAILED(ref->CreateFontFace(&face)) ||
            FAILED(face->GetFamilyNames(&names)) || FAILED(names->GetString(0, family, 256)) || FAILED(b->AddFontFaceReference(ref.Get())) ||
            FAILED(b->CreateFontSet(&set)) || FAILED(dw()->CreateFontCollectionFromFontSet(set.Get(), &all))) return -1;
        f.family = family; f.all = all; f.stretch = face->GetStretch();
        if (!weight) f.weight = face->GetWeight();
    } else {
        ComPtr<IDWriteFontCollection> all; UINT32 i; BOOL there = FALSE;
        dw()->GetSystemFontCollection(&all, FALSE);
        if (FAILED(all->FindFamilyName(n.c_str(), &i, &there)) || !there) return -1;
    }
    g_fonts.push_back(f);
    return 63 + (int)g_fonts.size();
}
#endif

STANDIN_API bool standinPicture(const std::vector<Draw>* draws, const wchar_t* background, const wchar_t* out) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<IWICImagingFactory> wic; ComPtr<IWICBitmap> bmp; ComPtr<ID2D1Factory> d2d; ComPtr<ID2D1RenderTarget> rt;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    wic->CreateBitmap((UINT)W, (UINT)H, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf());
    if (FAILED(d2d->CreateWicBitmapRenderTarget(bmp.Get(), D2D1::RenderTargetProperties(), &rt))) return false;
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(0.45f, 0.6f, 0.75f));
    ComPtr<IWICBitmapDecoder> dec; ComPtr<IWICBitmapFrameDecode> frame; ComPtr<IWICFormatConverter> conv; ComPtr<ID2D1Bitmap> back;
    if (background && SUCCEEDED(wic->CreateDecoderFromFilename(background, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec)) && SUCCEEDED(dec->GetFrame(0, &frame)) &&
        SUCCEEDED(wic->CreateFormatConverter(&conv)) && SUCCEEDED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(rt->CreateBitmapFromWicBitmap(conv.Get(), nullptr, &back))) rt->DrawBitmap(back.Get(), D2D1::RectF(0, 0, W, H));
    ComPtr<ID2D1SolidColorBrush> brush;
    rt->CreateSolidColorBrush(D2D1::ColorF(0), &brush);
    for (const Draw& d : *draws) {
        const float px = d.size * H, x = d.x * W, y = d.y * H;
        auto f = format(d.font, px);
        f->SetTextAlignment(d.align == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : d.align == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
        const D2D1_RECT_F box = d.align == 1 ? D2D1::RectF(x - W, y, x + W, y + 2 * px) : d.align == 2 ? D2D1::RectF(x - W, y, x, y + 2 * px) : D2D1::RectF(x, y, x + W, y + 2 * px);
        brush->SetColor(D2D1::ColorF(d.rgba >> 8, (d.rgba & 255) / 255.0f));
        const std::wstring w = wide(d.text.c_str());
        rt->DrawText(w.c_str(), (UINT32)w.size(), f.Get(), box, brush.Get());
    }
    if (FAILED(rt->EndDraw())) return false;
    ComPtr<IWICStream> st; ComPtr<IWICBitmapEncoder> enc; ComPtr<IWICBitmapFrameEncode> fr;
    WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
    return SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(out, GENERIC_WRITE)) && SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
           SUCCEEDED(enc->Initialize(st.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(enc->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) &&
           SUCCEEDED(fr->SetSize((UINT)W, (UINT)H)) && SUCCEEDED(fr->SetPixelFormat(&pf)) && SUCCEEDED(fr->WriteSource(bmp.Get(), nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
}
