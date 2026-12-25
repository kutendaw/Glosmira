// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Signals.h"
#include <catch_amalgamated.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
using namespace sig; using vf::P;

// Counts allocations so that "no memory allocation in process()" is a tested fact.
static std::atomic<int> allocs { 0 };
void* operator new (size_t n) { ++allocs; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, size_t) noexcept { std::free (p); }

static void everything (vf::ParamValues& p) { for (P x : { P::pitchOn, P::eqOn, P::hpfOn, P::lpfOn, P::deessOn, P::compOn, P::satOn, P::doublerOn, P::delayOn, P::reverbOn, P::limiterOn, P::funOn }) p.set (x, 1); p.set (P::funTone, 4); p.set (P::funChop, 50); p.set (P::funDrop, 20); for (P b : { P::b1Auto, P::b2Auto, P::b3Auto, P::b4Auto, P::b5Auto }) p.set (b, 1); p.set (P::b2Gain, -8); p.set (P::b4Gain, 6); }

TEST_CASE ("Parameter table is consistent", "[engine]")
{
    for (int i = 0; i < vf::numParams; ++i) { const auto& s = vf::paramSpecs()[(size_t) i]; CAPTURE (s.key); CHECK ((int) s.id == i); CHECK (s.def >= s.min); CHECK (s.def <= s.max); CHECK (s.min < s.max); }
    CHECK (vf::sanitise (P::b1Q, std::nanf ("")) == vf::spec (P::b1Q).def); CHECK (vf::sanitise (P::inputGain, 1e9f) == 24);
}

TEST_CASE ("Output does not depend on the buffer size", "[engine]")
{
    const auto x = voice (48000, 0.8, [] (double t) { return 60.3 + 2 * t; });
    const auto ref = run (x, 48000, everything, 32);
    for (int b : { 64, 480, 512, 2048 }) CHECK (run (x, 48000, everything, b) == ref);
    // blocks that are not a multiple of the internal 32 only shift parameter updates
    for (int b : { 1, 37, 441 }) { const auto y = run (x, 48000, everything, b); double e = 0, s = 0; for (size_t i = 0; i < y.size(); ++i) { e += std::pow (y[i] - ref[i], 2); s += ref[i] * ref[i]; } CAPTURE (b); CHECK (e / s < 1e-4); }
}

TEST_CASE ("process() never allocates and survives hostile input", "[engine]")
{
    vf::VocalEngine e; e.prepare (48000); vf::ParamValues p; everything (p); std::mt19937 g (9); std::uniform_real_distribution<float> d (0, 1);
    auto x = voice (48000, 1, [] (double) { return 50.4; }); auto r = x; x[5000] = std::nanf (""); x[9000] = INFINITY; r[12000] = 1e30f; x[15000] = 1000;
    const int before = allocs; bool finite = true;
    for (size_t i = 0; i + 100 <= x.size(); i += 100)
    {
        for (int k = 0; k < 4; ++k) { const auto& s = vf::paramSpecs()[(size_t) (d (g) * (vf::numParams - 1))]; p.set (s.id, s.min + d (g) * (s.max - s.min)); }
        e.process (x.data() + i, r.data() + i, 100, p, 20 + 200 * d (g));
        for (size_t k = i; k < i + 100; ++k) finite &= std::isfinite (x[k]) && std::isfinite (r[k]);
    }
    CHECK (allocs == before); CHECK (finite);
}

