// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Harmony.h"

namespace vf
{
int harmonyInterval (int choice, int note, int key, Scale scale) noexcept
{
    //                                  off  8va-  6-  5-  4-  3-  3+  4+  5+  6+  8va+
    static constexpr int steps[]     = { 0,  -7,  -5, -4, -3, -2,  2,  3,  4,  5,  7 };
    static constexpr int chromatic[] = { 0, -12,  -8, -7, -5, -3,  4,  5,  7,  9, 12 };
    choice = std::clamp (choice, 0, 10);
    if (scale == Scale::chromatic || choice == 0) return chromatic[choice];
    const int dir = steps[choice] < 0 ? -1 : 1; int n = note;
    for (int left = std::abs (steps[choice]); left > 0;) { n += dir; if (isNoteAllowed (n, key, scale)) --left; }
    return n - note;
}

void Harmony::prepare (double sampleRate, double frameSeconds, int maxLatency)
{
    fs = sampleRate; dt = frameSeconds;
    levelK = (float) (1 - std::exp (-1 / (fs * 0.025))); glideK = (float) (1 - std::exp (-dt / 0.014)); openK = (float) (1 - std::exp (-1 / (fs * 0.006))); dcK = (float) (1 - std::exp (-2 * kPi * 30 / fs));
    for (int i = 0; i < voices; ++i)
    {
        auto& v = voice[(size_t) i]; v.shifter.prepare (fs, maxLatency, true); v.sw.prepare (fs); v.level.prepare (fs, 30); v.pan.prepare (fs, 60); v.wake.prepare (fs);
        v.lateBy = (int) (fs * (i == 0 ? 0.007 : 0.013)); v.late.prepare (v.lateBy + 2);       // nobody sings exactly together
        v.level.snap (0); v.pan.snap (0);
    }
    reset();
}
void Harmony::reset() noexcept
{
    pos = 0; sounding = false;
    for (int i = 0; i < voices; ++i) { auto& v = voice[(size_t) i]; v.shifter.reset(); v.wake.restart(); v.sw.snap (false); v.late.clear(); v.glide = v.shift = v.follow = v.open = v.dc = v.powerIn = v.powerOut = 0; v.even = 1; v.phase = 0.37 * i; }
}
void Harmony::setLatency (int samples) noexcept
{
    for (auto& v : voice) if (samples != v.shifter.latency()) { v.shifter.setLatency (samples); v.wake.restart(); v.late.clear(); v.open = v.dc = v.powerIn = v.powerOut = 0; v.even = 1; }
}
void Harmony::update (const HarmonySettings& s) noexcept
{
    human = s.human; const bool both = s.interval[0] > 0 && s.interval[1] > 0;
    for (int i = 0; i < voices; ++i)
    {
        auto& v = voice[(size_t) i]; const int want = s.interval[(size_t) i]; const bool on = s.on && want > 0;
        if (v.sw.set (on)) { v.shifter.reset(); v.wake.restart(); v.late.clear(); v.open = v.dc = v.glide = v.powerIn = v.powerOut = 0; v.even = 1; v.choice = 0; }
        if (on) v.choice = want;                        // a voice being switched off keeps its note while it fades
        v.level.set (s.level[(size_t) i]); v.pan.set ((i == 0 ? -1.0f : 1.0f) * s.width * (both ? 1.0f : 0.5f));
        if (v.shifter.time() == 0) { v.level.snap (v.level.target()); v.pan.snap (v.pan.target()); }
    }
}
void Harmony::pushFrame (const PitchFrame& f, double age, float midi, float note, float leadShift, float timbre, int key, Scale scale) noexcept
{
    const float base = note >= 0 ? note : f.voiced ? nearestAllowedNote (midi, key, scale) : -1.0f;
    for (int i = 0; i < voices; ++i)
    {
        auto& v = voice[(size_t) i]; if (v.sw.idle()) continue;
        v.phase += dt * (i == 0 ? 0.61 : 0.47); if (v.phase >= 8) v.phase -= 8;
        if (f.voiced)
        {
            const auto want = (float) harmonyInterval (v.choice, (int) std::lround (base), key, scale);
            if (! sounding || v.glide == 0) v.glide = want; else v.glide += glideK * (want - v.glide);
            // Two slow waves that rarely meet: a few cents of life, never out of tune.
            const double t = 2 * kPi * v.phase; const float drift = 0.10f * human * (float) (0.65 * std::sin (t) + 0.35 * std::sin (2.375 * t));
            v.follow = leadShift + drift; v.shift = v.glide + v.follow;
        }
        v.shifter.setFormant (timbre + (v.glide > 0 ? 0.35f : -0.35f));      // a slightly different person
        v.shifter.pushControl ({ v.shifter.time() - age, f.period, v.follow, f.voiced, v.glide });       // the look-ahead makes up for the time a new note takes to be confirmed
    }
    sounding = f.voiced;
}
void Harmony::process (float in, float& left, float& right) noexcept
{
    for (auto& v : voice)
    {
        if (v.sw.idle()) continue;
        float x = v.shifter.processMono (in * v.wake.next()); v.dc += dcK * (x - v.dc); x -= v.dc;
        // Consonants from three mouths at once turn to mush, so the backing voices only hint at them.
        v.open += openK * ((v.shifter.isVoiced() ? 1.0f : 0.3f) - v.open);
        // Shifted cycles carry less energy the lower they go, and an octave up can cancel on some vowels: follow the lead's level.
        const float ref = v.shifter.delayed(); v.powerIn += levelK * (ref * ref - v.powerIn); v.powerOut += levelK * (x * x - v.powerOut);
        v.even += levelK * ((v.shifter.isVoiced() ? std::sqrt (std::clamp ((v.powerIn + 1e-7f) / (v.powerOut + 1e-7f), 0.8f, 4.0f)) : 1.0f) - v.even); x *= v.even;
        v.late.write (pos, x * v.open);
        const float y = v.late[pos - v.lateBy] * v.level.next() * v.sw.next(), p = v.pan.next();
        left += y * std::sqrt (0.5f * (1 - p)) * 1.41421356f; right += y * std::sqrt (0.5f * (1 + p)) * 1.41421356f;
    }
    ++pos;
}
} // namespace vf
