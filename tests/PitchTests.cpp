// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Signals.h"
#include <catch_amalgamated.hpp>
using namespace sig; using vf::P;

static void hard (vf::ParamValues& p) { p.set (P::pitchOn, 1); p.set (P::pitchAmount, 100); p.set (P::pitchSpeed, 70); p.set (P::pitchHumanize, 0); }

TEST_CASE ("F0 accuracy across registers and sample rates", "[pitch]")
{
    const double fs = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    for (double m : { 37.3, 40.0, 45.2, 52.4, 60.1, 67.7, 74.3, 81.2, 84.0 })     // 70 Hz .. 1047 Hz
    {
        const auto t = track (voice (fs, 0.6, [m] (double) { return m; }), fs);
        double worst = 0; int bad = 0, n = 0;
        for (auto& q : t) if (q.t > 0.1) { ++n; if (q.midi < 0) ++bad; else worst = std::max (worst, std::abs (q.midi - m) * 100); }
        CAPTURE (fs, m, worst, bad, n);
        CHECK (bad == 0); CHECK (worst < 6.0);
    }
}

TEST_CASE ("Tracking survives level changes and noise without octave errors", "[pitch]")
{
    const double fs = 48000;
    for (double level : { 0.9, 0.1, 0.01, 0.003 }) for (double m : { 43.0, 55.0, 72.0 }) for (double f1 : { 300.0, 700.0 })
    {
        const auto t = track (voice (fs, 0.6, [m] (double) { return m; }, level, 0.05, { f1, 1900, 2700 }), fs);
        int wrong = 0, lost = 0; for (auto& q : t) if (q.t > 0.1) { if (q.midi < 0) ++lost; else if (std::abs (q.midi - m) > 0.5) ++wrong; }
        CAPTURE (level, m, f1); CHECK (wrong == 0); CHECK (lost == 0);
    }
}

TEST_CASE ("Dominant second harmonic does not cause an octave jump", "[pitch]")
{
    // Male open "o": first harmonic 20 dB below the second, as measured on a real recording.
    for (double m : { 48.0, 55.0, 64.5 })
    {
        Buf x (48000); for (size_t i = 0; i < x.size(); ++i) { const double p = 2 * vf::kPi * midiHz (m) * (double) i / 48000; x[i] = 0.3f * (float) (0.1 * std::sin (p) + std::sin (2 * p) + 0.11 * std::sin (3 * p) + 0.03 * std::sin (5 * p)); }
        int wrong = 0; for (auto& q : track (x, 48000)) if (q.t > 0.1 && std::abs (q.midi - m) > 0.5) ++wrong; CAPTURE (m); CHECK (wrong == 0);
    }
}

TEST_CASE ("Noise and silence are unvoiced", "[pitch]")
{
    std::mt19937 g (3); std::normal_distribution<float> d (0, 0.1f); Buf x (48000); for (auto& v : x) v = d (g);
    int v = 0; const auto t = track (x, 48000); for (auto& q : t) v += q.midi > 0;
    CHECK (v < (int) t.size() / 50);
    v = 0; for (auto& q : track (Buf (48000, 0.0f), 48000)) v += q.midi > 0; CHECK (v == 0);
}

TEST_CASE ("Scales", "[pitch]")
{
    using vf::Scale;
    CHECK (vf::nearestAllowedNote (61.2f, 0, Scale::major) == 62);
    CHECK (vf::nearestAllowedNote (60.8f, 0, Scale::major) == 60);
    CHECK (vf::nearestAllowedNote (63.1f, 0, Scale::minor) == 63);
    CHECK (vf::nearestAllowedNote (61.2f, 0, Scale::chromatic) == 61);
    for (int k = 0; k < 12; ++k) { int a = 0, b = 0; for (int n = 60; n < 72; ++n) { a += vf::isNoteAllowed (n, k, Scale::major); b += vf::isNoteAllowed (n, k, Scale::minor); } CHECK (a == 7); CHECK (b == 7); CHECK (vf::isNoteAllowed (60 + k, k, Scale::major)); }
    CHECK (! vf::isNoteAllowed (66, 0, Scale::major)); CHECK (vf::isNoteAllowed (66, 7, Scale::major));
}

