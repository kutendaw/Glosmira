// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Glosmira DSP core - small real-time-safe building blocks. No JUCE, no UI.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#if defined(_M_X64) || defined(__x86_64__)
 #include <immintrin.h>
#endif

namespace vf
{
inline constexpr double kPi = 3.14159265358979323846;

inline float dbToGain (float db) noexcept   { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept    { return 20.0f * std::log10 (std::max (g, 1.0e-7f)); }

/** Flushes denormals for the lifetime of the object (one per audio callback). */
class ScopedFlushDenormals
{
public:
   #if defined(_M_X64) || defined(__x86_64__)
    ScopedFlushDenormals() noexcept : saved (_mm_getcsr()) { _mm_setcsr (saved | 0x8040u); }
    ~ScopedFlushDenormals() { _mm_setcsr (saved); }
private:
    unsigned saved;
   #endif
};

/** Linear ramp towards a target; used for every continuous parameter. */
class Ramp
{
public:
    void prepare (double fs, double ms) noexcept { len = std::max (1, (int) (fs * ms * 0.001)); }
    void snap (float v) noexcept { cur = tgt = v; left = 0; }
    void set (float v) noexcept
    {
        if (v == tgt) return;
        tgt = v; left = len; inc = (tgt - cur) / (float) len;
    }
    float next() noexcept
    {
        if (left > 0) { cur += inc; if (--left == 0) cur = tgt; }
        return cur;
    }
    float skip (int n) noexcept
    {
        if (left > 0) { const int k = std::min (n, left); cur += inc * (float) k; left -= k; if (left == 0) cur = tgt; }
        return cur;
    }
    float value() const noexcept  { return cur; }
    float target() const noexcept { return tgt; }
    bool moving() const noexcept  { return left > 0; }
private:
    float cur = 0, tgt = 0, inc = 0;
    int left = 0, len = 1;
};

/** Click-free module switch: 0 = off (module skipped), 1 = fully on. */
class ModuleSwitch
{
public:
    void prepare (double fs) noexcept { r.prepare (fs, 12.0); }
    /** Returns true when the module has just been woken and must reset its state. */
    bool set (bool on) noexcept
    {
        const bool wake = on && r.value() == 0.0f && r.target() == 0.0f;
        r.set (on ? 1.0f : 0.0f);
        return wake;
    }
    void snap (bool on) noexcept { r.snap (on ? 1.0f : 0.0f); }
    bool idle() const noexcept { return r.value() == 0.0f && r.target() == 0.0f; }
    float next() noexcept { return r.next(); }
private:
    Ramp r;
};

/** Fades the input of delay-based effects in after a wake-up, so late copies never start abruptly. */
class WakeFade
{
public:
    void prepare (double fs) noexcept { step = (float) (1.0 / (fs * 0.012)); }
    void restart() noexcept { g = 0; }
    float next() noexcept { if (g < 1) g = std::min (1.0f, g + step); return g * g * (3 - 2 * g); }
private:
    float g = 1, step = 0.002f;
};

/** Power-of-two history buffer addressed by absolute sample index. */
class History
{
public:
    void prepare (int minSize)
    {
        size_t n = 1; while (n < (size_t) minSize) n <<= 1;
        data.assign (n, 0.0f); mask = (int64_t) n - 1;
    }
    void clear() noexcept { std::fill (data.begin(), data.end(), 0.0f); }
    void write (int64_t i, float v) noexcept { data[(size_t) (i & mask)] = v; }
    float operator[] (int64_t i) const noexcept { return data[(size_t) (i & mask)]; }
private:
    std::vector<float> data; int64_t mask = 0;
};

/** Windowed-sinc fractional interpolation: 16 taps, 128 phases, linear phase blending. */
class SincTable
{
public:
    static constexpr int taps = 16, half = taps / 2, phases = 128;
    explicit SincTable (double cutoff = 1.0) { design (cutoff); }

    void design (double cutoff)
    {
        const double beta = 7.0;
        for (int p = 0; p <= phases; ++p)
        {
            double sum = 0; std::array<double, taps> h {};
            for (int k = 0; k < taps; ++k)
            {
                const double t = (double) (k - half + 1) - (double) p / phases;
                const double x = kPi * t * cutoff, r = t / half;
                const double w = std::abs (r) < 1.0 ? bessel (beta * std::sqrt (1.0 - r * r)) / bessel (beta) : 0.0;
                h[(size_t) k] = w * (std::abs (x) < 1e-9 ? 1.0 : std::sin (x) / x);
                sum += h[(size_t) k];
            }
            for (int k = 0; k < taps; ++k) table[(size_t) p][(size_t) k] = (float) (h[(size_t) k] / sum);
        }
    }

    float read (const History& x, double pos) const noexcept
    {
        const double fl = std::floor (pos);
        const auto i = (int64_t) fl;
        const float fp = (float) ((pos - fl) * phases);
        if (fp < 1.0e-3f) return x[i];
        const int p = std::min ((int) fp, phases - 1);
        const float a = fp - (float) p;
        const auto& h0 = table[(size_t) p]; const auto& h1 = table[(size_t) p + 1];
        float s = 0;
        for (int k = 0; k < taps; ++k)
            s += x[i + k - half + 1] * (h0[(size_t) k] + a * (h1[(size_t) k] - h0[(size_t) k]));
        return s;
    }
private:
    static double bessel (double x)
    {
        double s = 1, t = 1;
        for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
        return s;
    }
    std::array<std::array<float, taps>, phases + 1> table {};
};

/** Topology-preserving state-variable filter; stays stable while modulated. */
// Equations: Andrew Simper (Cytomic), "Solving the continuous SVF equations using trapezoidal integration", 2013.
struct Svf
{
    enum class Type { lowpass, highpass, bell, lowShelf, highShelf };
    struct Coeffs
    {
        double g = 0, k = 1, a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0;

        static Coeffs make (Type t, double fs, double f, double q, double db = 0)
        {
            Coeffs c;
            f = std::clamp (f, 5.0, fs * 0.49); q = std::max (q, 0.05);
            const double A = std::pow (10.0, db / 40.0);
            c.g = std::tan (kPi * f / fs); c.k = 1.0 / q;
            switch (t)
            {
                case Type::lowpass:   c.m0 = 0; c.m1 = 0; c.m2 = 1; break;
                case Type::highpass:  c.m0 = 1; c.m1 = -c.k; c.m2 = -1; break;
                case Type::bell:      c.k = 1.0 / (q * A); c.m0 = 1; c.m1 = c.k * (A * A - 1); c.m2 = 0; break;
                case Type::lowShelf:  c.g /= std::sqrt (A); c.m0 = 1; c.m1 = c.k * (A - 1); c.m2 = A * A - 1; break;
                case Type::highShelf: c.g *= std::sqrt (A); c.m0 = A * A; c.m1 = c.k * (1 - A) * A; c.m2 = 1 - A * A; break;
            }
            c.a1 = 1.0 / (1.0 + c.g * (c.g + c.k)); c.a2 = c.g * c.a1; c.a3 = c.g * c.a2;
            return c;
        }
        /** Magnitude response in dB - used by both the tests and the EQ display. */
        double magnitudeDb (double f, double fs) const
        {
            const double w = std::tan (kPi * std::min (f, fs * 0.499) / fs) / g;
            const double dr = 1.0 - w * w, di = k * w, nr = m2, ni = m1 * w, den = dr * dr + di * di;
            const double re = m0 + (nr * dr + ni * di) / den, im = (ni * dr - nr * di) / den;
            return 10.0 * std::log10 (std::max (re * re + im * im, 1e-20));
        }
    };
    double s1 = 0, s2 = 0;
    void reset() noexcept { s1 = s2 = 0; }
    double process (double x, const Coeffs& c) noexcept
    {
        const double v3 = x - s2, v1 = c.a1 * s1 + c.a2 * v3, v2 = s2 + c.a2 * s1 + c.a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
};
} // namespace vf
