// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// vf_render in.wav out.wav [param=value ...]   Offline render through the real engine (PCM16/24/float WAV).
// vf_render --track in.wav                     Prints "time midi" for every pitch frame.
#include "engine/VocalEngine.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

struct Wav { int fs = 0; std::vector<float> l, r; };
static bool load (const char* path, Wav& w)
{
    std::ifstream f (path, std::ios::binary); std::vector<unsigned char> d ((std::istreambuf_iterator<char> (f)), {});
    if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4)) return false;
    const auto u32 = [&] (size_t p) { return (uint32_t) d[p] | (uint32_t) d[p + 1] << 8 | (uint32_t) d[p + 2] << 16 | (uint32_t) d[p + 3] << 24; };
    int ch = 0, bits = 0, fmt = 0;
    for (size_t p = 12; p + 8 <= d.size();)
    {
        const size_t len = u32 (p + 4), b = p + 8;
        if (! std::memcmp (&d[p], "fmt ", 4) && b + 16 <= d.size()) { fmt = d[b] | d[b + 1] << 8; ch = d[b + 2]; w.fs = (int) u32 (b + 4); bits = d[b + 14]; if (fmt == 0xFFFE && b + 26 <= d.size()) fmt = d[b + 24]; }
        if (! std::memcmp (&d[p], "data", 4) && ch > 0)
        {
            const size_t by = (size_t) bits / 8, n = std::min (len, d.size() - b) / (by * (size_t) ch);
            const auto smp = [&] (size_t q) -> float { if (fmt == 3) { float v; std::memcpy (&v, &d[q], 4); return v; } int32_t v = 0; for (size_t k = 0; k < by; ++k) v |= (int32_t) ((uint32_t) d[q + k] << (8 * (4 - by + k))); return (float) (v / 2147483648.0); };
            for (size_t i = 0; i < n; ++i) { const size_t q = b + i * by * (size_t) ch; w.l.push_back (smp (q)); w.r.push_back (ch > 1 ? smp (q + by) : w.l.back()); }
            return n > 0;
        }
        p = b + len + (len & 1);
    }
    return false;
}
static void save (const char* path, const Wav& w)
{
    std::ofstream f (path, std::ios::binary); const auto u32 = [&] (uint32_t v) { f.write ((const char*) &v, 4); }; const auto u16 = [&] (uint16_t v) { f.write ((const char*) &v, 2); };
    const auto bytes = (uint32_t) (w.l.size() * 8); f.write ("RIFF", 4); u32 (36 + bytes); f.write ("WAVEfmt ", 8); u32 (16); u16 (3); u16 (2); u32 ((uint32_t) w.fs); u32 ((uint32_t) w.fs * 8); u16 (8); u16 (32); f.write ("data", 4); u32 (bytes);
    for (size_t i = 0; i < w.l.size(); ++i) { f.write ((const char*) &w.l[i], 4); f.write ((const char*) &w.r[i], 4); }
}
int main (int argc, char** argv)
{
    Wav w;
    if (argc >= 3 && std::string (argv[1]) == "--track")
    {
        if (! load (argv[2], w)) return 1;
        vf::PitchDetector d; d.prepare (w.fs);
        for (size_t i = 0; i < w.l.size(); ++i) if (d.push (0.5f * (w.l[i] + w.r[i]))) { const auto& f = d.frame(); std::printf ("%.5f %.4f %.3f\n", f.centre / w.fs, f.voiced ? 69 + 12 * std::log2 (f.f0 / 440.0) : -1.0, f.clarity); }
        return 0;
    }
    if (argc < 3 || ! load (argv[1], w)) { std::puts ("usage: vf_render in.wav out.wav [param=value ...]"); return 1; }
    vf::ParamValues p;
    for (int i = 3; i < argc; ++i)
    {
        const std::string a = argv[i]; const auto e = a.find ('='); bool ok = false;
        for (const auto& s : vf::paramSpecs()) if (e != std::string::npos && a.substr (0, e) == s.key) { p.set (s.id, std::stof (a.substr (e + 1))); ok = true; }
        if (! ok) { std::printf ("unknown parameter: %s\n", a.c_str()); return 1; }
    }
    auto e = std::make_unique<vf::VocalEngine>(); e->prepare (w.fs); const auto lat = (size_t) e->latencyFor (p.choice (vf::P::latencyMode)); const size_t n = w.l.size();
    w.l.resize (n + lat); w.r.resize (n + lat);
    for (size_t i = 0; i < w.l.size(); i += 256) e->process (&w.l[i], &w.r[i], (int) std::min<size_t> (256, w.l.size() - i), p);
    w.l.erase (w.l.begin(), w.l.begin() + (std::ptrdiff_t) lat); w.r.erase (w.r.begin(), w.r.begin() + (std::ptrdiff_t) lat); save (argv[2], w);
}
