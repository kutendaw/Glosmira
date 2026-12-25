// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Monophonic F0 tracker: running normalised autocorrelation (YIN / McLeod family).
//
// Correlation sums are updated recursively for every decimated sample, using a window that
// grows with the lag. High notes therefore get a short, fast window and low notes a long one.
#pragma once
#include "../dsp/Common.h"

namespace vf
{
struct PitchFrame
{
    bool   voiced = false;
    float  f0 = 0;          // Hz
    float  period = 0;      // samples at the full rate
    float  clarity = 0;     // 0..1 periodicity
    double centre = 0;      // absolute input-sample time the estimate refers to
};

class PitchDetector
{
public:
    static constexpr double minHz = 60.0, maxHz = 1400.0;

    void prepare (double sampleRate);
    void reset() noexcept;
    /** Feeds one sample; returns true when `frame()` holds a new estimate. */
    bool push (float x) noexcept;
    const PitchFrame& frame() const noexcept { return out; }
    double frameSeconds() const noexcept { return hop / fsD; }
    double time() const noexcept { return (double) inCount; }

private:
    struct Group { int first, last, window; };
    void analyse() noexcept;
    double nsdfDirect (int lag, int window) const noexcept;
    double x (int back) const noexcept { return hist[(size_t) (pos + back)]; }

    double fs = 48000, fsD = 24000;
    int decim = 2, phase = 0, hop = 48, hopCount = 0;
    int lagMin = 17, lagMax = 400, histLen = 0, pos = 0;
    int64_t inCount = 0; int cumAge = 0;
    Svf::Coeffs lpA, lpB, hpC; Svf lp1, lp2, hp1;
    std::vector<double> hist;     // mirrored, newest first: hist[pos + n] = x[now - n]
    std::vector<double> cum;      // mirrored cumulative energy, same layout
    std::vector<double> corr, nsdf;
    std::vector<Group> groups;
    std::vector<int> windowOf;

    // tracker state
    bool voiced = false; int onCount = 0, offCount = 0;
    double tracked = 0, pending = 0; int pendingCount = 0;
    std::array<double, 3> med {}; int medCount = 0;
    PitchFrame out;
};
} // namespace vf
