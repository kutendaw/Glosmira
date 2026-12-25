// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Effect modules. Each processes a stereo sample pair in place, allocates only in prepare().
#pragma once
#include "Common.h"

namespace vf
{
//==============================================================================
struct EqBand { bool on = false; float freq = 1000, gainDb = 0, q = 1; bool dynamic = false; float threshold = -30; };
struct EqSettings
{
    bool hpfOn = false, lpfOn = false; float hpfFreq = 80, lpfFreq = 16000;
    std::array<EqBand, 5> bands {};     // 0 = low shelf, 1..3 = bell, 4 = high shelf
};
/** Total EQ magnitude; the display uses the same coefficients as the audio. */
double eqMagnitudeDb (const EqSettings&, double freq, double fs);
Svf::Type eqBandType (int band) noexcept;

class Equalizer
{
public:
    void prepare (double fs);
    void reset() noexcept;
    void update (const EqSettings&, int numSamples) noexcept;   // once per sub-block
    void process (float& l, float& r) noexcept;
    /** Gain in use right now. With `dynamic` a band moves from 0 to its set gain as its own range gets louder than the threshold. */
    float bandGain (int b) const noexcept { return s[(size_t) b + 2].g; }
    static float share (float levelDb, float threshold) noexcept;           // 0..1 of the set gain
private:
    struct Detector { Svf f; Svf::Coeffs c; float env = 0, held = 0; bool on = false; };
    std::array<Detector, 5> det; bool anyDynamic = false; float envK = 0;
    struct Section
    {
        Svf::Type type = Svf::Type::bell; Svf::Coeffs c, target; Svf l, r; int ramp = 0;
        float on = 0, f = 1000, g = 0, q = 1, tOn = 0; bool primed = false;
    };
    void glide (Section&, bool on, float f, float g, float q, float k) noexcept;
    double fs = 48000;
    std::array<Section, 9> s;           // 2x HPF, 5 bands, 2x LPF (24 dB/oct cuts)
};

//==============================================================================
struct CompressorSettings { float threshold = -20, ratio = 3, attackMs = 10, releaseMs = 120, kneeDb = 8, makeupDb = 0; };
class Compressor
{
public:
    static float curve (float levelDb, const CompressorSettings&) noexcept;   // gain change in dB (<= 0)
    void prepare (double fs);
    void reset() noexcept;
    void update (const CompressorSettings&) noexcept;
    void process (float& l, float& r) noexcept;
    float reductionDb() const noexcept { return -gr; }
private:
    double fs = 48000; CompressorSettings s; float att = 0, rel = 0, gr = 0, rms = 0, rmsK = 0; Ramp makeup;
};

//==============================================================================
struct DeEsserSettings { float freq = 6000, threshold = -32, reductionDb = 8, intensity = 0.5f; };
class DeEsser
{
public:
    void prepare (double fs);
    void reset() noexcept;
    void tune() noexcept;
    void update (const DeEsserSettings&) noexcept;
    void process (float& l, float& r) noexcept;
    float reductionDb() const noexcept { return -gr; }
private:
    double fs = 48000; DeEsserSettings s; Svf::Coeffs c; Svf hl, hr, sl, sr; double shelfG = 0.3; float freq = 6000;
    float hiEnv = 0, loEnv = 0, gr = 0, envAtt = 0, envRel = 0, gAtt = 0, gRel = 0;
};

//==============================================================================
struct SaturatorSettings { float drive = 0.2f, harmonics = 0.3f, levelDb = 0; };
class Saturator                                        // 4x oversampled soft clipper
{
public:
    void prepare (double fs);
    void reset() noexcept;
    void update (const SaturatorSettings&) noexcept;
    void process (float& l, float& r) noexcept;
private:
    struct Channel { std::array<Svf, 4> up, down; double dcX = 0, dcY = 0; };
    float shape (Channel&, float x, double gain, double bias) noexcept;
    std::array<Svf::Coeffs, 4> lp; Channel cl, cr; Ramp drive, bias, level; double dcR = 0.999;
};

//==============================================================================
struct FunSettings { float tone = 0, crush = 0.3f, noise = 0.2f, chop = 0, chopHz = 11, drop = 0; };
class FunBox                                           // joke voices: bad microphones, rotors, lost packets
{
public:
    void prepare (double fs);
    void reset() noexcept;
    void update (const FunSettings&) noexcept;
    void process (float& l, float& r) noexcept;
private:
    float white() noexcept { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (int32_t) seed * 4.6566e-10f; }
    double splice (double from, bool older) const noexcept;
    double fs = 48000; WakeFade wake; History hl, hr; SincTable sinc; int64_t pos = 0; uint32_t seed = 1;
    double ratio = 1, lag = 0, oldLag = 0, minLag = 0, maxLag = 0; int fade = 0, fadeLen = 1;         // tone
    double held = 1, step = 1, scale = 2048; float hx = 0, hy = 0;                                    // crush
    double hum = 0, turn = 0, turnInc = 0; float bright = 0, dull = 0, rumble = 0, kBright = 0, kDull = 0, kRumble = 0;
    float dropChance = 0; int segment = 0, loop = 0, into = 0; int64_t loopFrom = 0; bool lost = false, stutter = false;
    Ramp tone, crush, noise, chop, gate;
};

//==============================================================================
struct DoublerSettings { float level = 0.35f, width = 0.9f, detune = 0.45f; };
class Doubler                                          // two slightly late, slowly detuned copies, left and right
{
public:
    void prepare (double fs);
    void reset() noexcept;
    void update (const DoublerSettings&) noexcept;
    void process (float& l, float& r) noexcept;
private:
    double fs = 48000, phA = 0, phB = 0; WakeFade wake; History line; SincTable sinc; int64_t pos = 0; Svf hp; Svf::Coeffs hpC; Ramp level, width, depth;
};

//==============================================================================
struct DelaySettings { float timeMs = 350, feedback = 0.25f, mix = 0.15f; };
class StereoDelay
{
public:
    static constexpr double maxSeconds = 8.0;           // a whole note at 30 BPM
    void prepare (double fs);
    void reset() noexcept;
    void update (const DelaySettings&) noexcept;
    void process (float& l, float& r) noexcept;
private:
    double fs = 48000; WakeFade wake; History bl, br; int64_t pos = 0;
    double cur = 0, next = 0, wanted = 0; float fade = 1, fadeInc = 0.001f;
    Ramp fb, mix; float dl = 0, dr = 0, damp = 0.5f; int64_t origin = 0;
};

//==============================================================================
struct ReverbSettings { float size = 0.5f, decay = 1.6f, preDelayMs = 20, damping = 0.45f, mix = 0.15f; };
class Reverb                                            // diffused 8-line feedback delay network
{
public:
    void prepare (double fs);
    void reset() noexcept;
    void update (const ReverbSettings&) noexcept;
    void process (float& l, float& r) noexcept;
private:
    WakeFade wake; double fs = 48000; int64_t pos = 0;
    History pre; std::array<History, 4> ap; std::array<int, 4> apLen {};
    std::array<History, 8> line; std::array<float, 8> len {}, lenTarget {}, gain {}, gainTarget {}, state {};
    std::array<float, 9> vel {}; float preLen = 0, preTarget = 0, glide = 0, damp = 0.4f, low = 0, lowK = 0, lfo = 0, lfoInc = 0;
    float decay = 1.6f; bool primed = false; Ramp mix;
};

//==============================================================================
class Limiter                                           // look-ahead, never exceeds the ceiling
{
public:
    void prepare (double fs);
    void reset() noexcept;
    int latency() const noexcept { return look; }
    void update (float ceilingDb) noexcept { ceiling = dbToGain (ceilingDb); }
    /** `amount` 0..1 fades limiting in and out; the delay is always applied. */
    void process (float& l, float& r, float amount) noexcept;
    float reductionDb() const noexcept { return -gainToDb (lastGain); }
private:
    int look = 72; int64_t pos = 0; History bl, br;
    std::vector<float> box; double boxSum = 0;          // moving average of the held gain
    struct Item { int64_t i; float g; }; std::vector<Item> dq; size_t qh = 0, qt = 0;
    float ceiling = 1, held = 1, rel = 0, lastGain = 1;
};
} // namespace vf
