# Sauron simulator

Runs the real `Sauron` sketch on a PC and records the screen, to make the images in the main README.

## Build and run

```sh
cmake -S tools/simulator -B tools/simulator/build
cmake --build tools/simulator/build --config Release
tools/simulator/build/Release/sauron_sim docs/images   # Windows (MSVC)
tools/simulator/build/sauron_sim docs/images           # Linux / macOS
```

Or all in one, including the ImageMagick compression step:

```sh
bash tools/simulator/make_images.sh
```

## Output

| File | Content |
|---|---|
| `demo.gif` | 8 s at 15 fps: automatic lightning, then button A (flare and lightning) at 4 s |
| `palettes.png` | Fire, Ember and Ice, after pressing button B |

Both are drawn inside a plain M5StickC Plus body held sideways.

## How it works

- `main.cpp` includes `Sauron.ino` itself, and CMake compiles `SauronEye.cpp`.
- `fake/Arduino.h` makes time simulated: `millis()` only advances when the sketch calls `delay()`, so each run produces exactly the same frames.
- `fake/M5Unified.h` provides a 240×135 RGB565 framebuffer with `pushImageDMA()`, plus two buttons that `main.cpp` presses.
- `GifWriter.h` is a small GIF encoder. The fire uses a single 256-colour ramp, so the frames fit a GIF palette without dithering.
