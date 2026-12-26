// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Backing voices and the size of the voice.
#include "Signals.h"
#include <catch_amalgamated.hpp>
using namespace sig; using vf::P; using vf::Scale;

static Buf minus (Buf a, const Buf& b) { for (size_t i = 0; i < a.size(); ++i) a[i] -= b[i]; return a; }
static double deviation (const Buf& y, double fs, double a, double b, double want, int& lost)
{
    double worst = 0; lost = 0; for (auto& q : track (y, fs)) if (q.t > a && q.t < b) { if (q.midi < 0) ++lost; else worst = std::max (worst, std::abs (q.midi - want)); } return worst;
}

TEST_CASE ("Harmony intervals follow the key", "[pitch]")
{
    CHECK (vf::harmonyInterval (6, 60, 0, Scale::major) == 4); CHECK (vf::harmonyInterval (6, 62, 0, Scale::major) == 3); CHECK (vf::harmonyInterval (6, 60, 0, Scale::minor) == 3);
    CHECK (vf::harmonyInterval (5, 60, 0, Scale::major) == -3); CHECK (vf::harmonyInterval (8, 71, 0, Scale::major) == 6); CHECK (vf::harmonyInterval (0, 60, 0, Scale::major) == 0);
    CHECK (vf::harmonyInterval (6, 60, 0, Scale::chromatic) == 4); CHECK (vf::harmonyInterval (5, 61, 0, Scale::chromatic) == -3);
    for (int key = 0; key < 12; ++key) for (auto s : { Scale::major, Scale::minor }) for (int n = 48; n < 72; ++n) if (vf::isNoteAllowed (n, key, s)) for (int c = 1; c <= 10; ++c)
    {
        const int d = vf::harmonyInterval (c, n, key, s); CAPTURE (key, n, c, d); CHECK (vf::isNoteAllowed (n + d, key, s)); CHECK ((d < 0) == (c <= 5)); CHECK (std::abs (d) <= 12);
        if (c == 1 || c == 10) CHECK (std::abs (d) == 12);
    }
}

TEST_CASE ("Backing voices sound at the right note", "[pitch]")
{
    const int mode = GENERATE (0, 1, 2), correct = GENERATE (0, 1); const double fs = GENERATE (44100.0, 48000.0, 96000.0);
    for (double m : { 45.0, 52.0, 60.0, 69.0 }) for (int choice = 1; choice <= 10; ++choice)
    {
        const double sung = m + 0.15; const int step = vf::harmonyInterval (choice, (int) m, 0, Scale::major); if (m + step < 36 || m + step > 84) continue;
        const auto x = voice (fs, 1.0, [sung] (double) { return sung; }); const auto set = [&] (vf::ParamValues& p, bool on) { p.set (P::latencyMode, (float) mode); p.set (P::pitchOn, (float) correct); p.set (P::pitchAmount, 100); p.set (P::pitchHumanize, 0); p.set (P::pitchScale, 0); p.set (P::harmOn, on); p.set (P::harm1, (float) choice); p.set (P::harm1Level, 100); p.set (P::harmHuman, 0); };
        const auto only = minus (run (x, fs, [&] (auto& p) { set (p, true); }), run (x, fs, [&] (auto& p) { set (p, false); }));
        int lost = 0; const double want = (correct && mode != 2 ? m : sung) + step, off = deviation (only, fs, 0.4, 0.95, want, lost);
        CAPTURE (fs, mode, correct, m, choice, want, off, lost); CHECK (lost == 0); CHECK (off < 0.12); CHECK (rms (only, (size_t) (0.4 * fs), (size_t) (0.95 * fs)) > 0.25 * rms (x, (size_t) (0.4 * fs), (size_t) (0.95 * fs)));
    }
}

TEST_CASE ("A melody gets its thirds, two voices sit on opposite sides", "[pitch]")
{
    const int notes[] = { 60, 62, 64, 65, 67, 69, 71, 72 }; const auto x = voice (48000, 3.2, [&] (double t) { return (double) notes[std::min (7, (int) (t / 0.4))]; });
    const auto set = [] (vf::ParamValues& p, float a, float b) { p.set (P::pitchScale, 0); p.set (P::harmOn, 1); p.set (P::harm1, a); p.set (P::harm2, b); p.set (P::harm1Level, 100); p.set (P::harm2Level, 100); p.set (P::harmWidth, 100); p.set (P::harmHuman, 0); };
    vf::VocalEngine e, e0; e.prepare (48000); e0.prepare (48000); vf::ParamValues p, dry; set (p, 6, 5); dry.set (P::pitchScale, 0); Buf l = x, r = x, bl = x, br = x;
    for (size_t i = 0; i + 480 <= x.size(); i += 480) { e.process (&l[i], &r[i], 480, p); e0.process (&bl[i], &br[i], 480, dry); }
    const auto up = track (minus (l, bl), 48000), down = track (minus (r, br), 48000);
    for (int i = 0; i < 8; ++i) { const double a = 0.05 + 0.4 * i + 0.17, b = 0.05 + 0.4 * i + 0.36; CAPTURE (i); CHECK (std::abs (meanMidi (up, a, b) - notes[i] - vf::harmonyInterval (6, notes[i], 0, Scale::major)) < 0.1); CHECK (std::abs (meanMidi (down, a, b) - notes[i] - vf::harmonyInterval (5, notes[i], 0, Scale::major)) < 0.1); }
}

