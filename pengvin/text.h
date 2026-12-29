// Draws a line of text with its shadow into a picture, with the fonts that come with the mod or the player's own font file.
// The same sizes, spacing and shadows as fonts.h and drawShadowed() in the Windows version.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "third_party/stb_truetype.h"
#pragma GCC diagnostic pop

namespace text {

// The next letter of a UTF-8 text, and TEXT moved past it. 0 at the end, -1 when it isn't UTF-8.
inline int next(const char** text) {
    const unsigned char* p = (const unsigned char*)*text;
    if (!*p) return 0;
    int more = *p < 0x80 ? 0 : *p >= 0xC2 && *p < 0xE0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : *p >= 0xF0 && *p < 0xF5 ? 3 : -1;
    if (more < 0) return -1;
    int code = more == 0 ? *p : *p & (0x3F >> more);
    for (int i = 1; i <= more; ++i) {
        if ((p[i] & 0xC0) != 0x80) return -1;
        code = code << 6 | (p[i] & 0x3F);
    }
    if ((more == 2 && code < 0x800) || (more == 3 && (code < 0x10000 || code > 0x10FFFF)) || (code >= 0xD800 && code < 0xE000)) return -1;
    *text += more + 1;
    return code;
}

inline bool valid(const char* text) {
    int c;
    while ((c = next(&text)) > 0) {}
    return c == 0;
}

struct Font {
    stbtt_fontinfo info;
    bool ok = false;
    float scale = 1.0f;    // so that every font looks as large as Segoe UI
    float larger = 1.0f;   // for a small-looking font: already in SCALE, and for the space between the lines
    bool tight = false;    // its space is so narrow that "at NW" reads as one word

    // How high a letter is, in font sizes.
    float high(int letter, float em) const {
        int x0, y0, x1, y1;
        return stbtt_GetCodepointBox(&info, letter, &x0, &y0, &x1, &y1) ? y1 * em : 0;
    }

    bool load(const uint8_t* data, size_t size, float largerBy = 1.0f, bool narrowSpace = false) {
        ok = false;
        const int at = size > 64 ? stbtt_GetFontOffsetForIndex(data, 0) : -1;
        if (at < 0 || (size_t)at + 12 > size) return false;
        const int tables = data[at + 4] << 8 | data[at + 5];  // a file cut short: every table must be in it
        if ((size_t)at + 12 + 16u * tables > size) return false;
        for (int i = 0; i < tables; ++i) {
            const uint8_t* t = data + at + 12 + 16 * i;
            const uint64_t from = (uint32_t)t[8] << 24 | t[9] << 16 | t[10] << 8 | t[11], len = (uint32_t)t[12] << 24 | t[13] << 16 | t[14] << 8 | t[15];
            if (from + len > size) return false;
        }
        if (!stbtt_InitFont(&info, data, at)) return false;
        const float em = stbtt_ScaleForMappingEmToPixels(&info, 1.0f);
        if (!(em > 0) || !isfinite(em)) return false;
        float h = 0, x = 0;
        const uint32_t os2 = stbtt__find_table((stbtt_uint8*)data, at, "OS/2");
        if (os2 && os2 + 90 <= size && (data[os2] << 8 | data[os2 + 1]) >= 2) {
            x = (int16_t)(data[os2 + 86] << 8 | data[os2 + 87]) * em;
            h = (int16_t)(data[os2 + 88] << 8 | data[os2 + 89]) * em;
        }
        if (h <= 0 || x <= 0) h = high('H', em), x = high('x', em);
        larger = scale = largerBy;
        tight = narrowSpace;
        if (h > 0 && x > 0) scale *= fminf(1.7f, fmaxf(0.7f, 1.2f / (h + x)));
        return ok = true;
    }

