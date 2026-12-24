// The fonts the player can choose from, and how to draw each one at the same apparent size on the same baseline.
// ViceHook 0.15 and newer (and VISE) make a font from a family installed in Windows or from a font file (createFont).
// ViceHook 0.11 to 0.14 only has a few built in. Older ones, and fonts this PC lacks, draw as Plain.
// The first one comes with the plugin.
#pragma once
#include <windows.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <string>
#include <vector>
#include "files.h"
#include "main.h"
#pragma comment(lib, "dwrite.lib")

namespace fonts {
using Microsoft::WRL::ComPtr;

struct Choice {
    const char* name;       // in the menus, and font= in the settings file
    const wchar_t* family;  // as Windows names it; null: not one of Windows'
    int weight;
    int builtIn;            // drawTextFont's number for it before ViceHook 0.15, 0: none
    float larger = 1.0f;    // for a font so narrow that it looks small at the others' height
    bool tight = false;     // its space is so narrow that "at NW" reads as one word
};
const Choice kChoices[] = {
    {"Vice City", nullptr, 0, 0, 1.15f, true},  // Yellowtail, in the plugin: see bundled(). font=default means this one
    {"Plain", nullptr, 0, 0},               // ViceHook's own (Segoe UI SemiBold)
    {"SignPainter", nullptr, 0, 0, 1.25f},  // not in Windows: see signPainter()
    {"Segoe Script", L"Segoe Script", 700, 0},
    {"Segoe Print", L"Segoe Print", 700, 0},
    {"Ink Free", L"Ink Free", 700, 0},
    {"Gabriola", L"Gabriola", 700, 0, 1.15f},
    {"Comic Sans", L"Comic Sans MS", 700, 0},
    {"Franklin Gothic", L"Franklin Gothic", 500, 0},
    {"Bahnschrift", L"Bahnschrift", 600, 3},
    {"Impact", L"Impact", 400, 1},
    {"Georgia", L"Georgia", 700, 5},
};
constexpr int kCount = (int)(sizeof kChoices / sizeof *kChoices);
constexpr int kViceCity = 0, kPlain = 1, kSignPainter = 2;

// Where a line goes: SIZE and the baseline are Plain's; another font is scaled to look as large.
struct Face {
    int id = 0;            // drawTextFont's number; 0: Plain, through drawText
    float scale = 1.0f;
    float rise = 1.079f;   // from the top drawText is given down to the baseline, in font sizes (Segoe UI's)
    float larger = 1.0f;   // Choice's: already in SCALE, and for the space between the lines
    bool tight = false;    // Choice's
};

struct Api {
    int (*createFont)(const char*, int, BOOL) = nullptr;
    void (*drawTextFont)(const char*, float, float, float, uint32_t, int, int) = nullptr;
    float (*getTextWidthFont)(const char*, float, int) = nullptr;
    Api() {
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        if (!vh) return;
        createFont = reinterpret_cast<decltype(createFont)>(GetProcAddress(vh, "createFont"));
        drawTextFont = reinterpret_cast<decltype(drawTextFont)>(GetProcAddress(vh, "drawTextFont"));
        getTextWidthFont = reinterpret_cast<decltype(getTextWidthFont)>(GetProcAddress(vh, "getTextWidthFont"));
    }
};
inline const Api& api() { static const Api a; return a; }

inline std::string utf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

inline bool isFile(const std::wstring& name) {
    if (name.size() < 5) return false;
    const wchar_t* end = name.c_str() + name.size() - 4;
    return !_wcsicmp(end, L".otf") || !_wcsicmp(end, L".ttf") || !_wcsicmp(end, L".ttc");
}

inline IDWriteFactory* factory() {
    static ComPtr<IDWriteFactory> f;
    static const HRESULT made = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(f.GetAddressOf()));
    return SUCCEEDED(made) ? f.Get() : nullptr;
}

inline bool installed(const wchar_t* family, int weight, DWRITE_FONT_METRICS* m) {
    ComPtr<IDWriteFontCollection> all;
    ComPtr<IDWriteFontFamily> fam;
    ComPtr<IDWriteFont> font;
    UINT32 i = 0;
    BOOL there = FALSE;
    if (!factory() || FAILED(factory()->GetSystemFontCollection(&all, FALSE)) || FAILED(all->FindFamilyName(family, &i, &there)) || !there) return false;
    if (FAILED(all->GetFontFamily(i, &fam)) ||
        FAILED(fam->GetFirstMatchingFont((DWRITE_FONT_WEIGHT)(weight ? weight : 400), DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font))) return false;
    font->GetMetrics(m);
    return true;
}