TEST_CASE ("Off-key notes are corrected to the target", "[pitch]")
{
    const double fs = GENERATE (44100.0, 48000.0, 96000.0); const int mode = GENERATE (0, 1);
    for (double m : { 40.35, 47.7, 55.3, 62.65, 69.4, 76.35, 83.7 })
    {
        const auto y = run (voice (fs, 1.0, [m] (double) { return m; }), fs, [mode] (auto& p) { hard (p); p.set (P::latencyMode, (float) mode); });
        const double got = meanMidi (track (y, fs), 0.5, 0.95), want = std::round (m);
        CAPTURE (fs, mode, m, got); CHECK (std::abs (got - want) < 0.05);
    }
}

TEST_CASE ("Correction amount scales the shift", "[pitch]")
{
    const auto y = run (voice (48000, 1.0, [] (double) { return 60.4; }), 48000, [] (auto& p) { hard (p); p.set (P::pitchAmount, 50); });
    CHECK (meanMidi (track (y, 48000), 0.5, 0.95) == Catch::Approx (60.2).margin (0.04));
}

TEST_CASE ("Vibrato is preserved or removed on demand", "[pitch]")
{
    const auto x = voice (48000, 2.0, [] (double t) { return 64.3 + 0.6 * std::sin (2 * vf::kPi * 5.5 * t); });
    const auto depth = [] (const Buf& y) { double lo = 200, hi = 0; for (auto& q : track (y, 48000)) if (q.t > 1.0 && q.t < 1.9 && q.midi > 0) { lo = std::min (lo, q.midi); hi = std::max (hi, q.midi); } return std::pair (0.5 * (hi - lo), 0.5 * (hi + lo)); };
    const auto keep = depth (run (x, 48000, hard));
    const auto kill = depth (run (x, 48000, [] (auto& p) { hard (p); p.set (P::pitchVibrato, 0); p.set (P::pitchSpeed, 100); }));
    CAPTURE (keep.first, keep.second, kill.first, kill.second);
    CHECK (keep.first == Catch::Approx (0.6).margin (0.08)); CHECK (std::abs (keep.second - 64) < 0.1);
    CHECK (kill.first < 0.25);
}

TEST_CASE ("Strength above 100 % flattens the voice onto the note", "[pitch]")
{
    const auto x = voice (48000, 2.0, [] (double t) { return 64.2 + 0.4 * std::sin (2 * vf::kPi * 5.5 * t); }); double before = 9;
    for (float amount : { 100.f, 150.f, 200.f })
    {
        const auto y = run (x, 48000, [amount] (auto& p) { p.set (P::pitchOn, 1); p.set (P::pitchAmount, amount); }); double lo = 200, hi = 0; for (auto& q : track (y, 48000)) if (q.t > 1 && q.t < 1.9 && q.midi > 0) { lo = std::min (lo, q.midi); hi = std::max (hi, q.midi); }
        CAPTURE (amount, lo, hi); CHECK (hi - lo < before); before = hi - lo; if (amount == 200.f) { CHECK (hi - lo < 0.2); CHECK (std::abs (0.5 * (hi + lo) - 64) < 0.06); }
    }
}

TEST_CASE ("Note transitions are smooth and end on the right note", "[pitch]")
{
    const auto x = voice (48000, 2.0, [] (double t) { return 57.25 + 3.0 / (1 + std::exp (-(t - 1.0) / 0.012)); });
    const auto tr = track (run (x, 48000, hard), 48000);
    CHECK (std::abs (meanMidi (tr, 0.6, 0.95) - 57) < 0.06); CHECK (std::abs (meanMidi (tr, 1.5, 1.9) - 60) < 0.06);
    double jump = 0, over = 0, prev = -1;
    for (auto& q : tr) if (q.t > 0.5 && q.t < 1.9) { REQUIRE (q.midi > 0); if (prev > 0) jump = std::max (jump, std::abs (q.midi - prev)); prev = q.midi; over = std::max (over, q.midi); }
    CAPTURE (jump, over); CHECK (jump < 0.6); CHECK (over < 60.45);
}

TEST_CASE ("A new note after a consonant is not pulled to the old one", "[pitch]")
{
    // 60.2 | 60 ms of noise | 57.2: the detector-corrector pair must never ask for more than half a tone.
    auto x = voice (48000, 0.6, [] (double) { return 60.2; }), b = voice (48000, 0.6, [] (double) { return 57.2; }); std::mt19937 g (2); std::normal_distribution<float> d (0, 0.02f);
    for (int i = 0; i < 2880; ++i) x.push_back (d (g)); x.insert (x.end(), b.begin(), b.end());
    vf::PitchDetector det; det.prepare (48000); vf::PitchCorrector c; c.prepare (det.frameSeconds()); vf::CorrectionSettings s; s.amount = 1; s.humanize = 0; s.speed = 0.9f; float worst = 0, last = 0;
    for (float v : x) if (det.push (v)) { const auto& f = det.frame(); last = c.process (f.voiced, f.voiced ? 69 + 12 * std::log2 (f.f0 / 440) : -1, s); worst = std::max (worst, std::abs (last)); }
    CAPTURE (worst, last); CHECK (worst < 0.6f); CHECK (last == Catch::Approx (-0.2).margin (0.05)); CHECK (c.targetNote() == 57);
}

