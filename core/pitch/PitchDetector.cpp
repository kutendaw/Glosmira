// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "PitchDetector.h"

namespace vf
{
void PitchDetector::prepare (double sampleRate)
{
    fs = sampleRate;
    decim = std::max (1, (int) std::lround (fs / 24000.0));
    fsD = fs / decim;
    hop = std::max (1, (int) std::lround (fsD * 0.002));
    lagMin = (int) std::floor (fsD / maxHz);
    lagMax = (int) std::ceil (fsD / minHz) + 2;

    lpA = Svf::Coeffs::make (Svf::Type::lowpass, fs, 2200.0, 0.5412);
    lpB = Svf::Coeffs::make (Svf::Type::lowpass, fs, 2200.0, 1.3066);
    hpC = Svf::Coeffs::make (Svf::Type::highpass, fs, 55.0, 0.7071);

    groups.clear(); windowOf.assign ((size_t) lagMax + 2, 0);
    const int minWindow = (int) (fsD * 0.008);
    for (int a = std::max (1, lagMin - 1); a <= lagMax + 1;)
    {
        const int b = std::min (lagMax + 2, std::max (a + 8, (int) (a * 1.25)));
        const int w = std::max (minWindow, (int) (1.4 * b));
        groups.push_back ({ a, b, w });
        for (int t = a; t < b; ++t) windowOf[(size_t) t] = w;
        a = b;
    }
    histLen = 2 * lagMax + (int) (1.4 * (lagMax + 2)) + 16;
    hist.assign ((size_t) histLen * 2, 0.0);
    cum.assign ((size_t) histLen * 2, 0.0);
    corr.assign ((size_t) lagMax + 2, 0.0);
    nsdf.assign ((size_t) lagMax + 2, 0.0);
    reset();
}

void PitchDetector::reset() noexcept
{
    std::fill (hist.begin(), hist.end(), 0.0);
    std::fill (cum.begin(), cum.end(), 0.0);
    std::fill (corr.begin(), corr.end(), 0.0);
    lp1.reset(); lp2.reset(); hp1.reset();
    phase = hopCount = pos = cumAge = 0; inCount = 0;
    voiced = false; onCount = offCount = pendingCount = medCount = 0; tracked = pending = 0;
    out = {};
}

bool PitchDetector::push (float in) noexcept
{
    ++inCount;
    const double y = hp1.process (lp2.process (lp1.process (in, lpA), lpB), hpC);
    if (++phase < decim) return false;
    phase = 0;

    const double prevCum = cum[(size_t) pos];
    pos = pos == 0 ? histLen - 1 : pos - 1;
    hist[(size_t) pos] = hist[(size_t) (pos + histLen)] = y;
    cum[(size_t) pos] = cum[(size_t) (pos + histLen)] = prevCum + y * y;

    const double* h = hist.data() + pos;
    for (const auto& g : groups)
    {
        const double* old = h + g.window;
        const double oldX = old[0];
        double* c = corr.data();
        for (int t = g.first; t < g.last; ++t)
            c[t] += y * h[t] - oldX * old[t];
    }

    if (++hopCount < hop) return false;
    hopCount = 0;
    if (++cumAge > 20000)   // keep the cumulative energy small so it never loses precision
    {
        cumAge = 0;
        const double base = cum[(size_t) (pos + histLen - 1)];
        for (auto& v : cum) v -= base;
        for (const auto& g : groups)   // and re-derive correlation sums exactly
            for (int t = g.first; t < g.last; ++t)
            {
                double s = 0;
                for (int j = 0; j < g.window; ++j) s += h[j] * h[j + t];
                corr[(size_t) t] = s;
            }
    }
    analyse();
    return true;
}

double PitchDetector::nsdfDirect (int lag, int window) const noexcept
{
    const double* h = hist.data() + pos;
    double c = 0, e = 1e-12;
    for (int j = 0; j < window; ++j) { c += h[j] * h[j + lag]; e += h[j] * h[j] + h[j + lag] * h[j + lag]; }
    return 2 * c / e;
}

void PitchDetector::analyse() noexcept
{
    const double* cu = cum.data() + pos;
    for (int t = std::max (1, lagMin - 1); t <= lagMax + 1; ++t)
    {
        const int w = windowOf[(size_t) t];
        const double e = (cu[0] - cu[w]) + (cu[t] - cu[t + w]);
        nsdf[(size_t) t] = 2.0 * corr[(size_t) t] / (e + 2e-8 * w);   // floor near -77 dBFS
    }

    // A long period is penalised slightly so that multiples of the true period lose; a real
    // sub-octave (strong 2nd harmonic at T/2) still wins because its peak is clearly higher.
    // The cleaner the tone, the smaller the penalty: a vowel resonating on the 2nd harmonic can
    // reach 0.95 at T/2, while in a clean tone true multiples differ by far less than 0.02.
    double top = 0; for (int t = lagMin; t <= lagMax; ++t) top = std::max (top, nsdf[(size_t) t]);
    const double octave = std::clamp (0.014 + 0.3 * (1.0 - top), 0.014, 0.05);

    double best = -1, bestV = 0; int bestLag = 0;
    double contV = 0; int contLag = 0;
    for (int t = lagMin; t <= lagMax; ++t)
    {
        const double v = nsdf[(size_t) t];
        if (v < 0.3 || v < nsdf[(size_t) t - 1] || v <= nsdf[(size_t) t + 1]) continue;
        double s = v - octave * std::log2 ((double) t / lagMin);
        if (voiced && tracked > 0)
        {
            const double st = 12.0 * std::log2 (t / tracked);
            // Must stay below the octave penalty, or a wrong first guess would lock in.
            s += 0.6 * octave * std::exp (-0.25 * st * st);
            if (std::abs (st) < 2.0 && v > contV) { contV = v; contLag = t; }
        }
        if (s > best) { best = s; bestV = v; bestLag = t; }
    }

    int lag = bestLag; double value = bestV;
    if (voiced && lag > 0 && tracked > 0)
    {
        const double st = std::abs (12.0 * std::log2 (lag / tracked));
        if (st > 2.0)
        {
            // Jump: octave / twelfth relations are suspicious and need longer confirmation.
            const bool harmonic = std::abs (st - 12) < 0.8 || std::abs (st - 19) < 0.8 || std::abs (st - 24) < 0.8;
            const int need = harmonic ? 14 : 4;
            if (pendingCount > 0 && std::abs (12.0 * std::log2 (lag / pending)) < 1.0) ++pendingCount;
            else pendingCount = 1;
            pending = lag;
            if (pendingCount < need)
            {
                if (contLag > 0 && contV > 0.5) { lag = contLag; value = contV; }
                else { lag = (int) std::lround (tracked); value = std::max (0.0, nsdf[(size_t) std::clamp (lag, lagMin, lagMax)]); }
            }
            else { pendingCount = 0; medCount = 0; }
        }
        else pendingCount = 0;
    }

    double refined = lag;
    if (lag >= lagMin && lag <= lagMax)
    {
        const int w = windowOf[(size_t) lag];
        double m = nsdfDirect (lag, w), l = nsdfDirect (lag - 1, w), r = nsdfDirect (lag + 1, w);
        if (l > m && lag - 2 > 0) { --lag; r = m; m = l; l = nsdfDirect (lag - 1, w); }
        else if (r > m && lag < lagMax) { ++lag; l = m; m = r; r = nsdfDirect (lag + 1, w); }
        const double den = l - 2 * m + r;
        const double off = den < -1e-12 ? std::clamp (0.5 * (l - r) / den, -0.5, 0.5) : 0.0;
        refined = lag + off;
    }

    // Voicing with hysteresis on periodicity.
    const bool strong = lag > 0 && value > 0.80, weak = lag > 0 && value > 0.55;
    if (! voiced)
    {
        onCount = strong ? onCount + 1 : 0;
        if (onCount >= 3) { voiced = true; offCount = 0; medCount = 0; pendingCount = 0; tracked = refined; }
    }
    else
    {
        offCount = weak ? 0 : offCount + 1;
        if (offCount >= 3) { voiced = false; onCount = 0; }
    }

    out.voiced = voiced;
    out.clarity = (float) std::clamp (value, 0.0, 1.0);
    if (voiced && lag > 0)
    {
        if (medCount == 0) med = { refined, refined, refined };
        else { med[0] = med[1]; med[1] = med[2]; med[2] = refined; }
        ++medCount;
        const double p = std::max (std::min (med[0], med[1]), std::min (std::max (med[0], med[1]), med[2]));
        tracked = p;
        out.period = (float) (p * decim);
        out.f0 = (float) (fsD / p);
    }
    const double span = lag > 0 ? windowOf[(size_t) std::clamp (lag, lagMin, lagMax)] + lag : lagMax;
    out.centre = (double) inCount - 0.5 * span * decim - (voiced ? hop * decim : 0);
}
} // namespace vf
