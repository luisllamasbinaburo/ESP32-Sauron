// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
// Settings for the Sauron sketch. The renderer itself is in SauronEye.h.
#pragma once

#include <stdint.h>

namespace Config {

constexpr uint8_t ROTATION = 1;          // landscape
constexpr uint8_t BRIGHTNESS = 160;      // 0..255

constexpr float INTENSITY = 0.8f;        // 0..1, overall heat of the fire
constexpr float SPEED = 1.0f;            // 0..3, animation speed
constexpr bool AUTO_LIGHTNING = true;    // random strikes every few seconds
constexpr uint32_t FLARE_MS = 1800;      // button A

// The frame is rendered in horizontal strips: while the display receives one
// strip by DMA, the next one is computed. Two strips of STRIP_ROWS lines.
constexpr uint16_t MAX_WIDTH = 320;
constexpr uint16_t STRIP_ROWS = 15;

constexpr uint32_t FRAME_MS = 33;        // frame cap (~30 fps)
constexpr uint32_t FPS_REPORT_MS = 2000; // print fps to Serial; 0 = off

} // namespace Config
