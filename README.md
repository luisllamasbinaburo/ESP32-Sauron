# ESP32-Sauron

A procedural, fiery eye for the M5StickC Plus: fibres of fire stream out of a black slit while lightning cracks across the screen.

<p align="center"><img src="docs/images/demo.gif" width="568" alt="Fiery eye with a vertical slit pupil, flame fibres and a lightning bolt, on an M5StickC Plus"></p>

<p align="center">
<img src="https://img.shields.io/badge/platform-ESP32-blue" alt="ESP32">
<img src="https://img.shields.io/badge/device-M5StickC%20Plus-orange" alt="M5StickC Plus">
<img src="https://img.shields.io/badge/framework-Arduino-00979D" alt="Arduino">
<img src="https://img.shields.io/badge/license-Apache--2.0-green" alt="Apache 2.0">
</p>

Everything on screen is computed live: there are no videos, sprites or stored frames. The trick is to do the expensive noise work once at startup and leave each frame with a few table reads per pixel. The eye then renders at the screen's full 240×135 resolution, and the next strip is computed while the previous one is still being sent to the display.

## Features

- Radial fibres of fire that flow outwards, with flame tongues around the iris.
- A lens-shaped black pupil with a frayed, white-hot edge.
- Procedural lightning: jagged bolts with branches, flickering out.
- Wandering gaze and a slow "breathing" glow.
- Fire, Ember and Ice palettes.
- Full-resolution rendering in strips, sent to the display by DMA.
- All memory reserved at startup (about 79 KB of tables plus two 9.6 KB strip buffers). Nothing is allocated per frame.
- A PC simulator that runs the same code and makes the images in this README.

<p align="center"><img src="docs/images/palettes.png" width="852" alt="The eye in the Fire, Ember and Ice palettes"></p>

## How it works

**Polar texture.** At startup, the renderer builds a 512×64 fibre texture in polar coordinates (angle × radius). Its value noise wraps around the angle, so there is no seam where a full turn meets itself. Ridged noise turns the soft noise into thin bright filaments. This is the only costly step, and it runs once.

**Polar map of one quadrant.** For each pixel of a quarter of the screen, the renderer stores its elliptical radius and angle. The eye is symmetric, so the other three quadrants are mirrored at render time. That is a quarter of the memory, and no `atan2` or `sqrt` per frame.

**Two layers flowing outwards.** Each pixel reads the texture twice: a slow, long layer and a faster, finer one that drifts around the eye. Both scroll along the radius, so the fire streams out of the pupil. They move at different speeds, so their product keeps changing rather than zooming like a tunnel.

**Iris, corona, pupil.** The iris edge is a per-angle table, refreshed each frame from slow noise, which makes the flame tongues. Inside the edge, the iris gets darker near the pupil and brighter at the rim. Outside, the flames fade into a dark red haze. The pupil is a lens-shaped slit whose edge the fibres fray, with a hot glow and a darker band around it.

**Lightning.** A bolt is a midpoint-displacement polyline. It is stored as the rows it covers in each screen column, so checking a pixel against a bolt costs two reads. Bolts and branches strike every few seconds, or with button A, and flicker out over a few hundred milliseconds.

**Heat to colour.** Everything above adds up to a "heat" value from 0 to 255, which a 256-entry RGB565 palette turns into a colour. Changing the palette only rebuilds those 256 entries.

**Strips and DMA.** The sketch renders the frame in strips of 15 rows into two small buffers. While the display receives one strip by DMA, the CPU computes the next.

On a PC, the new renderer costs about a quarter as much per pixel as the first prototype. The prototype hashed noise per pixel and rendered at 160×90, scaled up. Frame rate on the device has not been measured yet: the sketch prints it to the serial monitor.

## Hardware

| Device | Status |
|---|---|
| M5StickC Plus | 🟡 compiles, not tested on hardware |

It only uses the built-in screen and buttons: no wiring, Wi-Fi or sensors. M5Unified should also let it run on other M5Stack boards up to 320 px wide (`Config::MAX_WIDTH`), but no other board has been compiled or tested.

## Controls

| Button | Action |
|---|---|
| A (front, M5) | Flare and lightning strike |
| B (side) | Next palette: Fire → Ember → Ice |

## Getting started (Arduino IDE)

1. In **File → Preferences → Additional boards manager URLs**, add
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`.
2. In **Tools → Board → Boards Manager**, install **esp32 by Espressif Systems** (compiled with **4.0.0**).
3. In **Tools → Manage Libraries**, install **M5Unified** (0.3.1 or later), which also installs **M5GFX** (0.3.1 or later).
4. Open `Sauron/Sauron.ino`.
5. Select **Tools → Board → esp32 → M5StickCPlus** and the device's port, then upload.
6. Optional: open the serial monitor at 115200 baud to see the frame rate.

With `arduino-cli`:

```sh
arduino-cli compile -b esp32:esp32:m5stack_stickc_plus Sauron
```

## Configuration

`Sauron/Config.h`:

| Constant | Default | Meaning |
|---|---|---|
| `ROTATION` | `1` | Screen rotation (landscape) |
| `BRIGHTNESS` | `160` | Backlight, 0..255 |
| `INTENSITY` | `0.8` | Overall heat of the fire, 0..1 |
| `SPEED` | `1.0` | Animation speed, 0..3 (0 freezes the fire) |
| `AUTO_LIGHTNING` | `true` | Random strikes every 1.5–5 s |
| `FLARE_MS` | `1800` | Length of the flare on button A |
| `STRIP_ROWS` | `15` | Rows per DMA strip |
| `FRAME_MS` | `33` | Frame cap (~30 fps) |
| `FPS_REPORT_MS` | `2000` | Serial fps report interval; `0` turns it off |

The renderer (`SauronEye.h`) does not depend on Arduino or on the display, and works with any RGB565 screen. Call `begin(width, height)`, then `beginFrame(millis())` and `renderRows()` for each strip, or `render()` for a whole frame. It also has `setGaze()`, `setAutoGaze()`, `triggerFlare()` and `strikeLightning()`.

## Simulator

`tools/simulator` compiles the real sketch on a PC against a fake M5Unified. It runs the sketch with simulated time and a scripted press of button A, then writes `docs/images/demo.gif` and `docs/images/palettes.png`:

```sh
bash tools/simulator/make_images.sh
```

It needs CMake and a C++17 compiler. ImageMagick (`magick`) is optional and shrinks the images. See [the simulator README](tools/simulator/README.md).

## Project structure

```
Sauron/
├── Sauron.ino      setup/loop: buttons, strips and DMA, fps
├── Config.h        settings
├── SauronEye.h     the renderer (display-independent)
└── SauronEye.cpp
tools/simulator/    PC simulator that generates docs/images
```

## License

[Apache License 2.0](LICENSE). Made by [Luis Llamas](https://www.luisllamas.es).

This is original procedural fan art inspired by a fiery fantasy eye. It contains no film frames or third-party artwork.
