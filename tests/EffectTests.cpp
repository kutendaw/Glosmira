// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Signals.h"
#include <catch_amalgamated.hpp>
using namespace sig; using vf::P;

static Buf sine (double f, double a, double sec, double fs = 48000) { Buf x ((size_t) (fs * sec)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (2 * vf::kPi * f * (double) i / fs)); return x; }
static double db (double x) { return 20 * std::log10 (x + 1e-12); }
static double gainAt (double f, const std::function<void (vf::ParamValues&)>& s, double a = 0.1, double fs = 48000) { const auto y = run (sine (f, a, 1.0, fs), fs, s); return db (tone (y, fs, f, (size_t) (fs / 2), (size_t) fs) / a); }

TEST_CASE ("Neutral state is a pure delay", "[effects]")
{
    vf::VocalEngine e; e.prepare (48000); const size_t lat = (size_t) e.latencySamples(); std::mt19937 g (1); std::uniform_real_distribution<float> d (-0.9f, 0.9f);
    Buf x (20000); for (auto& v : x) v = d (g); const auto y = run (x, 48000, [] (auto&) {});
    for (size_t i = lat; i < x.size(); ++i) REQUIRE (y[i] == x[i - lat]);
}

TEST_CASE ("Equalizer matches its displayed curve", "[effects]")
{
    const double fs = GENERATE (44100.0, 48000.0, 96000.0);
    const auto set = [] (auto& p) { p.set (P::eqOn, 1); p.set (P::hpfOn, 1); p.set (P::hpfFreq, 120); p.set (P::lpfOn, 1); p.set (P::lpfFreq, 9000); p.set (P::b1Gain, 4); p.set (P::b2Gain, -6); p.set (P::b3Gain, 5); p.set (P::b3Q, 3); p.set (P::b5Gain, -4); };
    vf::EqSettings e { true, true, 120, 9000, {} }; e.bands[0] = { true, 150, 4, .7f }; e.bands[1] = { true, 400, -6, 1 }; e.bands[2] = { true, 1200, 5, 3 }; e.bands[3] = { true, 3500, 0, 1 }; e.bands[4] = { true, 10000, -4, .7f };
    for (double f : { 60.0, 150.0, 400.0, 1200.0, 5000.0, 12000.0 }) { CAPTURE (fs, f); CHECK (gainAt (f, set, 0.1, fs) == Catch::Approx (vf::eqMagnitudeDb (e, f, fs)).margin (0.15)); }
    CHECK (gainAt (1200, [] (auto& p) { p.set (P::eqOn, 1); p.set (P::b3Gain, 12); p.set (P::b3On, 0); }) == Catch::Approx (0).margin (0.05));
}

TEST_CASE ("Dynamic EQ bands follow their own range", "[effects]")
{
    const auto dyn = [] (P on, P freq, P gain, P thr, float f, float g, float t) { return [=] (vf::ParamValues& p) { p.set (P::eqOn, 1); p.set (on, 1); p.set (freq, f); p.set (gain, g); p.set (thr, t); }; };
    const auto bell = dyn (P::b2Auto, P::b2Freq, P::b2Gain, P::b2Thr, 300, -9, -30);
    for (double fs : { 44100.0, 48000.0, 192000.0 }) { CAPTURE (fs); CHECK (gainAt (300, bell, 0.01, fs) == Catch::Approx (0).margin (0.1)); CHECK (gainAt (300, bell, 0.2, fs) == Catch::Approx (-9).margin (0.3)); }      // -40 dB: rests, -14 dB: full
    const double half = gainAt (300, bell, vf::dbToGain (-25.0f)); CHECK (half < -3); CHECK (half > -6); CHECK (gainAt (4000, bell, 0.3) == Catch::Approx (0).margin (0.3));       // a loud note elsewhere does not trigger it
    CHECK (gainAt (100, dyn (P::b1Auto, P::b1Freq, P::b1Gain, P::b1Thr, 200, 6, -30), 0.2) > 4.5); CHECK (gainAt (15000, dyn (P::b5Auto, P::b5Freq, P::b5Gain, P::b5Thr, 8000, -8, -30), 0.2) < -6);
    CHECK (gainAt (100, dyn (P::b5Auto, P::b5Freq, P::b5Gain, P::b5Thr, 8000, -8, -30), 0.3) == Catch::Approx (0).margin (0.1));
    // with Auto off the threshold means nothing
    CHECK (gainAt (300, [] (auto& p) { p.set (P::eqOn, 1); p.set (P::b2Freq, 300); p.set (P::b2Gain, -9); p.set (P::b2Thr, 0); }, 0.001) == Catch::Approx (-9).margin (0.1));
    // reacts and lets go: loud, then soft
    Buf x = sine (300, 0.3, 3); for (size_t i = 48000; i < x.size(); ++i) x[i] *= 0.02f; const auto y = run (x, 48000, bell); CHECK (db (tone (y, 48000, 300, 24000, 48000) / 0.3) < -8); CHECK (db (tone (y, 48000, 300, 100000, 140000) / 0.006) > -0.3);
}