TEST_CASE ("Backing voices leave the lead and its delay alone", "[pitch]")
{
    for (int mode : { 0, 1, 2 }) for (int cents : { 0, 40 })
    {
        CAPTURE (mode, cents); const auto x = voice (48000, 1.0, [cents] (double) { return 57 + 0.01 * cents; });
        const auto setup = [mode] (vf::ParamValues& p, bool on) { p.set (P::latencyMode, (float) mode); p.set (P::pitchOn, 1); p.set (P::harmOn, on); p.set (P::harm1Level, 0); p.set (P::harm2, 3); p.set (P::harm2Level, 0); };
        CHECK (run (x, 48000, [&] (auto& p) { setup (p, true); }) == run (x, 48000, [&] (auto& p) { setup (p, false); }));
    }
}

TEST_CASE ("A backing voice starts on its note, not on the one it sang before", "[pitch]")
{
    const auto x = voice (48000, 2.0, [] (double) { return 57.0; }); Buf l = x, r = x; vf::VocalEngine e; e.prepare (48000); vf::ParamValues p; p.set (P::pitchScale, 0); p.set (P::harmOn, 1); p.set (P::harm1Level, 0); p.set (P::harmHuman, 0);
    for (size_t i = 0; i < x.size(); i += 96) { p.set (P::harm2, i < 24000 ? 1.0f : i < 48000 ? 0.0f : 10.0f); e.process (&l[i], &r[i], 96, p); const float n = e.telemetry.harmony[1].load(); if (i > 48000 + 480) { CAPTURE (i, n); REQUIRE (std::abs (n - 69) < 0.1); } }
}

/** Level of each harmonic in dB, read as a smooth spectral envelope at any frequency. */
static double envelope (const Buf& y, double f0, double f, size_t a, size_t b)
{
    const int h = std::max (1, (int) (f / f0)); const auto at = [&] (int k) { return 20 * std::log10 (tone (y, 48000, k * f0, a, b) + 1e-7); }; const double q = f / f0 - h; return at (h) * (1 - q) + at (h + 1) * q;
}

TEST_CASE ("Voice size moves the formants and keeps the note", "[pitch]")
{
    const int mode = GENERATE (0, 1);
    for (double m : { 45.0, 52.0, 60.0 }) for (float size : { -100.f, -50.f, 50.f, 100.f })
    {
        const double k = std::exp2 (size / 100 * vf::VocalEngine::formantRange / 12), f0 = midiHz (m); const auto x = voice (48000, 1.6, [m] (double) { return m; }, 0.3, 0.0);
        const auto y = run (x, 48000, [&] (auto& p) { p.set (P::latencyMode, (float) mode); p.set (P::formant, size); }); int lost = 0; const double off = deviation (y, 48000, 0.4, 1.5, m, lost); CAPTURE (mode, m, size, off, lost); CHECK (lost == 0); CHECK (off < 0.06);
        // The envelope of the output at k*f must be that of the input at f, and clearly not the unmoved one.
        const size_t a = 28800, b = 67200; double moved = 0, still = 0, mean = 0; std::vector<double> d1, d2;
        for (double f = 450; f < 3000; f += 90) { d1.push_back (envelope (y, f0, k * f, a, b) - envelope (x, f0, f, a, b)); d2.push_back (envelope (y, f0, f, a, b) - envelope (x, f0, f, a, b)); }
        for (auto* d : { &d1, &d2 }) { mean = 0; for (double v : *d) mean += v / (double) d->size(); double s = 0; for (double v : *d) s += (v - mean) * (v - mean) / (double) d->size(); (d == &d1 ? moved : still) = std::sqrt (s); }
        double harm = 0; for (int h = 1; h * f0 < 8000; ++h) harm += std::pow (tone (y, 48000, h * f0, a, b), 2) / 2; const double noise = 10 * std::log10 (std::max (1e-9, 1 - harm / std::pow (rms (y, a, b), 2)));
        const double level = 20 * std::log10 (rms (y, a, b) / rms (x, a, b)); CAPTURE (moved, still, noise, level); CHECK (moved < 0.7 * still); CHECK (moved < 4.5); CHECK (noise < -20); CHECK (std::abs (level) < 4);
    }
}

