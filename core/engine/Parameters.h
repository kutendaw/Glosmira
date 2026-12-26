// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// The single list of processing parameters, shared by the engine, plug-in, app, UI and presets.
#pragma once
#include <array>
#include <atomic>
#include <cmath>

namespace vf
{
enum class P : int
{
    inputGain, outputGain, dryWet, bypass, latencyMode,
    pitchOn, pitchAmount, pitchSpeed, pitchHumanize, pitchVibrato, pitchTransition, pitchKey, pitchScale,
    eqOn, hpfOn, hpfFreq, lpfOn, lpfFreq,
    b1On, b1Freq, b1Gain, b1Q, b2On, b2Freq, b2Gain, b2Q, b3On, b3Freq, b3Gain, b3Q,
    b4On, b4Freq, b4Gain, b4Q, b5On, b5Freq, b5Gain, b5Q,
    deessOn, deessFreq, deessThreshold, deessReduction, deessIntensity,
    compOn, compThreshold, compRatio, compAttack, compRelease, compKnee, compMakeup,
    satOn, satDrive, satHarmonics, satLevel,
    doublerOn, doublerLevel, doublerWidth, doublerDetune,
    delayOn, delayTime, delaySync, delayDivision, delayFeedback, delayMix,
    reverbOn, reverbSize, reverbDecay, reverbPreDelay, reverbDamping, reverbMix,
    limiterOn, limiterCeiling,
    funOn, funTone, funCrush, funNoise, funChop, funChopRate, funDrop,
    b1Auto, b1Thr, b2Auto, b2Thr, b3Auto, b3Thr, b4Auto, b4Thr, b5Auto, b5Thr,     // dynamic EQ
    formant, harmOn, harm1, harm1Level, harm2, harm2Level, harmWidth, harmHuman,
    count
};
inline constexpr int numParams = (int) P::count;

enum class Kind { real, toggle, choice };
enum class Unit { none, dB, Hz, ms, seconds, percent, ratio };

struct ParamSpec
{
    P id; const char* key; const char* name; Kind kind; Unit unit;
    float min, max, def;
    float centre;                 // value at the middle of a control's travel (0 = linear)
    const char* choices;          // '|' separated, English; localised by the UI
};

const std::array<ParamSpec, (size_t) numParams>& paramSpecs() noexcept;
inline const ParamSpec& spec (P p) noexcept { return paramSpecs()[(size_t) p]; }

/** Clamps to range and replaces NaN / infinity with the default. */
float sanitise (P p, float value) noexcept;

/** Lock-free parameter store: written by any thread, read by the audio thread. */
class ParamValues
{
public:
    ParamValues() noexcept { for (int i = 0; i < numParams; ++i) v[(size_t) i].store (paramSpecs()[(size_t) i].def, std::memory_order_relaxed); }
    void set (P p, float x) noexcept { v[(size_t) p].store (sanitise (p, x), std::memory_order_relaxed); }
    float get (P p) const noexcept { return v[(size_t) p].load (std::memory_order_relaxed); }
    bool on (P p) const noexcept { return get (p) >= 0.5f; }
    int choice (P p) const noexcept { return (int) (get (p) + 0.5f); }
private:
    std::array<std::atomic<float>, (size_t) numParams> v;
};
} // namespace vf