    // How wide TEXT is at PIXELS (the font's size), and each letter given to EACH(glyph, x).
    template <class Each>
    float walk(const char* text, float pixels, Each each) const {
        const float k = stbtt_ScaleForMappingEmToPixels(&info, pixels);
        float x = 0;
        int before = 0;
        for (int c; (c = next(&text)) > 0;) {
            const int glyph = stbtt_FindGlyphIndex(&info, c);
            if (before) x += k * stbtt_GetGlyphKernAdvance(&info, before, glyph);
            each(glyph, x);
            int advance, left;
            stbtt_GetGlyphHMetrics(&info, glyph, &advance, &left);
            x += k * advance;
            before = glyph;
        }
        return x;
    }
    float width(const char* text, float pixels) const { return walk(text, pixels, [](int, float) {}); }
};

struct Picture {
    uint8_t* rgba = nullptr;
    int width = 0, height = 0;
    int left = 0, top = 0;  // where its corner goes, from the start of the text on its baseline
    void clear() { free(rgba); *this = Picture(); }
};

constexpr int kMostWide = 4096, kMostHigh = 1024;

struct Shade { float x, y, strength; };  // a black copy under the text: how far off, in pixels

// TEXT in GREY (0..1) over its SHADES. FRACTION: where in a pixel it starts, 0..1. False when there's nothing to draw or no memory.
inline bool draw(const Font& font, const char* text, float pixels, float fraction, float grey, const Shade* shades, int count, Picture* out) {
    out->clear();
    if (!font.ok || !text[0] || !(pixels >= 1) || pixels > 512) return false;
    const float k = stbtt_ScaleForMappingEmToPixels(&font.info, pixels);
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
    font.walk(text, pixels, [&](int glyph, float x) {
        int a, b, c, d;
        stbtt_GetGlyphBitmapBoxSubpixel(&font.info, glyph, k, k, fraction + x - floorf(fraction + x), 0, &a, &b, &c, &d);
        const int at = (int)floorf(fraction + x);
        if (c <= a || d <= b) return;
        if (at + a < x0) x0 = at + a;
        if (at + c > x1) x1 = at + c;
        if (b < y0) y0 = b;
        if (d > y1) y1 = d;
    });
    if (x1 <= x0 || y1 <= y0) return false;
    float reachL = 0, reachT = 0, reachR = 0, reachB = 0;
    for (int i = 0; i < count; ++i) {
        reachL = fminf(reachL, shades[i].x); reachR = fmaxf(reachR, shades[i].x);
        reachT = fminf(reachT, shades[i].y); reachB = fmaxf(reachB, shades[i].y);
    }
    const int padL = 2 + (int)ceilf(-reachL), padT = 2 + (int)ceilf(-reachT), padR = 2 + (int)ceilf(reachR), padB = 2 + (int)ceilf(reachB);
    const int w = x1 - x0 + padL + padR, h = y1 - y0 + padT + padB;
    if (w > kMostWide || h > kMostHigh) return false;
    float* ink = (float*)calloc((size_t)w * h, sizeof(float));
    float* dark = (float*)calloc((size_t)w * h, sizeof(float));
    uint8_t* one = (uint8_t*)malloc((size_t)w * h);
    out->rgba = (uint8_t*)malloc((size_t)w * h * 4);
    if (!ink || !dark || !one || !out->rgba) { free(ink); free(dark); free(one); out->clear(); return false; }

    font.walk(text, pixels, [&](int glyph, float x) {
        const float sub = fraction + x - floorf(fraction + x);
        int a, b, c, d;
        stbtt_GetGlyphBitmapBoxSubpixel(&font.info, glyph, k, k, sub, 0, &a, &b, &c, &d);
        const int gw = c - a, gh = d - b, px = (int)floorf(fraction + x) + a - x0 + padL, py = b - y0 + padT;
        if (gw <= 0 || gh <= 0 || px < 0 || py < 0 || px + gw > w || py + gh > h) return;
        stbtt_MakeGlyphBitmapSubpixel(&font.info, one, gw, gh, gw, k, k, sub, 0, glyph);
        for (int j = 0; j < gh; ++j)
            for (int i = 0; i < gw; ++i) {
                float& to = ink[(size_t)(py + j) * w + px + i];
                to += (one[j * gw + i] / 255.0f) * (1 - to);  // a script font's letters run into each other
            }
    });

    for (int n = 0; n < count; ++n) {  // each shade: the ink moved by a part of a pixel too
        const int ix = (int)floorf(shades[n].x), iy = (int)floorf(shades[n].y);
        const float fx = shades[n].x - ix, fy = shades[n].y - iy;
        const auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? 0.0f : ink[(size_t)y * w + x]; };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int sx = x - ix, sy = y - iy;
                const float m = (at(sx, sy) * (1 - fx) + at(sx - 1, sy) * fx) * (1 - fy) + (at(sx, sy - 1) * (1 - fx) + at(sx - 1, sy - 1) * fx) * fy;
                float& to = dark[(size_t)y * w + x];
                to += m * shades[n].strength * (1 - to);
            }
    }
    for (size_t i = 0; i < (size_t)w * h; ++i) {
        const float t = ink[i], a = t + dark[i] * (1 - t);
        const uint8_t c = (uint8_t)lroundf(255 * grey * (count ? (a > 0 ? t / a : 0) : 1));  // no shadow: the text's colour everywhere
        uint8_t* p = out->rgba + 4 * i;
        p[0] = p[1] = p[2] = c;
        p[3] = (uint8_t)lroundf(255 * a);
    }
    free(ink); free(dark); free(one);
    out->width = w;
    out->height = h;
    out->left = x0 - padL;
    out->top = y0 - padT;
    return true;
}

}  // namespace text
