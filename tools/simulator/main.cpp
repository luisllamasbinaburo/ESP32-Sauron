// PC simulator for the Sauron sketch.
//
// Compiles the real sketch (Sauron.ino + SauronEye.cpp) against fake Arduino / M5Unified
// headers, runs it with simulated time and scripted button presses, and records the screen
// inside a drawn M5StickC Plus body:
//   demo.gif      the animation shown at the top of the README (auto lightning, then a flare)
//   palettes.png  Fire, Ember and Ice side by side
//
// Usage: sauron_sim <output folder>

#include "Arduino.h"
#include "M5Unified.h"
#include "../../Sauron/Sauron.ino"

#include "GifWriter.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

// ---------------------------------------------------------------- device frame

static constexpr int SCREEN_W = SimDisplay::PANEL_H, SCREEN_H = SimDisplay::PANEL_W;   // landscape
static constexpr int PAD_X = 22, PAD_Y = 14, BEZEL = 5;
static constexpr int IMG_W = SCREEN_W + 2 * PAD_X, IMG_H = SCREEN_H + 2 * PAD_Y;
static constexpr int SCALE = 2;       // PNG zoom
static constexpr int GIF_SCALE = 1;   // fire changes every pixel: a 2x GIF is several MB

static constexpr uint32_t TRANSPARENT_KEY = 0x01000000;   // not a real RGB888 colour
static constexpr uint32_t BODY = 0xFF6A13, BODY_EDGE = 0xC4500C, BEZEL_COLOR = 0x0A0A0C;

static bool InRoundRect(int x, int y, int x0, int y0, int w, int h, int r)
{
	if (x < x0 || y < y0 || x >= x0 + w || y >= y0 + h) return false;
	int cx = x < x0 + r ? x0 + r : (x >= x0 + w - r ? x0 + w - r - 1 : x);
	int cy = y < y0 + r ? y0 + r : (y >= y0 + h - r ? y0 + h - r - 1 : y);
	return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

static uint32_t Rgb888(uint16_t c)
{
	uint32_t r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
	return (r << 16) | (g << 8) | b;
}

// Screen contents drawn inside a stick-shaped body, held sideways (no logos, just the shape)
static std::vector<uint32_t> ComposeFrame()
{
	std::vector<uint32_t> img(IMG_W * IMG_H, TRANSPARENT_KEY);
	for (int y = 0; y < IMG_H; y++)
		for (int x = 0; x < IMG_W; x++)
		{
			uint32_t c = TRANSPARENT_KEY;
			if (InRoundRect(x, y, 0, 0, IMG_W, IMG_H, 18)) c = BODY_EDGE;
			if (InRoundRect(x, y, 2, 2, IMG_W - 4, IMG_H - 4, 16)) c = BODY;
			if (InRoundRect(x, y, PAD_X - BEZEL, PAD_Y - BEZEL, SCREEN_W + 2 * BEZEL, SCREEN_H + 2 * BEZEL, 4)) c = BEZEL_COLOR;
			img[y * IMG_W + x] = c;
		}
	for (int y = 0; y < SCREEN_H; y++)
		for (int x = 0; x < SCREEN_W; x++)
			img[(y + PAD_Y) * IMG_W + x + PAD_X] = Rgb888(M5.Display.readPixel(x, y));
	return img;
}

// Several frames side by side, with a transparent gap
static std::vector<uint32_t> SideBySide(const std::vector<std::vector<uint32_t>>& frames, int gap, int& w)
{
	const int n = (int)frames.size();
	w = n * IMG_W + (n - 1) * gap;
	std::vector<uint32_t> img(size_t(w) * IMG_H, TRANSPARENT_KEY);
	for (int i = 0; i < n; i++)
		for (int y = 0; y < IMG_H; y++)
			for (int x = 0; x < IMG_W; x++)
				img[size_t(y) * w + i * (IMG_W + gap) + x] = frames[i][y * IMG_W + x];
	return img;
}

// ---------------------------------------------------------------- PNG (stored deflate, no zlib needed)

static uint32_t Crc32(const uint8_t* data, size_t len, uint32_t crc = 0)
{
	crc = ~crc;
	for (size_t i = 0; i < len; i++)
	{
		crc ^= data[i];
		for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
	}
	return ~crc;
}

static void WritePng(const std::string& path, const std::vector<uint32_t>& img, int imgW, int imgH)
{
	const int w = imgW * SCALE, h = imgH * SCALE;
	std::vector<uint8_t> raw;
	for (int y = 0; y < h; y++)
	{
		raw.push_back(0);   // filter: none
		for (int x = 0; x < w; x++)
		{
			uint32_t c = img[size_t(y / SCALE) * imgW + x / SCALE];
			bool clear = c == TRANSPARENT_KEY;
			raw.push_back(clear ? 0 : (c >> 16) & 255);
			raw.push_back(clear ? 0 : (c >> 8) & 255);
			raw.push_back(clear ? 0 : c & 255);
			raw.push_back(clear ? 0 : 255);
		}
	}

	std::vector<uint8_t> z = { 0x78, 0x01 };
	for (size_t pos = 0; pos < raw.size(); pos += 65535)
	{
		size_t n = std::min<size_t>(65535, raw.size() - pos);
		z.push_back(pos + n == raw.size() ? 1 : 0);
		z.push_back(uint8_t(n & 255)); z.push_back(uint8_t(n >> 8));
		z.push_back(uint8_t(~n & 255)); z.push_back(uint8_t((~n >> 8) & 255));
		z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
	}
	uint32_t a = 1, b = 0;
	for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
	uint32_t adler = (b << 16) | a;
	for (int i = 3; i >= 0; i--) z.push_back((adler >> (i * 8)) & 255);

	FILE* f = fopen(path.c_str(), "wb");
	if (!f) { printf("Cannot write %s\n", path.c_str()); return; }
	auto be32 = [&](uint32_t v) { uint8_t t[4] = { uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v) }; fwrite(t, 1, 4, f); };
	auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
		be32((uint32_t)data.size());
		std::vector<uint8_t> td(type, type + 4);
		td.insert(td.end(), data.begin(), data.end());
		fwrite(td.data(), 1, td.size(), f);
		be32(Crc32(td.data(), td.size()));
	};
	fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
	std::vector<uint8_t> ihdr = { uint8_t(w >> 24), uint8_t(w >> 16), uint8_t(w >> 8), uint8_t(w),
		uint8_t(h >> 24), uint8_t(h >> 16), uint8_t(h >> 8), uint8_t(h), 8, 6, 0, 0, 0 };
	chunk("IHDR", ihdr);
	chunk("IDAT", z);
	chunk("IEND", {});
	fclose(f);
	printf("Wrote %s\n", path.c_str());
}