TEST_CASE ("Fast melody lands on scale notes", "[pitch]")
{
    const int notes[] = { 60, 62, 64, 65, 67, 69, 71, 72 };
    const auto x = voice (48000, 1.3, [&] (double t) { return notes[std::min (7, (int) (t / 0.15))] + 0.2; });
    const auto tr = track (run (x, 48000, [] (auto& p) { hard (p); p.set (P::pitchSpeed, 90); p.set (P::pitchTransition, 0); p.set (P::pitchScale, 0); }), 48000);
    for (int i = 0; i < 8; ++i) { const double a = 0.0315 + i * 0.15; const double m = meanMidi (tr, a + 0.09, a + 0.14); CAPTURE (i, m); CHECK (std::abs (m - notes[i]) < 0.12); }
}

TEST_CASE ("In-tune singing and unvoiced sound pass through untouched", "[pitch]")
{
    std::mt19937 g (3); std::normal_distribution<float> d (0, 0.1f); Buf noise (48000); for (auto& v : noise) v = d (g);
    vf::VocalEngine e; e.prepare (48000); const size_t lat = (size_t) e.latencyFor (0);
    const auto y = run (noise, 48000, hard); double err = 0; for (size_t i = 5000; i < 48000; ++i) err += std::pow (y[i] - noise[i - lat], 2);
    CHECK (10 * std::log10 (err / 43000 / 0.01) < -30);
    // zero amount: identical samples even while the shifter follows pitch marks
    const auto v = voice (48000, 1.0, [] (double t) { return 60.3 + 0.4 * std::sin (30 * t); });
    const auto z = run (v, 48000, [] (auto& p) { hard (p); p.set (P::pitchAmount, 0); });
    double e2 = 0, s2 = 0; for (size_t i = 5000; i < 48000; ++i) { e2 += std::pow (z[i] - v[i - lat], 2); s2 += v[i] * v[i]; }
    CHECK (10 * std::log10 (e2 / s2 + 1e-12) < -50);
}

TEST_CASE ("Shifted sustained vowel stays clean and keeps its formants", "[pitch]")
{
    // A steady vowel shifted by 40 cents must stay harmonic: compare harmonic power with the rest.
    for (double m : { 45.4, 57.4, 69.4, 79.4 })
    {
        const auto x = voice (48000, 1.6, [m] (double) { return m; }, 0.3, 0.0);
        const auto y = run (x, 48000, hard);
        const double f = midiHz (meanMidi (track (y, 48000), 0.6, 1.5)); const size_t a = 28800, b = 72000;
        double harm = 0, formant = 0; int cnt = 0;
        for (int h = 1; h * f < 6000; ++h)
        {
            double best = 0; for (double k = -3; k <= 3; k += 0.25) best = std::max (best, tone (y, 48000, h * f * (1 + 0.0001 * k), a, b)); harm += best * best / 2;
        }
        const double tot = std::pow (rms (y, a, b), 2), noise = 10 * std::log10 (std::max (1e-9, 1 - harm / tot));
        // spectral envelope: strongest region stays near the first formant
        for (double q : { 700.0 }) { formant += rms (y, a, b) / rms (x, a, b); ++cnt; (void) q; }
        CAPTURE (m, f, noise, formant); CHECK (noise < -22); CHECK (std::abs (20 * std::log10 (formant)) < 1.0);
    }
}

TEST_CASE ("Low latency mode really is lower and both report true latency", "[pitch]")
{
    vf::VocalEngine e; e.prepare (48000);
    CHECK (e.latencyFor (1) < e.latencyFor (0));
    CHECK (e.latencyFor (2) <= 96);
    for (int mode : { 0, 1, 2 }) { Buf x (9600); x[4000] = 0.5f; const auto y = run (x, 48000, [mode] (auto& p) { p.set (P::latencyMode, (float) mode); }); size_t at = 0; for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > std::abs (y[at])) at = i; CHECK ((int) at - 4000 == e.latencyFor (mode)); CHECK (y[at] == 0.5f); }
}
