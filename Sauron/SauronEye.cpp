// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
#include "SauronEye.h"

#include <math.h>
#include <new>

namespace sauron {
namespace {

constexpr float Pi = 3.14159265358979f;
constexpr int AngleSteps = 512;     // texture columns around the iris
constexpr int TexRows = 64;         // texture rows along the radius (wraps)
constexpr int RadiusOne = 1024;     // radius units at the nominal iris edge
constexpr int RadiusMax = 4095;     // geometry is clamped here (r >> 4 fits a byte)
constexpr int BackgroundFrom = 2400; // beyond this radius only the haze is drawn
constexpr int RimWidth = 256;       // bright band just inside the iris edge
constexpr int CoronaReach = 700;    // how far flames reach beyond the edge
constexpr int BoltRows = 33;        // points of a lightning bolt (2^n + 1)

inline int clampByte(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

// Smooth value noise on a lattice that wraps every periodX / periodY cells
// (0 = no wrap). Only used to build tables, never per pixel.
float valueNoise(float x, float y, int32_t periodX, int32_t periodY, uint32_t seed) {
    const float fx = floorf(x), fy = floorf(y);
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    auto wrap = [](int32_t v, int32_t p) -> uint32_t {
        if (p <= 0) return uint32_t(v);
        const int32_t m = v % p;
        return uint32_t(m < 0 ? m + p : m);
    };
    const int32_t ix = int32_t(fx), iy = int32_t(fy);
    const uint32_t x0 = wrap(ix, periodX), x1 = wrap(ix + 1, periodX);
    const uint32_t y0 = wrap(iy, periodY), y1 = wrap(iy + 1, periodY);
    auto lattice = [seed](uint32_t a, uint32_t b) {
        return float(hash32(a * 0x9E3779B1u ^ hash32(b + seed)) >> 8) * (1.0f / 16777216.0f);
    };
    const float a = lattice(x0, y0), b = lattice(x1, y0);
    const float c = lattice(x0, y1), d = lattice(x1, y1);
    const float top = a + (b - a) * tx, bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

// Fibrous texture value: long ridges around the angle, slow change along the radius
float fibre(float x, float y, uint32_t seed) {
    const float warp = valueNoise(x * 6, y * 2, 6, 2, seed) - 0.5f;
    const float xw = x + warp * 0.035f;
    const float broad = valueNoise(xw * 20, y * 2, 20, 2, seed + 1);
    float ridge = 1 - fabsf(2 * valueNoise(xw * 56, y * 4, 56, 4, seed + 2) - 1);
    float fine = 1 - fabsf(2 * valueNoise(xw * 150, y * 6, 150, 6, seed + 3) - 1);
    ridge *= ridge; ridge *= ridge;
    fine = fine * fine * fine;
    return 0.45f * broad + 0.40f * ridge + 0.25f * fine;
}

struct Stop { uint8_t at, r, g, b; };
const Stop FireStops[] = {{0, 0, 0, 0}, {14, 24, 6, 3}, {40, 72, 10, 0}, {80, 150, 26, 0},
                          {120, 214, 62, 0}, {160, 250, 116, 8}, {200, 255, 172, 36},
                          {232, 255, 224, 112}, {255, 255, 250, 228}};
const Stop EmberStops[] = {{0, 0, 0, 0}, {14, 22, 3, 5}, {45, 78, 4, 3}, {90, 160, 12, 0},
                           {135, 226, 40, 0}, {180, 255, 92, 10}, {220, 255, 160, 52},
                           {255, 255, 226, 150}};
const Stop IceStops[] = {{0, 0, 0, 0}, {14, 3, 8, 22}, {45, 0, 30, 76}, {90, 0, 82, 152},
                         {135, 12, 150, 212}, {180, 52, 206, 242}, {220, 152, 240, 255},
                         {255, 240, 255, 255}};

} // namespace

Eye::~Eye() { end(); }

bool Eye::begin(uint16_t width, uint16_t height, uint32_t seed) {
    if (width < 16 || height < 16 || width > 512 || height > 512) return false;
    // Margin: the gaze shift reads up to 6% / 5% past the screen centre
    const uint16_t qw = uint16_t((width + 1) / 2 + width * 0.07f + 1);
    const uint16_t qh = uint16_t((height + 1) / 2 + height * 0.06f + 1);
    Polar* geometry = new (std::nothrow) Polar[size_t(qw) * qh];
    uint8_t* texture = new (std::nothrow) uint8_t[AngleSteps * TexRows];
    int16_t* spans = new (std::nothrow) int16_t[size_t(MaxBolts) * width * 2];
    if (!geometry || !texture || !spans) {
        delete[] geometry; delete[] texture; delete[] spans;
        return false;
    }

    // Elliptical polar map of one quadrant; the other three are mirrored at
    // render time. Angles in 1/512 turns, radius in 1/1024 of the iris radius.
    const float rx = width * 0.30f, ry = height * 0.37f;
    const float half = (width & 1) ? 0 : 0.5f, halfY = (height & 1) ? 0 : 0.5f;
    for (uint16_t y = 0; y < qh; ++y) {
        for (uint16_t x = 0; x < qw; ++x) {
            const float dx = (x + half) / rx, dy = (y + halfY) / ry;
            Polar& p = geometry[size_t(y) * qw + x];
            p.radius = uint16_t(clampf(sqrtf(dx * dx + dy * dy) * RadiusOne, 0, RadiusMax));
            p.angle = uint16_t(atan2f(dy, dx) * (AngleSteps / (2 * Pi)) + 0.5f);
        }
    }

    // Fibre texture in polar space, stretched to the full 0..255 range
    float low = 1e9f, high = -1e9f;
    for (int pass = 0; pass < 2; ++pass) {
        for (int a = 0; a < AngleSteps; ++a) {
            for (int r = 0; r < TexRows; ++r) {
                const float v = fibre(float(a) / AngleSteps, float(r) / TexRows, seed);
                if (pass == 0) { low = v < low ? v : low; high = v > high ? v : high; }
                else texture[a * TexRows + r] = uint8_t(clampByte(int((v - low) / (high - low) * 255)));
            }
        }
    }

    // Radial profiles: darker iris near the pupil, haze, corona falloff
    for (int i = 0; i < 256; ++i) {
        const float rn = i * 16.0f / RadiusOne;
        const float s = clampf((rn - 0.08f) / 0.67f, 0, 1);
        irisGain_[i] = uint8_t(110 + 145 * s * s * (3 - 2 * s));
        haze_[i] = uint8_t(rn < 1 ? 52 : 6 + 46 * expf(-2.5f * (rn - 1)));
    }
    for (int i = 0; i < 128; ++i) {
        const float k = clampf(1 - i * 8.0f / CoronaReach, 0, 1);
        coronaFall_[i] = uint8_t(255 * powf(k, 1.6f));
    }

    end();
    geometry_ = geometry; texture_ = texture; boltSpan_ = spans;
    width_ = width; height_ = height; quadW_ = qw; quadH_ = qh; seed_ = seed;
    rng_ = seed | 1;
    animMs_ = animFrac_ = wallMs_ = flareRemaining_ = flareDuration_ = 0;
    nextStrikeMs_ = 1200;
    clockStarted_ = flarePending_ = false;
    for (Bolt& b : bolts_) b = Bolt();
    buildPalette();
    beginFrame(0);
    clockStarted_ = false;
    return true;
}

void Eye::end() {
    delete[] geometry_; delete[] texture_; delete[] boltSpan_;
    geometry_ = nullptr; texture_ = nullptr; boltSpan_ = nullptr;
    width_ = height_ = quadW_ = quadH_ = 0;
}

size_t Eye::memoryBytes() const {
    if (!geometry_) return 0;
    return size_t(quadW_) * quadH_ * sizeof(Polar) + AngleSteps * TexRows +
           size_t(MaxBolts) * width_ * 2 * sizeof(int16_t);
}

void Eye::setIntensity(float value) {
    if (isfinite(value)) intensity_ = clampf(value, 0, 1);
}

void Eye::setSpeed(float value) {
    if (isfinite(value)) speed_ = uint16_t(clampf(value, 0, 3) * 256 + 0.5f);
}

void Eye::setGaze(float x, float y) {
    if (!isfinite(x) || !isfinite(y)) return;
    gazeX_ = clampf(x, -1, 1); gazeY_ = clampf(y, -1, 1);
    autoGaze_ = false;
}

void Eye::setPalette(Palette palette) {
    palette_ = palette;
    buildPalette();
}

void Eye::setSwapBytes(bool swap) {
    swap_ = swap;
    buildPalette();
}

void Eye::triggerFlare(uint32_t durationMs) {
    flareDuration_ = flareRemaining_ = durationMs > 30000 ? 30000 : durationMs;
    flarePending_ = durationMs != 0;
}

uint32_t Eye::nextRandom() {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return rng_;
}

void Eye::buildPalette() {
    const Stop* stops = palette_ == Palette::Ember ? EmberStops :
                        (palette_ == Palette::Ice ? IceStops : FireStops);
    int s = 0;
    for (int i = 0; i < 256; ++i) {
        while (stops[s + 1].at < i) ++s;
        const Stop& a = stops[s];
        const Stop& b = stops[s + 1];
        const int t = (i - a.at) * 256 / (b.at - a.at);
        const int r = a.r + ((b.r - a.r) * t >> 8);
        const int g = a.g + ((b.g - a.g) * t >> 8);
        const int bl = a.b + ((b.b - a.b) * t >> 8);
        const uint16_t c = uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (bl >> 3));
        colors_[i] = swap_ ? uint16_t((c >> 8) | (c << 8)) : c;
    }
}

// A bolt is stored as the rows it covers in each column, so testing a pixel
// against it costs two reads. Its shape comes from midpoint displacement.
int Eye::spawnBolt(int16_t x0, int16_t x1, float yStart, float yEnd, float roughness, uint8_t strength) {
    if (x0 < 0) x0 = 0;
    if (x1 >= width_) x1 = int16_t(width_ - 1);
    if (!boltSpan_ || x1 - x0 < 4) return -1;
    int slot = 0;
    for (int i = 0; i < MaxBolts; ++i) {
        if (!bolts_[i].active) { slot = i; break; }
        if (bolts_[i].age > bolts_[slot].age) slot = i;
    }
    auto unit = [this]() { return float(nextRandom() >> 8) * (1.0f / 16777216.0f); };
    float pts[BoltRows];
    pts[0] = yStart; pts[BoltRows - 1] = yEnd;
    for (int step = BoltRows - 1; step > 1; step >>= 1) {
        // sqrt keeps some jitter at the small scales: a jagged bolt, not a wavy line
        const float amp = roughness * sqrtf(float(step) / (BoltRows - 1));
        for (int i = step / 2; i < BoltRows; i += step)
            pts[i] = 0.5f * (pts[i - step / 2] + pts[i + step / 2]) + (unit() - 0.5f) * amp;
    }
    const float bow = roughness * (unit() - 0.5f) * 1.2f;
    for (int i = 0; i < BoltRows; ++i) {
        const float u = (i - 16) / 16.0f;
        pts[i] += bow * (1 - u * u);
    }
    int16_t* span = boltSpan_ + size_t(slot) * width_ * 2;
    int previous = int(pts[0] + 0.5f);
    for (int x = x0; x <= x1; ++x) {
        const float u = float(x - x0) * (BoltRows - 1) / (x1 - x0);
        int i = int(u);
        if (i > BoltRows - 2) i = BoltRows - 2;
        const int y = int(pts[i] + (pts[i + 1] - pts[i]) * (u - i) + 0.5f);
        const int lo = y < previous ? y : previous, hi = y > previous ? y : previous;
        span[x * 2] = int16_t(lo < -8 ? -8 : lo);
        span[x * 2 + 1] = int16_t(hi > height_ + 8 ? height_ + 8 : hi);
        previous = y;
    }
    Bolt& b = bolts_[slot];
    b.x0 = x0; b.x1 = x1; b.age = 0; b.life = uint16_t(260 + nextRandom() % 300);
    b.strength = strength; b.level = strength; b.active = true;
    return slot;
}

void Eye::strikeLightning() {
    if (!geometry_) return;
    auto unit = [this]() { return float(nextRandom() >> 8) * (1.0f / 16777216.0f); };
    const float w = width_, h = height_;
    const int16_t x0 = int16_t(w * (0.02f + 0.2f * unit())), x1 = int16_t(w * (0.78f + 0.2f * unit()));
    const float y0 = h * (0.25f + 0.5f * unit()), y1 = h * (0.25f + 0.5f * unit());
    const uint8_t strength = uint8_t(200 + nextRandom() % 56);
    const int slot = spawnBolt(x0, x1, y0, y1, h * 0.25f, strength);
    if (slot < 0) return;
    const int16_t* span = boltSpan_ + size_t(slot) * width_ * 2;
    // Branches fork from the main bolt towards one side
    const int branches = int(nextRandom() % 3);
    for (int i = 0; i < branches; ++i) {
        const int16_t xb = int16_t(x0 + (x1 - x0) * (0.2f + 0.6f * unit()));
        const float yb = 0.5f * (span[xb * 2] + span[xb * 2 + 1]);
        const float yEnd = yb + h * (unit() - 0.5f) * 0.6f;
        const int16_t len = int16_t(w * (0.1f + 0.18f * unit()));
        if (nextRandom() & 1) spawnBolt(xb, int16_t(xb + len), yb, yEnd, h * 0.12f, uint8_t(strength * 2 / 3));
        else spawnBolt(int16_t(xb - len), xb, yEnd, yb, h * 0.12f, uint8_t(strength * 2 / 3));
    }
}

void Eye::beginFrame(uint32_t nowMs) {
    if (!geometry_) return;
    const uint32_t elapsed = clockStarted_ ? nowMs - previousMs_ : 0;
    previousMs_ = nowMs;
    clockStarted_ = true;

    // Animation clock scaled by speed (Q8), wall clock for flare and lightning
    animFrac_ += uint32_t(uint64_t(elapsed) * speed_);
    animMs_ += animFrac_ >> 8;
    animFrac_ &= 255;
    wallMs_ += elapsed;
    if (!flarePending_)
        flareRemaining_ = elapsed >= flareRemaining_ ? 0 : flareRemaining_ - elapsed;
    flarePending_ = false;
    const float flare = flareDuration_ ? float(flareRemaining_) / flareDuration_ : 0;
    const float t = float(animMs_ % 3600000u) * 0.001f;
    const float power = clampf(intensity_ + flare * 0.45f, 0, 1.4f);

    // The two fibre layers flow outwards at different speeds, so the pattern
    // keeps changing instead of zooming like a tunnel.
    flowA_ = int32_t((uint64_t(animMs_) * 2560 / 1000) % (TexRows * 256));
    flowB_ = int32_t((uint64_t(animMs_) * 5900 / 1000) % (TexRows * 256));
    swirl_ = int32_t((uint64_t(animMs_) * 6 / 1000) % AngleSteps);

    // Flame tongues: the iris edge and brightness wander around the angle.
    // Noise every 4 angles, linear in between: smooth enough and 4x cheaper.
    const int16_t lift = int16_t(RadiusOne + flare * 170 + (power - 0.8f) * 120);
    for (int a = 0; a < AngleSteps; a += 4) {
        const float u = float(a) / AngleSteps;
        const float n = 0.6f * valueNoise(u * 14, t * 0.9f, 14, 0, seed_ + 11) +
                        0.4f * valueNoise(u * 40, t * 1.7f, 40, 0, seed_ + 12);
        edge_[a] = int16_t(lift + (n - 0.5f) * 520);
        flicker_[a] = int8_t((valueNoise(u * 24, t * 3, 24, 0, seed_ + 13) - 0.5f) * 60);
    }
    for (int a = 0; a < AngleSteps; a += 4) {
        const int next = (a + 4) & (AngleSteps - 1);
        for (int i = 1; i < 4; ++i) {
            edge_[a + i] = int16_t(edge_[a] + (edge_[next] - edge_[a]) * i / 4);
            flicker_[a + i] = int8_t(flicker_[a] + (flicker_[next] - flicker_[a]) * i / 4);
        }
    }
    const float breath = 8 * sinf(t * 2.1f) + 3 * sinf(t * 5.3f);
    bias_ = int32_t((power - 0.8f) * 70 + breath);

    const float gx = autoGaze_ ? sinf(t * 0.43f) * sinf(t * 0.17f + 1) : gazeX_;
    const float gy = autoGaze_ ? sinf(t * 0.31f) * 0.5f : gazeY_;
    shiftX_ = int(gx * width_ * 0.06f);
    shiftY_ = int(gy * height_ * 0.05f);
    pupilHalfHeight_ = height_ * (0.33f + 0.01f * sinf(t * 1.3f));
    pupilHalfWidth_ = width_ * (0.047f - 0.012f * (power - 0.8f) + 0.003f * sinf(t * 1.1f));

    // Lightning: bright strike, flickering decay
    if (autoLightning_ && int32_t(wallMs_ - nextStrikeMs_) >= 0) {
        strikeLightning();
        nextStrikeMs_ = wallMs_ + (flare > 0 ? 250 + nextRandom() % 600 : 1500 + nextRandom() % 3500);
    }
    for (int i = 0; i < MaxBolts; ++i) {
        Bolt& b = bolts_[i];
        if (!b.active) continue;
        const uint32_t age = b.age + elapsed;
        if (age >= b.life) { b.active = false; b.level = 0; continue; }
        b.age = uint16_t(age);
        const float k0 = age < 60 ? 1 : 1 - float(age - 60) / (b.life - 60);
        float k = k0 * (0.4f + 0.6f * k0);
        if (age > 100 && (hash32(age / 40 + i * 7 + seed_) & 3) == 0) k *= 0.5f;   // flicker
        b.level = uint8_t(b.strength * k);
    }
}

void Eye::renderRows(uint16_t* pixels, uint16_t firstRow, uint16_t rowCount) const {
    if (!geometry_ || !pixels) return;
    const int w = width_, h = height_;
    const int lipWidth = int(w * 0.03f * 256) + 1;   // px, Q8
    int lastRow = firstRow + rowCount;
    if (lastRow > h) lastRow = h;

    for (int y = firstRow; y < lastRow; ++y) {
        const int d2y = 2 * (y - shiftY_) + 1 - h;     // doubled distance to the centre
        int qy = (d2y < 0 ? -d2y : d2y) >> 1;
        if (qy >= quadH_) qy = quadH_ - 1;
        const bool flipY = d2y < 0;
        const Polar* row = geometry_ + size_t(qy) * quadW_;

        // A lens-shaped slit: sharp tips, widest in the middle
        const float py = d2y * 0.5f / pupilHalfHeight_;
        const float open = 1 - py * py;
        const int halfSlit = open > 0 ? int(pupilHalfWidth_ * open * 256) : 0;
        const int lipGain = open > -0.2f ? int(240 * clampf((open + 0.2f) / 0.6f, 0, 1)) : 0;

        // Bolts that light this row
        int boltCount = 0;
        int boltIndex[MaxBolts];
        for (int i = 0; i < MaxBolts; ++i)
            if (bolts_[i].active && bolts_[i].level) boltIndex[boltCount++] = i;

        uint16_t* out = pixels + size_t(y - firstRow) * w;
        for (int x = 0; x < w; ++x) {
            const int d2x = 2 * (x - shiftX_) + 1 - w;
            const int adx = d2x < 0 ? -d2x : d2x;
            int qx = adx >> 1;
            if (qx >= quadW_) qx = quadW_ - 1;
            const Polar p = row[qx];
            const int r = p.radius;
            int a = d2x < 0 ? 256 - p.angle : p.angle;
            if (flipY) a = (AngleSteps - a) & (AngleSteps - 1);

            int heat, fib = 0, A = 128;
            if (r >= BackgroundFrom) {
                heat = haze_[r >> 4];
            } else {
                // Layer A: long slow fibres, interpolated along the radius
                const uint8_t* column = texture_ + a * TexRows;
                const int32_t ra = r * 10 - flowA_;
                const int ia = (ra >> 8) & (TexRows - 1), fa = (ra >> 4) & 15;
                A = column[ia] + (((column[(ia + 1) & (TexRows - 1)] - column[ia]) * fa) >> 4);
                // Layer B: finer, faster, drifting slowly around the eye
                const uint8_t* columnB = texture_ + ((a + swirl_) & (AngleSteps - 1)) * TexRows;
                const int32_t rb = r * 22 - flowB_;
                const int ib = (rb >> 8) & (TexRows - 1), fb = (rb >> 4) & 15;
                const int B = columnB[ib] + (((columnB[(ib + 1) & (TexRows - 1)] - columnB[ib]) * fb) >> 4);
                fib = (A * B * 3) >> 9;
                if (fib > 255) fib = 255;

                const int d = r - edge_[a] + (128 - A) * 3;   // ragged boundary
                if (d < 0) {
                    heat = (irisGain_[r >> 4] * (48 + fib)) >> 8;
                    if (d > -RimWidth) heat += ((RimWidth + d) * 80) >> 8;
                    heat += flicker_[a] >> 1;
                } else {
                    const int fall = d < 1024 ? coronaFall_[d >> 3] : 0;
                    // Starts where the iris rim ends (no seam), then fades out
                    const int flame = fib + 76 + flicker_[a];
                    heat = haze_[r >> 4] + ((fall * (flame < 0 ? 0 : flame)) >> 8);
                }
                heat += bias_;
            }

            if (lipGain) {
                // px from the slit (Q8), with the fibres fraying its edge
                const int dist = (adx << 7) - halfSlit + (A - 128) * 4;
                if (dist < 0) heat = fib >> 4;             // the void, barely textured
                else if (dist < lipWidth) {
                    const int k = (lipWidth - dist) * 256 / lipWidth;   // 256 at the edge
                    heat += (k * k >> 8) * lipGain >> 8;
                } else if (dist < lipWidth * 4) {
                    // A darker band around the glow makes the slit read as deep
                    // (faded with lipGain so it ends smoothly past the tips)
                    heat -= (lipWidth * 4 - dist) * lipGain / (lipWidth * 10);
                }
            }

            for (int i = 0; i < boltCount; ++i) {
                const Bolt& b = bolts_[boltIndex[i]];
                if (x < b.x0 || x > b.x1) continue;
                const int16_t* span = boltSpan_ + (size_t(boltIndex[i]) * w + x) * 2;
                const int gap = y < span[0] ? span[0] - y : (y > span[1] ? y - span[1] : 0);
                if (gap == 0) heat += b.level;
                else if (gap == 1) heat += (b.level * 3) >> 2;
                else if (gap == 2) heat += b.level / 3;
                else if (gap == 3) heat += b.level >> 3;
            }
            out[x] = colors_[clampByte(heat)];
        }
    }
}

bool Eye::render(uint16_t* pixels, size_t count, uint32_t nowMs) {
    if (!geometry_ || !pixels || count < size_t(width_) * height_) return false;
    beginFrame(nowMs);
    renderRows(pixels, 0, height_);
    return true;
}

} // namespace sauron
