// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Neural noise suppression of the microphone (RNNoise, runs locally). Glosmira only.
#pragma once
#include "dsp/Common.h"
#include <atomic>
#include <memory>

struct DenoiseState;
namespace vfapp
{
struct Resampler                                        // windowed-sinc read at a fractional position
{
    void design (double cutoff, int halfLength);
    float read (const vf::History&, double pos) const noexcept;
    int half = 0; std::vector<float> table;
};
/** Opens for a voice, not for key strokes or clicks. One decision per 10 ms frame, one gain per 48 kHz sample. */
struct VoiceGate
{
    void reset() noexcept { gain = target = 1; hold = voiced = keptRun = 0; sinceVoice = 100000; }
    void decide (float voice, bool talk, bool kept = false) noexcept;       // talk: silence in pauses, otherwise only quieter
    float next() noexcept { gain += (target > gain ? kOpen : kClose) * (target - gain); return gain; }
    int sinceVoice = 100000;                                // frames
private:
    static constexpr float kOpen = 0.0052f, kClose = 0.000347f;             // 4 ms and 60 ms
    float gain = 1, target = 1; int hold = 0, voiced = 0, keptRun = 0;
};

class Denoiser
{
public:
    static constexpr int levels = 5;                        // 0 off, 1 light, 2 medium, 3 strong, 4 maximum
    Denoiser(); ~Denoiser();
    void setLevel (int l) noexcept { level = std::clamp (l, 0, levels - 1); }
    int getLevel() const noexcept { return level; }
    /** Allocates; the audio thread must not be running. */
    void prepare (double sampleRate, int blockSize);
    void process (float* x, int n) noexcept;                // in place, mono
    double latencyMs() const noexcept { return level.load() == 0 ? 0.0 : delayMs.load(); }
private:
    static constexpr int frame = 480, inner = 960;          // RNNoise: 10 ms frames, output two frames late
    void restart() noexcept; void runFrame() noexcept;
    std::unique_ptr<DenoiseState, void (*) (DenoiseState*)> st; std::atomic<int> level { 0 }; std::atomic<double> delayMs { 20 };
    double fs = 48000, ratio = 1; bool native = true, aligned = true, active = false;
    vf::History in, dry, wet; Resampler down, up; int64_t written = 0, made = 0, asked = 0; double extra = 0; int warm = 0;
    VoiceGate gate; vf::Ramp blend, amount;
};
}