TEST_CASE ("Compressor follows its static curve", "[effects]")
{
    for (double level : { -30.0, -10.0, -4.0 })
    {
        const double got = gainAt (1000, [] (auto& p) { p.set (P::compOn, 1); p.set (P::compThreshold, -20); p.set (P::compRatio, 4); p.set (P::compMakeup, 3); }, std::pow (10, level / 20));
        const double want = 3 + vf::Compressor::curve ((float) level, { -20, 4, 10, 120, 8, 3 }); CAPTURE (level); CHECK (got == Catch::Approx (want).margin (0.4));
    }
    CHECK (vf::Compressor::curve (-10, { -20, 4, 10, 120, 0, 0 }) == Catch::Approx (-7.5));
}

TEST_CASE ("De-esser reduces sibilance, not vowels", "[effects]")
{
    const auto set = [] (auto& p) { p.set (P::deessOn, 1); p.set (P::deessThreshold, -40); p.set (P::deessIntensity, 100); p.set (P::deessReduction, 10); };
    CHECK (gainAt (8500, set, 0.2) < -6); CHECK (std::abs (gainAt (400, set, 0.4)) < 0.3);
    const auto v = voice (48000, 1, [] (double) { return 57; }); CHECK (std::abs (db (rms (run (v, 48000, set), 24000, 48000) / rms (v, 24000, 48000))) < 0.3);
}

TEST_CASE ("Saturation adds harmonics with little aliasing", "[effects]")
{
    const auto on = [] (auto& p) { p.set (P::satOn, 1); p.set (P::satDrive, 60); p.set (P::satHarmonics, 60); };
    auto y = run (sine (1000, 0.25, 1), 48000, on); const auto h = [&] (double f) { return db (tone (y, 48000, f, 24000, 48000)); };
    CHECK (h (2000) > h (1000) - 40); CHECK (h (3000) > h (1000) - 40);
    y = run (sine (7000, 0.25, 1), 48000, on);          // 5th harmonic 35 kHz would fold to 13 kHz
    CHECK (h (13000) < h (7000) - 50);
    y = run (sine (300, 1.0, 1), 48000, [] (auto& p) { p.set (P::satOn, 1); p.set (P::satDrive, 100); }); for (float v : y) REQUIRE (std::abs (v) < 1.5f);
}

TEST_CASE ("Doubler widens, stays mono-safe and keeps the lows centred", "[effects]")
{
    const auto x = voice (48000, 2, [] (double t) { return 57 + 0.2 * std::sin (30 * t); }); vf::VocalEngine e; e.prepare (48000); vf::ParamValues p; p.set (P::doublerOn, 1); Buf l = x, r = x; for (size_t i = 0; i + 480 <= l.size(); i += 480) e.process (l.data() + i, r.data() + i, 480, p);
    Buf mid = l, side = l; for (size_t i = 0; i < l.size(); ++i) { mid[i] = 0.5f * (l[i] + r[i]); side[i] = 0.5f * (l[i] - r[i]); }
    const double in = rms (x, 24000, 96000), sd = db (rms (side, 24000, 96000) / in), md = db (rms (mid, 24000, 96000) / in); CAPTURE (sd, md); CHECK (sd > -22); CHECK (std::abs (md) < 2.5);
}

