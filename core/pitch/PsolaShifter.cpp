// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "PsolaShifter.h"

namespace vf
{
void PsolaShifter::prepare (double sampleRate, int maxLatency)
{
    fs = sampleRate;
    const int size = maxLatency + (int) (fs * 0.12);
    for (auto* h : { &l, &r, &mono, &env }) h->prepare (size);
    delay = maxLatency;
    reset();
}

void PsolaShifter::reset() noexcept
{
    for (auto* h : { &l, &r, &mono, &env }) h->clear();
    now = 0; envState = 0; ctlHead = 0; ctl.fill ({});
    s0 = -(double) delay; s1 = s0 + fs * 0.005; d0 = d1 = 0;
    onMarks = false; badCount = 0; heldFor = 0;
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

void PsolaShifter::schedule() noexcept
{
    s0 = s1; d0 = d1;
    const double newest = (double) now - 1;
    const double src = s0 + d0;                       // input position sounding right now
    const auto c = controlAt (src + 0.5 * std::max (1.0f, ctl[(size_t) ((ctlHead + 255) % 256)].period));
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
    heldFor = 0;

    if (! onMarks)
    {
        // Slide onto the first energy peak without changing the displacement.
        const double a = peakNear (src + 0.25 * T, std::min (src + 1.25 * T, newest - 2));
        s1 = s0 + std::max (0.25 * T, a - src);
        onMarks = true; badCount = 0;
        return;
    }

    // Read the correction slightly ahead: cancels the delay of its smoothing filter.
    const double ratio = std::exp2 (std::clamp ((double) controlAt (src + 0.5 * T + 0.008 * fs).shift, -12.0, 12.0) / 12.0);
    const double reach = newest - 0.42 * T - 4;       // latest mark we can still verify
    double period = T, next = src;
    bool haveNext = false;
    if (src + T <= reach)
    {
        double q = 0; const double p = findPeriod (src, T, q);
        if (q < 0.45)
        {
            if (++badCount >= 2) { onMarks = false; }
            s1 = s0 + T; return;                      // irregular cycle: pass it through
        }
        badCount = 0; period = p; haveNext = true;
        // Very slow pull of the marks towards the energy peak (at most ~2.5 cents).
        const double off = peakNear (src + p - 0.5 * T, std::min (src + p + 0.5 * T, newest)) - (src + p);
        next = src + p + std::clamp (0.05 * off, -0.0015 * T, 0.0015 * T);
    }

    s1 = s0 + (haveNext ? next - src : period) / ratio;   // ratio 1 keeps the displacement constant
    // Choose the cycle closest in time to the new synthesis mark.
    double pick = haveNext ? next : src, bestDist = std::abs (pick - s1);
    const auto consider = [&] (double m) { if (const double k = std::abs (m - s1); k < bestDist) { bestDist = k; pick = m; } };
    if (haveNext)
    {
        if (std::abs (src - s1) < bestDist) consider (src);
        if (next - s1 < -0.5 * period && next + period <= reach)
        {
            double q = 0; const double p2 = findPeriod (next, period, q);
            if (q > 0.45) consider (next + p2);
        }
    }
    d1 = std::min (pick - s1, (double) delay - SincTable::half - 2);
    if (std::abs (d1 - d0) < 1e-7) d1 = d0;
}

void PsolaShifter::process (float& left, float& right) noexcept
{
    const float m = 0.5f * (left + right);
    l.write (now, left); r.write (now, right); mono.write (now, m);
    envState += (float) std::min (1.0, 2 * kPi * 900 / fs) * (m - envState);
    env.write (now, envState);
    ++now;

    const double u = (double) (now - 1 - delay);
    while (u >= s1) schedule();

    const double a = u + d0;
    if (d0 == d1) { left = sinc.read (l, a); right = sinc.read (r, a); return; }
    const double b = u + d1;
    const float w = (float) (0.5 - 0.5 * std::cos (kPi * std::clamp ((u - s0) / (s1 - s0), 0.0, 1.0)));
    left  = (1 - w) * sinc.read (l, a) + w * sinc.read (l, b);
    right = (1 - w) * sinc.read (r, a) + w * sinc.read (r, b);
}
} // namespace vf
