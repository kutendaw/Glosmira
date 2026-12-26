// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Backing voices made from the singer's own voice. Each one follows the note being sung at a
// musical interval inside the chosen key, so a third is major or minor as the key asks.
#pragma once
#include "PitchCorrector.h"
#include "PsolaShifter.h"

namespace vf
{
/** Semitones from `note` to the harmony note. `choice` is the index in the "harm1" parameter
    (0 = off). In the chromatic scale, which has no thirds or fifths of its own, fixed steps are used. */
int harmonyInterval (int choice, int note, int key, Scale scale) noexcept;

struct HarmonySettings { bool on = false; std::array<int, 2> interval { 6, 0 }; std::array<float, 2> level { 0.5f, 0.5f }; float width = 0.6f, human = 0.35f; };

class Harmony
{
public:
    static constexpr int voices = 2;
    void prepare (double sampleRate, double frameSeconds, int maxLatency);
    void reset() noexcept;
    void setLatency (int samples) noexcept;
    void update (const HarmonySettings&) noexcept;
    bool active() const noexcept { return ! (voice[0].sw.idle() && voice[1].sw.idle()); }

    /** One pitch frame. `age`: how many samples ago the frame's centre was; `note`: the lead's scale note or < 0;
        `leadShift`: correction applied to the lead; `timbre`: size of the voice in semitones. */
    void pushFrame (const PitchFrame&, double age, float midi, float note, float leadShift, float timbre, int key, Scale) noexcept;
    /** Adds the backing voices made from `in` to the output. */
    void process (float in, float& left, float& right) noexcept;
    float shiftOf (int v) const noexcept { return voice[(size_t) v].sw.idle() ? 0.0f : voice[(size_t) v].shift; }

private:
    struct Voice
    {
        PsolaShifter shifter; ModuleSwitch sw; Ramp level, pan; WakeFade wake; History late; int choice = 0, lateBy = 0;
        float glide = 0, shift = 0, follow = 0, open = 0, dc = 0, powerIn = 0, powerOut = 0, even = 1; double phase = 0;
    };
    std::array<Voice, voices> voice;
    double fs = 48000, dt = 0.002; int64_t pos = 0; bool sounding = false; float human = 0, glideK = 0.1f, openK = 0.01f, dcK = 0.005f, levelK = 0.001f;
};
} // namespace vf
