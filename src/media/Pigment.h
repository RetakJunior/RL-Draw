// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../../third_party/spectral/Spectra.h"
#include <QColor>
#include <algorithm>
#include <array>
#include <cmath>

namespace RL::Spectral
{
// Lift an sRGB sample to a reflectance using the Spectral.js basis. Keep
// spectra transient so a wet tile and the on-disk v2 format stay compact.
inline float linear(int channel)
{
    static const auto table = [] {
        std::array<float, 256> t;
        for (int i = 0; i < 256; ++i) {
            const float v = i / 255.f;
            t[i] = v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return table[channel];
}

inline int encode(float x)
{
    static const auto table = [] {
        std::array<int, 4097> t;
        for (int i = 0; i <= 4096; ++i) {
            const float v = i / 4096.f;
            t[i] = qRound(255 * (v <= .0031308f ? 12.92f * v : 1.055f * std::pow(v, 1 / 2.4f) - .055f));
        }
        return t;
    }();
    return table[qRound(std::clamp(x, 0.f, 1.f) * 4096)];
}

struct Sample {
    QRgb key = 0;
    float ks[bands] {};
    float strength = 0;
    void load(QRgb rgb)
    {
        key = rgb;
        float r = linear(qRed(rgb)), g = linear(qGreen(rgb)), b = linear(qBlue(rgb));
        const float w = std::min({ r, g, b });
        r -= w;
        g -= w;
        b -= w;
        const float c = std::min(g, b), m = std::min(r, b), y = std::min(r, g);
        r -= m + y;
        g -= c + y;
        b -= c + m;
        float luminance = 0;
        for (int i = 0; i < bands; ++i) {
            const float reflectance = std::clamp(
                w * W[i] + r * R[i] + g * G[i] + b * B[i] + c * C[i] + m * M[i] + y * Y[i], .002f, 1.f);
            ks[i] = (1 - reflectance) * (1 - reflectance) / (2 * reflectance);
            luminance += cieY[i] * reflectance;
        }
        strength = std::max(.03f, luminance);
    }
};

template <class Coefficient> inline QRgb reflect(Coefficient coefficient)
{
    // Independent bands can be vectorized on NEON/SSE. Preserve the
    // original summation order and all 38 wavelengths.
    float reflectance[bands];
    for (int i = 0; i < bands; ++i) {
        const float k = coefficient(i);
        reflectance[i] = 1 / (1 + k + std::sqrt(k * (k + 2)));
    }
    float x = 0, y = 0, z = 0;
    for (int i = 0; i < bands; ++i) {
        x += cieX[i] * reflectance[i];
        y += cieY[i] * reflectance[i];
        z += cieZ[i] * reflectance[i];
    }
    return qRgb(encode(3.240970f * x - 1.537383f * y - .498611f * z),
        encode(-.969244f * x + 1.875968f * y + .041555f * z),
        encode(.055630f * x - .203977f * y + 1.056972f * z));
}

inline QRgb mix(QRgb a, QRgb b, float t)
{
    a |= 0xff000000u;
    b |= 0xff000000u;
    if (a == b || t <= 0)
        return a;
    if (t >= 1)
        return b;
    // Independent caches avoid aliasing when two input colours hash to the same slot.
    static thread_local Sample left[128], right[128];
    Sample &u = left[(a * 2654435761u) >> 25], &v = right[(b * 2654435761u) >> 25];
    if (u.key != a)
        u.load(a);
    if (v.key != b)
        v.load(b);
    // Each dab adds a small mass. Weight K/S linearly in that mass so
    // subdividing the stroke does not suppress the incoming pigment.
    const float ca = (1 - t) * u.strength, cb = t * v.strength;
    const float f = cb / (ca + cb);
    return reflect([&](int i) { return u.ks[i] * (1 - f) + v.ks[i] * f; });
}

// Accumulate the entire contact patch in one pass. Converting back to sRGB
// after each bristle would bias the result toward the first pixels sampled.
struct Pickup {
    float mass = 0, weight = 0;
    float sum[bands] {};
    QRgb first = 0;
    bool varied = false;
    void add(float amount, QRgb color)
    {
        if (amount <= 0.f)
            return;
        color |= 0xff000000u;
        if (!first)
            first = color;
        if (!varied && first == color) {
            mass += amount;
            return;
        }
        if (!varied) {
            varied = true;
            accumulate(mass, first);
        }
        accumulate(amount, color);
        mass += amount;
    }
    void accumulate(float amount, QRgb color)
    {
        static thread_local Sample samples[128];
        auto &sample = samples[(color * 2654435761u) >> 25];
        if (sample.key != color)
            sample.load(color);
        const float w = amount * sample.strength;
        for (int i = 0; i < bands; ++i)
            sum[i] += w * sample.ks[i];
        weight += w;
    }
    QRgb color() const
    {
        if (!varied || weight <= 0.f)
            return first;
        const float scale = 1 / weight;
        return reflect([&](int i) { return sum[i] * scale; });
    }
};
}
