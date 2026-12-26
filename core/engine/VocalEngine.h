// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// The one processing engine used by both the plug-in and the Glosmira app.
#pragma once
#include "../dsp/Effects.h"
#include "../pitch/Harmony.h"
#include "../pitch/PitchCorrector.h"
#include "../pitch/PitchDetector.h"
#include "../pitch/PsolaShifter.h"
#include "Parameters.h"

namespace vf
{
enum class Module { pitch, fun, eq, deesser, compressor, saturation, doubler, delay, reverb };

/** Written by the audio thread, read by the UI. */
struct Telemetry
{
    std::atomic<float> inPeak { 0 }, outPeakL { 0 }, outPeakR { 0 };          // max since last read
    std::atomic<bool>  inClip { false }, outClip { false };                   // latched until cleared
    std::atomic<float> sungNote { -1 }, targetNote { -1 }, shift { 0 };       // MIDI / semitones
    std::array<std::atomic<float>, Harmony::voices> harmony {};               // MIDI note of each backing voice, 0 when silent
    std::array<std::atomic<float>, 5> eqGain {};                              // dB each EQ band applies right now
    /** The voice right after the EQ, about 48 kHz, for the spectrum display. A display may read a torn window; that is harmless. */
    static constexpr int scopeSize = 8192; std::array<std::atomic<float>, (size_t) scopeSize> scope {}; std::atomic<uint32_t> scopePos { 0 }; std::atomic<float> scopeRate { 48000 };
    std::atomic<float> compGr { 0 }, deessGr { 0 }, limitGr { 0 };            // dB, positive
};

class VocalEngine
{
public:
    static constexpr double highQualityMs = 30.0, lowLatencyMs = 15.0;
    static constexpr float formantRange = 6.0f;      // semitones at 100 %

    /** Allocates everything. Never call from the audio callback. */
    void prepare (double sampleRate);
    void reset() noexcept;

    /** In-place stereo processing; any block length, real-time safe. */
    void process (float* left, float* right, int numSamples, const ParamValues&, double bpm = 0) noexcept;

    /** Latency in samples for a mode (0 = high quality, 1 = low latency, 2 = no pitch correction, only the limiter's look-ahead). */
    int latencyFor (int mode) const noexcept;
    int latencySamples() const noexcept { return latencyFor (mode); }

    /** Processing order. Fixed today, but nothing else depends on it. */
    std::array<Module, 9> order { Module::pitch, Module::fun, Module::eq, Module::deesser, Module::compressor,
                                  Module::saturation, Module::doubler, Module::delay, Module::reverb };
    Telemetry telemetry;

private:
    static constexpr int subBlock = 32;
    void processSub (float* l, float* r, int n, const ParamValues&, double bpm) noexcept;
    void runPitch (float* l, float* r, int n, const ParamValues&) noexcept;
    template <typename M> void runModule (M&, ModuleSwitch&, float* l, float* r, int n) noexcept;

    double fs = 48000; int mode = 0; bool primed = false;
    PitchDetector detector; PitchCorrector corrector; PsolaShifter shifter; Harmony harmony; bool detecting = false;
    FunBox fun; Equalizer eq; DeEsser deesser; Compressor comp; Saturator sat; Doubler doubler; StereoDelay delay; Reverb reverb; Limiter limiter;
    ModuleSwitch pitchSw, funSw, eqSw, deessSw, compSw, satSw, dblSw, delaySw, revSw, limSw;
    Ramp inGain, outGain, wet, bypass, swap, dryLate; int swapHold = 0;      // swap: silence around a change of the delay
    History rawL, rawR; int64_t pos = 0; int scopeStep = 1, scopeCount = 0; float scopeSum = 0;
};
} // namespace vf