TEST_CASE ("Fun module: tone, rotor, noise, crush and dropouts do what they say", "[effects]")
{
    const auto x = voice (48000, 3, [] (double) { return 57; }); const auto fun = [&x] (float tone, float crush, float noise, float chop, float rate, float drop)
    { return run (x, 48000, [=] (auto& p) { p.set (P::funOn, 1); p.set (P::funTone, tone); p.set (P::funCrush, crush); p.set (P::funNoise, noise); p.set (P::funChop, chop); p.set (P::funChopRate, rate); p.set (P::funDrop, drop); }); };
    const auto level = [] (const Buf& y) { Buf e; for (size_t i = 24000; i + 480 <= y.size() - 4800; i += 480) e.push_back ((float) rms (y, i, i + 480)); std::sort (e.begin(), e.end()); return e; };
    for (float st : { -8.f, -5.f, 5.f, 9.f }) { std::vector<double> m; for (auto& q : track (fun (st, 0, 0, 0, 11, 0), 48000)) if (q.t > 0.5 && q.t < 2.8 && q.midi > 0) m.push_back (q.midi); REQUIRE (m.size() > 200); std::nth_element (m.begin(), m.begin() + (long) m.size() / 2, m.end()); CAPTURE (st, m[m.size() / 2]); CHECK (std::abs (m[m.size() / 2] - 57 - st) < 0.15); }
    const auto still = level (fun (0, 0, 0, 0, 11, 0)), rotor = level (fun (0, 0, 0, 90, 11, 0)), lost = level (fun (0, 0, 0, 0, 11, 70)); const auto depth = [] (const Buf& e) { return db (e[e.size() * 95 / 100] / std::max (1e-6f, e[e.size() / 20])); };
    CAPTURE (depth (still), depth (rotor), depth (lost)); CHECK (depth (still) < 3); CHECK (depth (rotor) > 10); CHECK (depth (lost) > 20);
    Buf quiet (96000); const auto hiss = run (quiet, 48000, [] (auto& p) { p.set (P::funOn, 1); p.set (P::funCrush, 0); p.set (P::funNoise, 50); }); CAPTURE (db (rms (hiss, 24000, 96000))); CHECK (rms (hiss, 24000, 96000) > 0.002); CHECK (rms (hiss, 24000, 96000) < 0.1);
    const auto a = fun (0, 0, 0, 0, 11, 0), b = fun (0, 80, 0, 0, 11, 0); Buf d = a; for (size_t i = 0; i < d.size(); ++i) d[i] -= b[i]; CHECK (rms (d, 24000, 120000) > 0.1 * rms (a, 24000, 120000));
}

TEST_CASE ("Delay time, feedback and tempo sync", "[effects]")
{
    vf::VocalEngine e; e.prepare (48000); const size_t lat = (size_t) e.latencySamples(); Buf x (96000); x[1100] = 0.8f;
    auto y = run (x, 48000, [] (auto& p) { p.set (P::delayOn, 1); p.set (P::delayTime, 250); p.set (P::delayMix, 50); p.set (P::delayFeedback, 50); });
    CHECK (y[lat + 1100 + 12000] == Catch::Approx (0.4f)); CHECK (y[lat + 1100 + 11990] == 0.0f);
    y = run (x, 48000, [] (auto& p) { p.set (P::delayOn, 1); p.set (P::delaySync, 1); p.set (P::delayDivision, 7); p.set (P::delayMix, 50); });
    CHECK (y[lat + 1100 + 12000] == Catch::Approx (0.4f));   // 1/8 at 120 BPM = 250 ms
}

TEST_CASE ("Reverb decays at the requested rate", "[effects]")
{
    const double fs = GENERATE (44100.0, 96000.0); const double want = GENERATE (0.6, 2.0);
    Buf x ((size_t) (fs * 3)); std::mt19937 g (1); std::normal_distribution<float> d (0, 0.1f); for (size_t i = 0; i < (size_t) (fs / 2); ++i) x[i] = d (g);
    const auto y = run (x, fs, [&] (auto& p) { p.set (P::reverbOn, 1); p.set (P::reverbMix, 100); p.set (P::reverbDecay, (float) want); p.set (P::reverbDamping, 0); });
    const double t1 = 0.62, t2 = 0.62 + want * 0.4; const auto at = [&] (double t) { return db (rms (y, (size_t) (t * fs), (size_t) ((t + 0.05) * fs))); };
    const double rt = 60 * (t2 - t1) / (at (t1) - at (t2)); CAPTURE (fs, want, rt); CHECK (rt == Catch::Approx (want).epsilon (0.25));
}

TEST_CASE ("Limiter never exceeds its ceiling", "[effects]")
{
    std::mt19937 g (5); std::normal_distribution<float> d (0, 0.8f); Buf x (96000); for (auto& v : x) v = d (g);
    const auto y = run (x, 48000, [] (auto& p) { p.set (P::limiterOn, 1); p.set (P::limiterCeiling, -3); }); for (float v : y) REQUIRE (std::abs (v) <= 0.70796f);
    CHECK (std::abs (gainAt (500, [] (auto& p) { p.set (P::limiterOn, 1); })) < 0.01);
}

TEST_CASE ("Gain, dry/wet and bypass", "[effects]")
{
    CHECK (gainAt (500, [] (auto& p) { p.set (P::inputGain, 6); p.set (P::outputGain, -2); }) == Catch::Approx (4).margin (0.02));
    const auto eq = [] (auto& p) { p.set (P::eqOn, 1); p.set (P::b1Gain, 18); p.set (P::outputGain, 10); };
    CHECK (std::abs (gainAt (500, [&] (auto& p) { eq (p); p.set (P::bypass, 1); })) < 0.001);
    CHECK (std::abs (gainAt (500, [&] (auto& p) { eq (p); p.set (P::outputGain, 0); p.set (P::dryWet, 0); })) < 0.001);
}
