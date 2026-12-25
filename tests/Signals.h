// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "engine/VocalEngine.h"
#include <functional>
#include <random>
#include <vector>

namespace sig
{
using Buf = std::vector<float>;
inline double midiHz (double m) { return 440.0 * std::pow (2.0, (m - 69) / 12); }
inline double cents (double a, double b) { return 1200 * std::log2 (a / b); }

/** Source-filter voice: glottal pulse train with jitter-free phase through three formants. */
inline Buf voice (double fs, double sec, const std::function<double (double)>& midi, double level = 0.3, double breath = 0.01,
                  const std::array<double, 3>& formants = { 700, 1220, 2600 })
{
    const int n = (int) (fs * sec); Buf out ((size_t) n); double ph = 0;
    std::mt19937 rng (1); std::normal_distribution<double> nd (0, 1);
    std::array<vf::Svf, 3> f; std::array<vf::Svf::Coeffs, 3> c;
    for (size_t i = 0; i < 3; ++i) c[i] = vf::Svf::Coeffs::make (vf::Svf::Type::bell, fs, formants[i], 6.0, 22.0 - 4.0 * (double) i);
    double peak = 1e-9;
    for (int i = 0; i < n; ++i)
    {
        const double f0 = midiHz (midi (i / fs)); ph += f0 / fs; ph -= std::floor (ph);
        double x = 0;       // band-limited, -12 dB/oct source
        for (int h = 1; h * f0 < std::min (8000.0, fs * 0.45) && h < 60; ++h) x += std::cos (2 * vf::kPi * h * ph) / (h * h);
        x += breath * nd (rng);
        for (size_t k = 0; k < 3; ++k) x = f[k].process (x, c[k]);
        out[(size_t) i] = (float) x; peak = std::max (peak, std::abs (x));
    }
    for (auto& v : out) v *= (float) (level / peak);
    return out;
}

/** Tracks pitch with the detector; returns {time (s), midi or -1} per frame. */
struct Pt { double t; double midi; };
inline std::vector<Pt> track (const Buf& x, double fs)
{
    vf::PitchDetector d; d.prepare (fs); std::vector<Pt> r;
    for (float v : x) if (d.push (v)) { const auto& f = d.frame(); r.push_back ({ f.centre / fs, f.voiced ? 69 + 12 * std::log2 (f.f0 / 440.0) : -1 }); }
    return r;
}
inline double meanMidi (const std::vector<Pt>& p, double a, double b)
{
    double s = 0; int n = 0; for (auto& q : p) if (q.t >= a && q.t < b && q.midi > 0) { s += q.midi; ++n; } return n ? s / n : -1;
}

inline Buf run (const Buf& in, double fs, const std::function<void (vf::ParamValues&)>& setup, int block = 256, vf::VocalEngine* eng = nullptr)
{
    static thread_local std::unique_ptr<vf::VocalEngine> own; if (! eng) { own = std::make_unique<vf::VocalEngine>(); eng = own.get(); eng->prepare (fs); }
    vf::ParamValues p; setup (p); Buf l = in, r = in;
    for (size_t i = 0; i < l.size(); i += (size_t) block) eng->process (l.data() + i, r.data() + i, (int) std::min<size_t> ((size_t) block, l.size() - i), p, 120);
    return l;
}
inline double rms (const Buf& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) (b - a)); }
/** Amplitude of one frequency (Hann-windowed DFT bin). */
inline double tone (const Buf& x, double fs, double f, size_t a, size_t b)
{
    double re = 0, im = 0, w = 0;
    for (size_t i = a; i < b; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * vf::kPi * (double) (i - a) / (double) (b - a)); const double p = 2 * vf::kPi * f * (double) i / fs; re += h * x[i] * std::cos (p); im += h * x[i] * std::sin (p); w += h; }
    return 2 * std::sqrt (re * re + im * im) / w;
}
}