TEST_CASE ("Backing voices are equally loud at every interval", "[pitch]")
{
    for (double m : { 50.0, 60.0 })
    {
        const auto x = voice (48000, 1.5, [m] (double) { return m; }); double lo = 99, hi = -99;
        for (int c = 1; c <= 10; ++c) { const auto set = [c] (vf::ParamValues& p, bool on) { p.set (P::harmOn, on); p.set (P::harm1, (float) c); p.set (P::harm1Level, 100); }; const double db = 20 * std::log10 (rms (minus (run (x, 48000, [&] (auto& p) { set (p, true); }), run (x, 48000, [&] (auto& p) { set (p, false); })), 24000, 70000) / rms (x, 24000, 70000)); lo = std::min (lo, db); hi = std::max (hi, db); }
        CAPTURE (m, lo, hi); CHECK (hi - lo < 1.0);
    }
}

TEST_CASE ("A low lead in the short mode stays exactly as sung", "[pitch]")
{
    // The next cycle of such a voice cannot be seen yet; that must not make the shifter repeat one.
    for (double m : { 36.0, 40.0, 43.0 }) { const auto x = voice (48000, 1.5, [m] (double t) { return m + 0.3 * std::sin (20 * t); }); const auto y = run (x, 48000, [] (auto& p) { p.set (P::latencyMode, 1); p.set (P::harmOn, 1); p.set (P::harm1Level, 0); }); vf::VocalEngine e; e.prepare (48000); const auto lat = (size_t) e.latencyFor (1); float worst = 0; for (size_t i = 5000; i < x.size(); ++i) worst = std::max (worst, std::abs (y[i] - x[i - lat])); CAPTURE (m, worst); CHECK (worst < 1e-5f); }
}

TEST_CASE ("Voice size together with correction does not let the sung note through", "[pitch]")
{
    for (int mode : { 0, 1 }) for (double m : { 42.35, 45.35, 52.35, 57.35 }) for (float size : { -100.f, -20.f, 50.f })
    {
        const double sung = midiHz (m), target = midiHz (std::round (m)); const auto y = run (voice (48000, 3.0, [m] (double) { return m; }, 0.3, 0.0), 48000, [&] (auto& p) { p.set (P::latencyMode, (float) mode); p.set (P::pitchOn, 1); p.set (P::pitchAmount, 200); p.set (P::formant, size); });
        const double leak = 20 * std::log10 (tone (y, 48000, sung, 38400, 134400) / tone (y, 48000, target, 38400, 134400)); CAPTURE (mode, m, size, leak); CHECK (leak < -24);
    }
}

TEST_CASE ("Voice size at zero is not there at all, and consonants stay as they were", "[pitch]")
{
    std::mt19937 g (3); std::normal_distribution<float> d (0, 0.1f); Buf noise (48000); for (auto& v : noise) v = d (g); vf::VocalEngine e; e.prepare (48000); const auto lat = (size_t) e.latencyFor (0);
    const auto y = run (noise, 48000, [] (auto& p) { p.set (P::formant, 80); }); double err = 0; for (size_t i = 5000; i < 48000; ++i) err += std::pow (y[i] - noise[i - lat], 2); CHECK (10 * std::log10 (err / 43000 / 0.01) < -20);
    const auto x = voice (48000, 0.6, [] (double) { return 57.0; }); const auto z = run (x, 48000, [] (auto& p) { p.set (P::latencyMode, 2); p.set (P::formant, 80); }); const auto l2 = (size_t) e.latencyFor (2); float worst = 0; for (size_t i = l2; i < x.size(); ++i) worst = std::max (worst, std::abs (z[i] - x[i - l2])); CHECK (worst < 1e-5f);
}

TEST_CASE ("Backing voices and voice size never click", "[pitch]")
{
    // The steepest bend of the waveform while everything is being moved, against the same voice left alone.
    const auto x = voice (48000, 4, [] (double t) { return 55 + 2 * std::sin (3 * t); }, 0.3, 0.0); const auto bend = [] (const Buf& y) { double m = 0; for (size_t i = 5002; i < y.size(); ++i) m = std::max (m, (double) std::abs (y[i] - 2 * y[i - 1] + y[i - 2])); return m; };
    for (auto mod : { P::harmOn, P::harm1, P::harm2, P::harm1Level, P::harmWidth, P::formant, P::pitchOn })
    {
        vf::VocalEngine e; e.prepare (48000); vf::ParamValues p; p.set (P::pitchScale, 0); if (mod != P::formant) { p.set (P::harmOn, 1); p.set (P::harm1Level, 100); p.set (P::harm2Level, 100); } Buf l = x, r = x; const auto& s = vf::spec (mod);
        for (size_t i = 0; i < l.size(); i += 480) { const auto k = i / 4800; p.set (mod, mod == P::harm1 || mod == P::harm2 ? (float) (k % 11) : k % 2 ? s.max : s.min); e.process (&l[i], &r[i], 480, p); }
        CAPTURE (s.key, bend (l) / bend (x)); CHECK (bend (l) < 4 * bend (x));
    }
}