TEST_CASE ("Moving parameters does not click", "[engine]")
{
    // A pure tone while toggling and sweeping: the largest second difference must stay close to the tone's own.
    Buf x (96000); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.3f * (float) std::sin (2 * vf::kPi * 220 * (double) i / 48000);
    const auto roughness = [] (const Buf& y) { double m = 0; for (size_t i = 5002; i < y.size(); ++i) m = std::max (m, (double) std::abs (y[i] - 2 * y[i - 1] + y[i - 2])); return m; };
    const double base = roughness (x);
    for (auto mod : { P::eqOn, P::compOn, P::deessOn, P::satOn, P::doublerOn, P::doublerDetune, P::funOn, P::funChop, P::delayOn, P::reverbOn, P::limiterOn, P::bypass, P::pitchOn, P::outputGain, P::b3Gain, P::b3Freq, P::b3Auto, P::delayTime, P::reverbSize, P::dryWet })
    {
        vf::VocalEngine e; e.prepare (48000); vf::ParamValues p; if (mod == P::b3Gain || mod == P::b3Freq || mod == P::b3Auto) { p.set (P::eqOn, 1); p.set (P::b3Gain, 6); } if (mod == P::delayOn) { p.set (P::delayTime, 60); p.set (P::delayMix, 50); } if (mod == P::funOn || mod == P::funChop) { p.set (P::funOn, 1); p.set (P::funCrush, 0); p.set (P::funNoise, 0); if (mod == P::funOn) p.set (P::funTone, -5); } if (mod == P::doublerDetune) p.set (P::doublerOn, 1); if (mod == P::delayTime) p.set (P::delayOn, 1); if (mod == P::reverbSize) p.set (P::reverbOn, 1);
        Buf l = x, r = x; const auto& s = vf::spec (mod);
        for (size_t i = 0; i < l.size(); i += 480) { const bool hi = (i / 9600) % 2; p.set (mod, s.kind == vf::Kind::real ? (hi ? (mod == P::outputGain ? 6.0f : std::min (s.max, 12 * (s.def + 1))) : s.def) : (float) hi); e.process (l.data() + i, r.data() + i, 480, p); }
        CAPTURE (s.key, roughness (l) / base); CHECK (roughness (l) < base * 6);
    }
}

TEST_CASE ("No-correction mode: untouched pitch, live switching between modes", "[engine]")
{
    const auto x = voice (48000, 1, [] (double) { return 57.4; }); vf::VocalEngine e; e.prepare (48000); const size_t lat = (size_t) e.latencyFor (2);
    // Correction left on must be ignored: the output is the input, only late.
    { vf::ParamValues p; p.set (P::latencyMode, 2); p.set (P::pitchOn, 1); Buf l = x, r = x; for (size_t i = 0; i + 480 <= l.size(); i += 480) e.process (l.data() + i, r.data() + i, 480, p); float worst = 0; for (size_t i = lat; i < l.size(); ++i) worst = std::max (worst, std::abs (l[i] - x[i - lat])); CHECK (worst < 1e-5f); }
    // Switching while sounding: finite, and correction works again afterwards.
    vf::ParamValues p; p.set (P::pitchOn, 1); p.set (P::pitchAmount, 100); p.set (P::pitchHumanize, 0); const auto y3 = voice (48000, 4, [] (double) { return 57.4; }); Buf l = y3, r = y3; bool ok = true;
    for (size_t i = 0; i + 480 <= l.size(); i += 480) { p.set (P::latencyMode, i < 48000 ? 1.0f : i < 96000 ? 2.0f : 1.0f); e.process (l.data() + i, r.data() + i, 480, p); for (size_t k = i; k < i + 480; ++k) ok &= std::isfinite (l[k]) && std::abs (l[k]) < 4; }
    CHECK (ok); double sum = 0; int n = 0; for (auto& q : track (l, 48000)) if (q.t > 2.8 && q.t < 3.8 && q.midi > 0) { sum += q.midi; ++n; } REQUIRE (n > 50); CHECK (std::abs (sum / n - 57) < 0.08);
}

TEST_CASE ("CPU load", "[engine]")
{
    for (double fs : { 48000.0, 96000.0, 192000.0 })
    {
        const auto x = voice (fs, 4, [] (double t) { return 45.4 + 3 * t; }); const auto t0 = std::chrono::steady_clock::now(); run (x, fs, everything, 128);
        const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 4 * 100; std::printf ("CPU load at %.0f Hz, all modules on: %.2f %% of one core\n", fs, load); CHECK (load < 25);
    }
}

TEST_CASE ("Long run stays stable", "[engine]")
{
    // Ten minutes of audio; silence, then signal, must come back identical in quality.
    const auto x = voice (48000, 10, [] (double t) { return 55.3 + std::sin (t); }); vf::VocalEngine e; e.prepare (48000); double first = 0;
    for (int k = 0; k < 60; ++k) { const auto y = run (x, 48000, [] (auto& p) { p.set (P::pitchOn, 1); p.set (P::compOn, 1); }, 480, &e); const double v = rms (y, 48000, 480000); if (k == 0) first = v; else { CAPTURE (k); REQUIRE (std::abs (v / first - 1) < 0.01); } }
}
