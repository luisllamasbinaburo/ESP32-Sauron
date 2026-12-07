// Minimal Arduino API for the PC simulator: simulated time and a silent Serial,
// so every run produces exactly the same frames.
#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <math.h>
#include <cstdint>
#include <cstdio>

inline uint32_t g_simMillis = 0;

inline void SimAdvance(uint32_t ms) { g_simMillis += ms; }
inline uint32_t millis() { return g_simMillis; }
inline void delay(uint32_t ms) { SimAdvance(ms); }

struct SimSerial
{
	void begin(unsigned long) {}
	void println(const char*) {}
	template <typename... T> void printf(const char*, T...) {}
};
inline SimSerial Serial;
