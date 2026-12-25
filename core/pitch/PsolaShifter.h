// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Pitch-synchronous overlap-add shifter with a fixed latency.
//
// Output between two synthesis marks is a raised-cosine crossfade between two copies of the
// input, each displaced by a constant. Weights always sum to one, so there is no amplitude
// modulation, and when no shift is requested the output is exactly the delayed input.
#pragma once
#include "../dsp/Common.h"
#include "PitchDetector.h"

namespace vf
{
class PsolaShifter
{
public:
    struct Control { double centre = 0; float period = 0, shift = 0; bool voiced = false; };

    void prepare (double sampleRate, int maxLatency);
    void reset() noexcept;
    void setLatency (int samples) noexcept;          // resets the signal path
    int latency() const noexcept { return delay; }
    double time() const noexcept { return (double) now; }

    void pushControl (const Control& c) noexcept;
    void process (float& left, float& right) noexcept;

private:
    void schedule() noexcept;
    Control controlAt (double time) const noexcept;
    double findPeriod (double mark, double guess, double& quality) const noexcept;
    double peakNear (double from, double to) const noexcept;
    float similarity (double posA, double posB, int len, float& energy) const noexcept;

    double fs = 48000; int delay = 1440;
    int64_t now = 0;                                 // samples written so far
    History l, r, mono, env; SincTable sinc;
    float envState = 0;
    std::array<Control, 256> ctl {}; int ctlHead = 0;

    double s0 = 0, s1 = 1, d0 = 0, d1 = 0;           // synthesis marks and displacements
    bool onMarks = false; int badCount = 0; double heldFor = 0;
};
} // namespace vf
