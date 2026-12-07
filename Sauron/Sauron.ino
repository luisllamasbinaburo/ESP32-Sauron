// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
//
// A procedural fiery eye for the M5StickC Plus: fibres of fire flowing out of
// a black slit, flame tongues, lightning and a wandering gaze.
// Button A: flare and lightning. Button B: Fire / Ember / Ice palette.

#include <M5Unified.h>
#include "Config.h"
#include "SauronEye.h"

sauron::Eye eye;
bool ready = false;

// Two strips: one is rendered while the other is being sent by DMA
uint16_t strips[2][Config::MAX_WIDTH * Config::STRIP_ROWS];

uint32_t fpsStart = 0, fpsFrames = 0, fpsRenderMs = 0;

void setup() {
    auto config = M5.config();
    M5.begin(config);
    M5.Display.setRotation(Config::ROTATION);
    M5.Display.setBrightness(Config::BRIGHTNESS);
    M5.Display.fillScreen(TFT_BLACK);

    eye.setSwapBytes(true);   // SPI panels take RGB565 big-endian
    eye.setIntensity(Config::INTENSITY);
    eye.setSpeed(Config::SPEED);
    eye.setAutoLightning(Config::AUTO_LIGHTNING);
    ready = M5.Display.width() <= Config::MAX_WIDTH &&
            eye.begin(M5.Display.width(), M5.Display.height());
    if (!ready) {
        M5.Display.fillScreen(TFT_RED);
        Serial.println("Sauron: display too wide or not enough RAM");
        return;
    }
    Serial.printf("Sauron: %dx%d, %u bytes of tables\n",
                  eye.width(), eye.height(), unsigned(eye.memoryBytes()));
    fpsStart = millis();
}

void drawFrame() {
    const int w = eye.width(), h = eye.height();
    M5.Display.startWrite();
    int buffer = 0;
    for (int y = 0; y < h; y += Config::STRIP_ROWS) {
        const int rows = (h - y) < Config::STRIP_ROWS ? (h - y) : Config::STRIP_ROWS;
        eye.renderRows(strips[buffer], y, rows);
        // Waits for the previous strip, then sends this one in the background
        M5.Display.pushImageDMA(0, y, w, rows, (const lgfx::swap565_t*)strips[buffer]);
        buffer ^= 1;
    }
    M5.Display.waitDMA();
    M5.Display.endWrite();
}

void reportFps(uint32_t renderMs) {
    if (!Config::FPS_REPORT_MS) return;
    ++fpsFrames;
    fpsRenderMs += renderMs;
    const uint32_t now = millis();
    if (now - fpsStart < Config::FPS_REPORT_MS) return;
    Serial.printf("%.1f fps, %u ms per frame (render + transfer)\n",
                  fpsFrames * 1000.0f / (now - fpsStart), unsigned(fpsRenderMs / fpsFrames));
    fpsStart = now;
    fpsFrames = fpsRenderMs = 0;
}

void loop() {
    M5.update();
    if (!ready) { delay(100); return; }

    if (M5.BtnA.wasPressed()) {
        eye.triggerFlare(Config::FLARE_MS);
        eye.strikeLightning();
    }
    if (M5.BtnB.wasPressed()) {
        const uint8_t next = (uint8_t(eye.palette()) + 1) % sauron::PaletteCount;
        eye.setPalette(static_cast<sauron::Palette>(next));
    }

    const uint32_t started = millis();
    eye.beginFrame(started);
    drawFrame();
    const uint32_t elapsed = millis() - started;
    reportFps(elapsed);
    if (elapsed < Config::FRAME_MS) delay(Config::FRAME_MS - elapsed);
}
