// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
//
// Procedural fiery eye. Display-independent: it fills RGB565 pixels and knows
// nothing about the screen, so the same code runs on the ESP32 and on a PC.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sauron {

enum class Palette : uint8_t { Fire, Ember, Ice };
constexpr uint8_t PaletteCount = 3;

class Eye {
public:
    Eye() = default;
    ~Eye();
    Eye(const Eye&) = delete;
    Eye& operator=(const Eye&) = delete;

    // Allocates the lookup tables (all memory is taken here, none per frame).
    // 16..512 pixels per axis. A failed begin() keeps the previous state.
    bool begin(uint16_t width, uint16_t height, uint32_t seed = 0x53415552u);
    void end();

    // Advances the animation to nowMs (a millis()-like clock, rollover safe).
    void beginFrame(uint32_t nowMs);
    // Renders rows [firstRow, firstRow + rowCount) of the current frame into
    // `pixels` (rowCount * width() values). Lets the caller render in strips.
    void renderRows(uint16_t* pixels, uint16_t firstRow, uint16_t rowCount) const;
    // beginFrame() + every row. `count` is in pixels.
    bool render(uint16_t* pixels, size_t count, uint32_t nowMs);

    void setIntensity(float intensity);   // 0..1, default 0.8
    void setSpeed(float speed);           // 0..3, default 1; 0 freezes the fire
    void setPalette(Palette palette);
    Palette palette() const { return palette_; }
    // true: byte-swapped RGB565, what SPI panels expect (push it as swap565_t)
    void setSwapBytes(bool swap);
    void setAutoGaze(bool enabled) { autoGaze_ = enabled; }
    void setGaze(float x, float y);       // -1..1; disables the automatic gaze
    void setAutoLightning(bool enabled) { autoLightning_ = enabled; }
    void triggerFlare(uint32_t durationMs = 1800);
    void strikeLightning();

    uint16_t width() const { return width_; }
    uint16_t height() const { return height_; }
    size_t memoryBytes() const;

private:
    struct Polar { uint16_t radius, angle; };
    struct Bolt { int16_t x0 = 0, x1 = 0; uint16_t life = 0, age = 0; uint8_t strength = 0, level = 0; bool active = false; };
    static constexpr int MaxBolts = 4;

    // Tables built by begin()
    Polar* geometry_ = nullptr;      // one quadrant: the eye is symmetric
    uint8_t* texture_ = nullptr;     // fibres in polar space [angle][radius]
    int16_t* boltSpan_ = nullptr;    // per bolt and column: lowest, highest row
    uint16_t quadW_ = 0, quadH_ = 0;
    uint16_t width_ = 0, height_ = 0;
    uint16_t colors_[256] = {};
    uint8_t irisGain_[256] = {}, haze_[256] = {}, coronaFall_[128] = {};

    // Settings
    uint32_t seed_ = 0;
    uint16_t speed_ = 256;
    float intensity_ = 0.8f, gazeX_ = 0, gazeY_ = 0;
    bool autoGaze_ = true, autoLightning_ = true, swap_ = false;
    Palette palette_ = Palette::Fire;

    // Animation state
    uint32_t previousMs_ = 0, animMs_ = 0, animFrac_ = 0, wallMs_ = 0;
    uint32_t flareRemaining_ = 0, flareDuration_ = 0, nextStrikeMs_ = 0, rng_ = 1;
    bool clockStarted_ = false, flarePending_ = false;
    Bolt bolts_[MaxBolts];

    // Per-frame values read by renderRows()
    int16_t edge_[512] = {};
    int8_t flicker_[512] = {};
    int32_t flowA_ = 0, flowB_ = 0, swirl_ = 0, bias_ = 0;
    int shiftX_ = 0, shiftY_ = 0;
    float pupilHalfHeight_ = 1, pupilHalfWidth_ = 0;

    void buildPalette();
    uint32_t nextRandom();
    int spawnBolt(int16_t x0, int16_t x1, float yStart, float yEnd, float roughness, uint8_t strength);
};

} // namespace sauron