inline bool inFile(const std::wstring& path, DWRITE_FONT_METRICS* m) {
    ComPtr<IDWriteFontFile> file;
    ComPtr<IDWriteFontFace> face;
    BOOL ok = FALSE;
    DWRITE_FONT_FILE_TYPE type;
    DWRITE_FONT_FACE_TYPE faceType;
    UINT32 n = 0;
    if (!factory() || FAILED(factory()->CreateFontFileReference(path.c_str(), nullptr, &file)) || FAILED(file->Analyze(&ok, &type, &faceType, &n)) || !ok || !n) return false;
    IDWriteFontFile* files[] = {file.Get()};
    if (FAILED(factory()->CreateFontFace(faceType, 1, files, 0, DWRITE_FONT_SIMULATIONS_NONE, &face))) return false;
    face->GetMetrics(m);
    return true;
}

// SignPainter House Script isn't part of Windows and isn't ours to give away: it's used when the player has it, as a file
// next to the plugin (signpainter*.otf, .ttf or .ttc) or installed.
inline std::wstring signPainter() {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW(files::path(L"signpainter*").c_str(), &d);
    std::wstring found;
    if (h != INVALID_HANDLE_VALUE) {
        do if (isFile(d.cFileName)) found = d.cFileName; while (found.empty() && FindNextFileW(h, &d));
        FindClose(h);
    }
    DWRITE_FONT_METRICS m;
    for (const wchar_t* family : {L"SignPainter HouseScript", L"SignPainter-HouseScript", L"SignPainter"})
        if (found.empty() && installed(family, 0, &m)) found = family;
    return found;
}

// One of the files in the plugin (font.rc), written next to it when it isn't there.
inline bool unpack(HMODULE self, int id, const wchar_t* name) {
    const HRSRC r = FindResourceW(self, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));  // RT_RCDATA
    const HGLOBAL g = r ? LoadResource(self, r) : nullptr;
    const void* data = g ? LockResource(g) : nullptr;
    const DWORD size = data ? SizeofResource(self, r) : 0;
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (size && files::info(name, &a) && a.nFileSizeLow == size) return true;
    FILE* f = size ? files::open(name, L"wb") : nullptr;
    if (!f) return false;
    const bool ok = fwrite(data, 1, size, f) == size;
    return fclose(f) == 0 && ok;
}
// The font the plugin comes with, and its licence (which wants to go with it). ViceHook makes fonts from files only. Empty when it can't be written.
inline std::wstring bundled(HMODULE self) {
    unpack(self, 2, L"StreetNames-font-license.txt");
    return unpack(self, 1, L"StreetNames.ttf") ? L"StreetNames.ttf" : L"";
}

// So that every font looks as large as Segoe UI: H and X are how high those letters are, in font sizes.
inline float evened(float h, float x) {
    return h > 0 && x > 0 ? (std::min)(1.7f, (std::max)(0.7f, 1.2f / (h + x))) : 1.0f;
}

// NAME: a font file next to the plugin (or with its whole path), or a family. False, and FACE Plain, when this PC
// or this ViceHook can't.
inline bool make(const std::wstring& name, const Choice& choice, Face* face) {
    *face = Face();
    if (name.empty() || !api().drawTextFont) return false;
    const bool file = isFile(name);
    const std::wstring path = !file ? name : name.find(L':') != std::wstring::npos || name[0] == L'\\' ? name : files::path(name.c_str());
    const int id = api().createFont ? api().createFont(utf8(path).c_str(), choice.weight, FALSE) : choice.builtIn;
    if (id <= 0) return false;
    face->id = id;
    face->larger = face->scale = choice.larger;
    face->tight = choice.tight;
    DWRITE_FONT_METRICS m = {};
    if ((file ? inFile(path, &m) : installed(path.c_str(), choice.weight, &m)) && m.designUnitsPerEm) {
        const float em = m.designUnitsPerEm;
        face->rise = (m.ascent + m.lineGap) / em;
        face->scale *= evened(m.capHeight / em, m.xHeight / em);
    }
    return true;
}
}  // namespace fonts
