// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Pitch-synchronous overlap-add shifter with a fixed latency.
//
// Output between two synthesis marks is a raised-cosine crossfade between two copies of the
// input, each displaced by a constant. Weights always sum to one, so there is no amplitude
// modulation, and when no shift is requested the output is exactly the delayed input.
//
// The size of the voice (its formants) is changed by reading each copy faster or slower around its
// mark while the marks stay where they are, so the note does not move. In "grain" mode, meant for
// large shifts, a copy never reaches into the neighbouring cycle; otherwise an octave down would
// still sound at the old pitch.
#pragma once
#include "../dsp/Common.h"
#include "PitchDetector.h"

namespace vf
{
class PsolaShifter
{
public:
    /** `ahead`: further semitones, applied as soon as they are known instead of at `centre`. */
    struct Control { double centre = 0; float period = 0, shift = 0; bool voiced = false; float ahead = 0; };

    void prepare (double sampleRate, int maxLatency, bool grainMode = false);
    void reset() noexcept;
    void setLatency (int samples) noexcept;          // resets the signal path
    int latency() const noexcept { return delay; }
    double time() const noexcept { return (double) now; }

    void pushControl (const Control& c) noexcept;
    /** Size of the voice in semitones; 0 leaves it untouched. Takes effect from the next cycle. */
    void setFormant (float semitones) noexcept { beta = semitones == 0.0f ? 1.0 : std::exp2 (std::clamp ((double) semitones, -8.0, 8.0) / 12.0); }
    void process (float& left, float& right) noexcept;
    float processMono (float x) noexcept;            // reads and writes one channel only
    float delayed() const noexcept { return mono[now - 1 - delay]; }     // the untouched input sounding now
    bool isVoiced() const noexcept { return cycle > 0; }     // what is sounding now

private:
    void schedule() noexcept;
    void plan() noexcept;                            // chooses the next mark and its displacement
    void advance (float m) noexcept;
    struct Mix { double a, b; float wa, wb; };       // two read positions and their weights
    Mix mix (double u) const noexcept;
    Control controlAt (double time) const noexcept;
    double findPeriod (double mark, double guess, double& quality) const noexcept;
    double peakNear (double from, double to) const noexcept;
    double centreOf (double mark, double T) const noexcept;  // where the energy of the cycle sits, from `mark`
    float similarity (double posA, double posB, int len, float& energy) const noexcept;

    double fs = 48000; int delay = 1440;
    int64_t now = 0;                                 // samples written so far
    History l, r, mono, env; SincTable sinc;
    float envState = 0;
    std::array<Control, 256> ctl {}; int ctlHead = 0;

    double s0 = 0, s1 = 1, d0 = 0, d1 = 0;           // synthesis marks and displacements
    bool onMarks = false; int badCount = 0; double heldFor = 0;
    bool grains = false, plain = true; double beta = 1, b0 = 1, b1 = 1, h0 = 1, h1 = 1, cycle = 0;    // reading speeds and window lengths
    std::array<float, 3> dcL {}, dcR {}; float dcK = 0.004f;  // offset that resized cycles leave behind
    float g0 = 1, g1 = 1;                            // makes up for the energy a smaller voice loses
};
} // namespace vf
