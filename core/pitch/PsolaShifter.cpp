// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "PsolaShifter.h"

namespace vf
{
void PsolaShifter::prepare (double sampleRate, int maxLatency, bool grainMode)
{
    fs = sampleRate; grains = grainMode;
    const int size = maxLatency + (int) (fs * 0.12);
    for (auto* h : { &l, &r, &mono, &env }) h->prepare (size);
    delay = maxLatency; dcK = (float) (1 - std::exp (-2 * kPi * 30 / fs));
    reset();
}

void PsolaShifter::reset() noexcept
{
    for (auto* h : { &l, &r, &mono, &env }) h->clear();
    now = 0; envState = 0; ctlHead = 0; ctl.fill ({});
    s0 = -(double) delay; s1 = s0 + fs * 0.005; d0 = d1 = 0;
    onMarks = false; badCount = 0; heldFor = 0; plain = true; b0 = b1 = h0 = h1 = 1; cycle = 0; dcL.fill (0); dcR.fill (0); g0 = g1 = 1;
}

void PsolaShifter::setLatency (int samples) noexcept
{
    if (samples != delay) { delay = samples; reset(); }
}

void PsolaShifter::pushControl (const Control& c) noexcept
{
    ctl[(size_t) ctlHead] = c; ctlHead = (ctlHead + 1) % (int) ctl.size();
}

PsolaShifter::Control PsolaShifter::controlAt (double time) const noexcept
{
    const int n = (int) ctl.size();
    for (int i = 1; i <= n; ++i)
    {
        const auto& c = ctl[(size_t) ((ctlHead - i + n) % n)];
        if (c.centre <= time) return c;
    }
    return ctl[(size_t) ctlHead];
}

float PsolaShifter::similarity (double a, double b, int len, float& energy) const noexcept
{
    const auto ia = (int64_t) std::llround (a), ib = (int64_t) std::llround (b);
    float c = 0, ea = 0, eb = 0;
    for (int i = 0; i < len; ++i) { const float p = mono[ia + i], q = mono[ib + i]; c += p * q; ea += p * p; eb += q * q; }
    energy = std::max (ea, eb) / (float) std::max (1, len);
    return c / std::sqrt (ea * eb + 1e-12f);
}

double PsolaShifter::findPeriod (double mark, double guess, double& quality) const noexcept
{
    // Compares the cycle around `mark` with the one a period later.
    const auto ref = (int64_t) std::llround (mark);
    const int from = -(int) (0.6 * guess), to = (int) (0.3 * guess);
    const int radius = std::max (3, (int) (0.08 * guess)), mid = (int) std::lround (guess);
    const int step = std::max (1, (int) (guess / 300));
    const auto ncc = [&] (int lag)
    {
        double c = 0, a = 1e-9, b = 1e-9;
        for (int i = from; i <= to; i += step)
        {
            const double p = mono[ref + i], q = mono[ref + lag + i];
            c += p * q; a += p * p; b += q * q;
        }
        return c / std::sqrt (a * b);
    };
    int best = mid; double bv = -2;
    const int coarse = std::max (1, (int) (guess / 200));
    for (int k = mid - radius; k <= mid + radius; k += coarse)
        if (const double v = ncc (k); v > bv) { bv = v; best = k; }
    if (coarse > 1)
        for (int k = best - coarse + 1, e = best + coarse; k < e; ++k)
            if (const double v = ncc (k); v > bv) { bv = v; best = k; }
    const double a = ncc (best - 1), b = ncc (best + 1), den = a - 2 * bv + b;
    quality = bv;
    return best + (den < -1e-12 ? std::clamp (0.5 * (a - b) / den, -0.5, 0.5) : 0.0);
}

double PsolaShifter::peakNear (double from, double to) const noexcept
{
    auto i = (int64_t) std::ceil (from); auto best = i; float bv = -1;
    for (const auto e = (int64_t) to; i < e; ++i)
        if (const float v = std::abs (env[i]); v > bv) { bv = v; best = i; }
    return (double) best;
}

double PsolaShifter::centreOf (double mark, double T) const noexcept
{
    const auto c = (int64_t) std::llround (mark); const int h = (int) (0.5 * T); double re = 0, im = 0;
    for (int i = -h; i <= h; ++i) { const double e = (double) env[c + i] * env[c + i], a = 2 * kPi * i / T; re += e * std::cos (a); im += e * std::sin (a); }
    return re * re + im * im < 1e-24 ? 0.0 : std::atan2 (im, re) * T / (2 * kPi);
}

void PsolaShifter::schedule() noexcept
{
    s0 = s1; d0 = d1; b0 = b1; g0 = g1; cycle = 0;
    plan();
    b1 = cycle > 0 ? beta : 1.0; g1 = b1 > 1 && ! grains ? (float) std::pow (b1, 0.9) : 1.0f;
    const double step = s1 - s0; h0 = h1 = step;
    plain = b0 == 1 && b1 == 1 && (! grains || d0 == d1);
    if (plain || cycle <= 0) return;
    const double ahead = (double) delay - SincTable::half - 2 - d0;       // a faster copy must not outrun the input
    if ((b0 - 1) * step > ahead) b0 = 1 + std::max (0.0, ahead) / step;
    h0 = std::min (step, cycle / b0); h1 = std::min (step, cycle / b1);
}

void PsolaShifter::plan() noexcept
{
    const double newest = (double) now - 1;
    const double src = s0 + d0;                       // input position sounding right now
    auto c = controlAt (src + 0.5 * std::max (1.0f, ctl[(size_t) ((ctlHead + 255) % 256)].period));
    const bool sizing = beta != 1 && ! grains;
    if (sizing && ! c.voiced)
    {
        // The detector needs a few cycles to be sure. Where the wave already (or still) repeats, resize it too,
        // or the first and last cycles of a syllable sound like another person.
        const Control* near = nullptr; double best = 0.015 * fs;
        for (const auto& k : ctl) if (k.voiced && k.period > 2 && (k.centre > src || b0 != 1)) if (const double d = std::abs (k.centre - src); d < best) { best = d; near = &k; }
        double q = 0; if (near != nullptr && src + 1.42 * near->period + 4 <= newest) findPeriod (src, near->period, q);
        if (q > 0.7) c = *near;
    }
    const double T = c.period;

    if (! c.voiced || T < 2)
    {
        onMarks = false; badCount = 0;
        const double step = fs * 0.005;
        s1 = s0 + step;
        if (d0 != 0)
        {
            // Return to zero displacement where the splice is inaudible.
            float e = 0; const float sim = similarity (src, s0, (int) step, e);
            heldFor += step;
            if (sim > 0.5f || e < 1e-5f || heldFor > fs * 0.06) { d1 = 0; heldFor = 0; }
        }
        return;
    }
    heldFor = 0; cycle = T;

    if (! onMarks)
    {
        // Slide onto the first energy peak without changing the displacement.
        const double a = peakNear (src + 0.25 * T, std::min (src + 1.25 * T, newest - 2));
        s1 = s0 + std::max (0.25 * T, a - src);
        onMarks = true; badCount = 0;
        return;
    }

    // Read the correction slightly ahead: cancels the delay of its smoothing filter.
    const double ratio = std::exp2 (std::clamp ((double) controlAt (src + 0.5 * T + 0.008 * fs).shift + ctl[(size_t) ((ctlHead + 255) % 256)].ahead, -14.0, 14.0) / 12.0);
    const double reach = newest - 0.42 * T - 4;       // latest mark we can still verify
    double period = T, next = src;
    bool haveNext = false;
    if (src + T <= reach)
    {
        double q = 0; double p = findPeriod (src, T, q);
        if (q < 0.45 && grains) p = T;                // a backing voice must not fall back to the sung note
        else if (q < 0.45)
        {
            if (++badCount >= 2) { onMarks = false; }
            s1 = s0 + T; return;                      // irregular cycle: pass it through
        }
        badCount = 0; period = p; haveNext = true;
        // Very slow pull of the marks towards the energy peak (at most ~2.5 cents).
        const double off = peakNear (src + p - 0.5 * T, std::min (src + p + 0.5 * T, newest)) - (src + p);
        next = src + p + (sizing ? std::clamp (0.1 * centreOf (src, T), -0.004 * T, 0.004 * T) : std::clamp (0.05 * off, -0.0015 * T, 0.0015 * T));
    }

    s1 = s0 + (haveNext ? next - src : period) / ratio;   // ratio 1 keeps the displacement constant
    if (! haveNext && ! grains && std::abs (ratio - 1) < 1e-4) { d1 = d0; return; }     // a low voice in a short delay: no shift is asked for, so no cycle is repeated
    // Choose the cycle closest in time to the new synthesis mark.
    double pick = haveNext ? next : src, bestDist = std::abs (pick - s1);
    const auto consider = [&] (double m) { if (const double k = std::abs (m - s1); k < bestDist) { bestDist = k; pick = m; } };
    if (haveNext)
    {
        if (std::abs (src - s1) < bestDist) consider (src);
        double m = next;
        for (int k = 0; k < (grains ? 4 : 1) && m - s1 < -0.5 * period && m + period <= reach; ++k)
        {
            double q = 0; const double p2 = findPeriod (m, period, q);
            if (q <= 0.45 && ! grains) break;
            m += q > 0.45 ? p2 : period; consider (m);
        }
    }
    d1 = std::min (pick - s1, (double) delay - SincTable::half - 2);
    if (std::abs (d1 - d0) < 1e-7) d1 = d0;
}

void PsolaShifter::advance (float m) noexcept
{
    envState += (float) std::min (1.0, 2 * kPi * 900 / fs) * (m - envState);
    env.write (now, envState);
    ++now;
}

PsolaShifter::Mix PsolaShifter::mix (double u) const noexcept
{
    if (plain)
    {
        const float w = (float) (0.5 - 0.5 * std::cos (kPi * std::clamp ((u - s0) / (s1 - s0), 0.0, 1.0)));
        return { u + d0, u + d1, 1 - w, w };
    }
    const auto fall = [] (double x) { return x >= 1 ? 0.0f : (float) (0.5 + 0.5 * std::cos (kPi * std::max (0.0, x))); };
    return { s0 + d0 + b0 * (u - s0), s1 + d1 + b1 * (u - s1), g0 * fall ((u - s0) / h0), g1 * fall ((s1 - u) / h1) };
}

void PsolaShifter::process (float& left, float& right) noexcept
{
    const float m = 0.5f * (left + right);
    l.write (now, left); r.write (now, right); mono.write (now, m); advance (m);

    const double u = (double) (now - 1 - delay);
    while (u >= s1) schedule();
    const bool sized = b0 != 1 || b1 != 1;
    if (plain && d0 == d1) { left = sinc.read (l, u + d0); right = sinc.read (r, u + d0); }
    else
    {
        const auto k = mix (u);
        left  = k.wa * sinc.read (l, k.a) + k.wb * sinc.read (l, k.b);
        right = k.wa * sinc.read (r, k.a) + k.wb * sinc.read (r, k.b);
    }
    if (! sized && dcL[2] == 0 && dcR[2] == 0) return;     // size untouched: nothing is added to the sound
    // Only what the resizing added is levelled; the voice itself is never filtered. Three poles, because the
    // difference also holds the original note, which must not leak into a corrected one.
    const auto t = now - 1 - delay; float x = sized ? left - l[t] : 0.0f, y = sized ? right - r[t] : 0.0f, rest = 0;
    for (int i = 0; i < 3; ++i) { x = dcL[(size_t) i] += dcK * (x - dcL[(size_t) i]); y = dcR[(size_t) i] += dcK * (y - dcR[(size_t) i]); rest += std::abs (x) + std::abs (y); }
    if (! sized && rest < 1.0e-7f) { dcL.fill (0); dcR.fill (0); }
    left -= x; right -= y;
}

float PsolaShifter::processMono (float x) noexcept
{
    mono.write (now, x); advance (x);
    const double u = (double) (now - 1 - delay);
    while (u >= s1) schedule();
    if (plain && d0 == d1) return sinc.read (mono, u + d0);
    const auto k = mix (u);
    return (k.wa > 0 ? k.wa * sinc.read (mono, k.a) : 0.0f) + (k.wb > 0 ? k.wb * sinc.read (mono, k.b) : 0.0f);
}
} // namespace vf
