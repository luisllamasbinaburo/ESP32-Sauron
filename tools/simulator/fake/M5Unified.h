// Just enough of M5Unified / M5GFX to run the Sauron sketch on a PC.
// The display is an RGB565 framebuffer the size of an M5StickC Plus screen (135x240).
#pragma once

#include "Arduino.h"
#include <algorithm>
#include <vector>

enum : uint16_t { TFT_BLACK = 0x0000, TFT_RED = 0xF800 };

namespace lgfx { struct swap565_t { uint8_t hi, lo; }; }   // byte-swapped RGB565, as in M5GFX

class SimDisplay
{
public:
	static constexpr int PANEL_W = 135, PANEL_H = 240;   // M5StickC Plus
	std::vector<uint16_t> px;

	int32_t width() const { return _w; }
	int32_t height() const { return _h; }
	void setRotation(uint8_t r)
	{
		_w = (r & 1) ? PANEL_H : PANEL_W;
		_h = (r & 1) ? PANEL_W : PANEL_H;
		px.assign(size_t(_w) * _h, 0);
	}
	void setBrightness(uint8_t) {}
	void fillScreen(uint16_t c) { std::fill(px.begin(), px.end(), c); }
	uint16_t readPixel(int32_t x, int32_t y) const { return px[size_t(y) * _w + x]; }

	void startWrite() {}
	void endWrite() {}
	void waitDMA() {}
	void pushImageDMA(int32_t x, int32_t y, int32_t w, int32_t h, const lgfx::swap565_t* data)
	{
		for (int32_t j = 0; j < h; j++)
			for (int32_t i = 0; i < w; i++)
			{
				const lgfx::swap565_t& c = data[size_t(j) * w + i];
				if (x + i >= 0 && x + i < _w && y + j >= 0 && y + j < _h)
					px[size_t(y + j) * _w + x + i] = uint16_t((c.hi << 8) | c.lo);
			}
	}

private:
	int32_t _w = PANEL_W, _h = PANEL_H;
};

// Buttons: main.cpp sets `pending`; update() latches it so wasPressed() is true for one frame
struct SimButton
{
	bool pending = false, down = false, prev = false;
	bool wasPressed() const { return down && !prev; }
};

struct SimM5
{
	struct Config {};
	SimDisplay Display;
	SimButton BtnA, BtnB;
	Config config() { return {}; }
	void begin(Config) { Display.setRotation(0); }
	void update()
	{
		for (SimButton* b : { &BtnA, &BtnB }) { b->prev = b->down; b->down = b->pending; }
	}
};
inline SimM5 M5;
