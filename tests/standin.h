// What the test sets and reads in the stand-in ViceHook.dll (standin.cpp).
#pragma once
#ifndef STANDIN_API
#define STANDIN_API extern "C" __declspec(dllimport)
#endif
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

struct Draw { std::string text; float x, y, size; uint32_t rgba; int align, font; };
struct Item { int kind; std::string label, options; int value, min, max; void (*callback)(int, int, int, void*); void* ctx; };
struct Standin {
    // set by the test
    float x = 1, y = 2;                  // the player's spot (not 500: that's the waypoint's)
    bool inWater = false, swimming = false, boat = false;
    uint32_t street = 0, crossing = 0, wayStreet = 0;  // what the street native answers for the player's spot and the waypoint's
    bool seated = false, waypoint = false, reveal = false, phone = false, nobody = false;
    int person = 1;                      // which character the player is
    // nobody: the game has no player ped (a load)
    // read by the test
    void (*script)() = nullptr;
    void (*leave)() = nullptr;           // the unload handler
    std::vector<Draw> draws;             // this frame's
    std::vector<std::string> notes, log;
    std::vector<Item> items;
    int markersAdded = 0, markersGone = 0;
    void* scriptFiber = nullptr;
    void* testFiber = nullptr;
};
STANDIN_API Standin* standin();
// The frame's draws over a picture, saved as PNG. False when it couldn't be made.
STANDIN_API bool standinPicture(const std::vector<Draw>* draws, const wchar_t* background, const wchar_t* out);
STANDIN_API float standinRise(int font);  // where that font's baseline is under the top it's drawn at, in font sizes
STANDIN_API float standinWidth(const char* text, float size, int font);  // in 0..1 of the window