// ---------------------------------------------------------------- GIF

static int Distance(uint32_t a, uint32_t b)
{
	const int dr = int((a >> 16) & 255) - int((b >> 16) & 255);
	const int dg = int((a >> 8) & 255) - int((b >> 8) & 255);
	const int db = int(a & 255) - int(b & 255);
	return dr * dr * 3 + dg * dg * 4 + db * db * 2;
}

// The fire uses one 256-colour ramp, so the frames fit a GIF palette almost exactly;
// if the device body pushes them over 256, the rarest colours map to the nearest kept one.
static void WriteGif(const std::string& path, const std::vector<std::vector<uint32_t>>& frames, int delayCs)
{
	std::unordered_map<uint32_t, size_t> count;
	for (auto& f : frames)
		for (uint32_t c : f)
			if (c != TRANSPARENT_KEY) count[c]++;
	std::vector<std::pair<size_t, uint32_t>> byUse;
	for (auto& kv : count) byUse.push_back({ kv.second, kv.first });
	std::sort(byUse.rbegin(), byUse.rend());

	std::vector<uint32_t> palette = { 0 };   // index 0: transparent
	for (size_t i = 0; i < byUse.size() && palette.size() < 256; i++) palette.push_back(byUse[i].second);
	std::unordered_map<uint32_t, uint8_t> index = { { TRANSPARENT_KEY, 0 } };
	for (auto& kv : count)
	{
		int best = 1;
		for (int i = 1; i < (int)palette.size(); i++)
			if (Distance(kv.first, palette[i]) < Distance(kv.first, palette[best])) best = i;
		index[kv.first] = (uint8_t)best;
	}

	GifWriter gif;
	if (!gif.Open(path.c_str(), IMG_W, IMG_H, GIF_SCALE, palette)) { printf("Cannot write %s\n", path.c_str()); return; }
	gif.SetTransparent(0);
	std::vector<uint8_t> idx(IMG_W * IMG_H);
	for (auto& f : frames)
	{
		for (size_t i = 0; i < f.size(); i++) idx[i] = index[f[i]];
		gif.AddFrame(idx, delayCs);
	}
	gif.Close();
	printf("Wrote %s (%zu frames, %zu colours, %zu kept)\n", path.c_str(), frames.size(), count.size(), palette.size() - 1);
}

// ---------------------------------------------------------------- script

static constexpr int DEMO_LOOPS = 240;    // 8 s at the sketch's 33 ms frame cap
static constexpr int FLARE_LOOP = 120;    // button A at 4 s
static constexpr int GIF_EVERY = 2;       // record every second frame: 15 fps keeps the GIF small

// Runs one loop() of the sketch; the sketch itself advances the clock with delay()
static void Frame(bool pressA = false, bool pressB = false)
{
	M5.BtnA.pending = pressA;
	M5.BtnB.pending = pressB;
	loop();
}

int main(int argc, char** argv)
{
	std::string out = argc > 1 ? argv[1] : ".";
	if (!out.empty() && out.back() != '/' && out.back() != '\\') out += '/';

	g_simMillis = 0;
	setup();
	if (!ready) { printf("Sketch setup failed\n"); return 1; }

	std::vector<std::vector<uint32_t>> frames;
	const auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < DEMO_LOOPS; i++)
	{
		Frame(i == FLARE_LOOP);
		if (i % GIF_EVERY == 0) frames.push_back(ComposeFrame());
	}
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	printf("%d frames in %.0f ms on this PC (including the recording)\n", DEMO_LOOPS, ms);
	WriteGif(out + "demo.gif", frames, GIF_EVERY * (int)Config::FRAME_MS / 10);

	// One frame of each palette, a moment apart so the fire is not identical
	std::vector<std::vector<uint32_t>> shots;
	for (int p = 0; p < sauron::PaletteCount; p++)
	{
		for (int i = 0; i < 20; i++) Frame(false, p > 0 && i == 0);
		shots.push_back(ComposeFrame());
	}
	int w;
	const auto strip = SideBySide(shots, 16, w);
	WritePng(out + "palettes.png", strip, w, IMG_H);
	return 0;
}
