// The part of PengVIn's native mod interface (ABI v1) that Street Names uses, written for this mod from the published
// layout. Only what is used has a type; the rest is counted in 8-byte cells, so that every offset is right. The host only
// ever adds fields at the end, and says how large its tables are (size).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace pv {

constexpr uint32_t kAbi = 1;

struct Text {  // UTF-8, with its length, not zero-terminated
    const uint8_t* data;
    size_t len;
};

enum Level : uint8_t { Error = 0, Warn = 1, Info = 2 };
constexpr uint32_t kPadDown = 1u << 7;

using OnSwitch = void (*)(uintptr_t user, uint32_t id, bool value);
using OnNumber = void (*)(uintptr_t user, uint32_t id, int64_t value);
using OnChoice = void (*)(uintptr_t user, uint32_t id, uint32_t index);

struct Config {  // the mod's settings, shown and kept by PengVIn's launcher
    uintptr_t ctx;
    uint32_t (*addSwitch)(uintptr_t ctx, Text key, Text label, Text about, bool usual, OnSwitch changed, uintptr_t user);
    uint32_t (*addNumber)(uintptr_t ctx, Text key, Text label, Text about, int64_t usual, int64_t least, int64_t most, int64_t step,
                          OnNumber changed, uintptr_t user);
    void* addFloat;
    uint32_t (*addChoice)(uintptr_t ctx, Text key, Text label, Text about, const Text* options, size_t count, uint32_t usual,
                          OnChoice changed, uintptr_t user);
    void* addButton;
    bool (*getSwitch)(uintptr_t ctx, uint32_t id);
    void* setSwitch;
    int64_t (*getNumber)(uintptr_t ctx, uint32_t id);
    void* setNumber;
    void* getFloat;
    void* setFloat;
    uint32_t (*getChoice)(uintptr_t ctx, uint32_t id);
    void* setChoice;
};

struct Natives {
    void* resolve;
    bool (*exists)(uint64_t hash);
    bool (*invoke)(uint64_t hash, const uint64_t* args, size_t count, uint64_t* results, size_t room);
    bool (*onScriptThread)();
    void* scriptThread;
};

struct Pad {
    uint32_t buttons;
    float leftTrigger, rightTrigger, leftX, leftY, rightX, rightY;
};

struct Input {
    uintptr_t ctx;
    void* focus;
    void* blockTitle;
    void* isKeyDown;
    bool (*pad)(uint32_t slot, Pad* out);
    void* rest[4];
};

struct Host {
    uint32_t abi, size;
    uintptr_t titleBase;
    uint32_t titleSize, titleStamp;
    Text modId, dataDir;
    uintptr_t ctx;
    void (*log)(uintptr_t ctx, uint8_t level, Text line);
    void (*toast)(uintptr_t ctx, Text line, uint32_t ms);
    void* actions[2];
    Config config;
    Natives natives;
    void* memory[7];
    void* hooks[8];
    Input input;
    void* audio[22];
    void* events[4];
    void* world[7];
    Text modDir;
    // More follows; this mod uses none of it.
};

// What the mod draws on, once a frame, on a thread of its own. In pixels.
struct Surface {
    uint32_t size;
    uintptr_t ctx;
    float width, height;
    void* shapes[3];
    void (*text)(uintptr_t ctx, float x, float y, Text line, float scale, float r, float g, float b, float a, int32_t align);
    void* measure;
    void* image;
    void* clips[2];
    // A picture of the mod's own: RGBA, 8 bits each, the colour not multiplied by the alpha.
    uint32_t (*canvasCreate)(uintptr_t ctx, uint32_t width, uint32_t height);
    int32_t (*canvasUpdate)(uintptr_t ctx, uint32_t id, const uint8_t* rgba, size_t bytes, uint32_t stride);
    int32_t (*canvasDraw)(uintptr_t ctx, uint32_t id, float x, float y, float w, float h, float r, float g, float b, float a);
    void (*canvasDestroy)(uintptr_t ctx, uint32_t id);
};

struct Callbacks {
    uint32_t size;
    uintptr_t user;
    void (*tick)(uintptr_t user, uint32_t frame, double seconds, bool playerReady);  // the game's script thread
    void (*overlay)(uintptr_t user, const Surface* surface);
    void* onKey;
    void* onMouse;
    void* onGamepad;
    void (*shutdown)(uintptr_t user);
};

static_assert(sizeof(void*) == 8, "64-bit only");
static_assert(sizeof(Text) == 16 && sizeof(Pad) == 28 && sizeof(Callbacks) == 64, "PengVIn's sizes");
static_assert(sizeof(Config) == 112 && sizeof(Natives) == 40 && sizeof(Input) == 72, "PengVIn's sizes");

}  // namespace pv
