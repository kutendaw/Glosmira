// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Denoiser.h"
#include "rnnoise.h"

namespace vfapp
{
using vf::kPi;
static constexpr int phases = 128;

void Resampler::design (double cutoff, int h)
{
    half = h; const int taps = 2 * h; table.assign ((size_t) ((phases + 1) * taps), 0.0f);
    for (int p = 0; p <= phases; ++p)
    {
        double sum = 0; auto* row = table.data() + p * taps;
        for (int k = 0; k < taps; ++k)
        {
            const double t = k - h + 1 - (double) p / phases, x = kPi * t * cutoff, r = t / h;
            const double w = std::abs (r) < 1 ? 0.42 + 0.5 * std::cos (kPi * r) + 0.08 * std::cos (2 * kPi * r) : 0.0;
            const double v = w * (std::abs (x) < 1e-9 ? 1.0 : std::sin (x) / x); row[k] = (float) v; sum += v;
        }
        for (int k = 0; k < taps; ++k) row[k] = (float) (row[k] / sum);
    }
}
float Resampler::read (const vf::History& h, double pos) const noexcept
{
    const double fl = std::floor (pos); const auto i = (int64_t) fl; const float f = (float) ((pos - fl) * phases); const int p = std::min ((int) f, phases - 1), taps = 2 * half; const float a = f - (float) p;
    const auto* r0 = table.data() + p * taps; const auto* r1 = r0 + taps; float s = 0;
    for (int k = 0; k < taps; ++k) s += h[i + k - half + 1] * (r0[k] + a * (r1[k] - r0[k]));
    return s;
}

void VoiceGate::decide (float voice, bool talk, bool kept) noexcept
{
    // Voice lasts; a key stroke or a mouse click is too short. The sound is two or three frames behind the
    // detector, so three frames cost nothing. After a longer pause "talk" wants five.
    const bool chat = sinceVoice < 80;                      // spoken within the last 0.8 s: be lenient
    voiced = voice > (chat ? 0.4f : talk ? 0.7f : 0.8f) ? voiced + 1 : 0; keptRun = kept ? keptRun + 1 : 0;      // kept: nearly untouched by the network
    if (voiced >= (chat ? 2 : talk ? 5 : 3) || (! talk && keptRun >= 15)) { hold = talk ? 30 : 40; sinceVoice = 0; } else { if (voiced == 0 && hold > 0) --hold; sinceVoice = std::min (sinceVoice + 1, 100000); }
    target = hold > 0 ? 1.0f : ! talk ? 0.1f : chat ? 0.2f : 0.0f;          // between words only a dip, silence once the talking has stopped
}

Denoiser::Denoiser() : st (rnnoise_create (nullptr), rnnoise_destroy) {}
Denoiser::~Denoiser() = default;

void Denoiser::prepare (double sampleRate, int block)
{
    fs = sampleRate; ratio = fs / 48000; native = std::abs (ratio - 1) < 1e-9; aligned = native && block > 0 && block % frame == 0;
    const double r = std::max (1.0, ratio); down.design (0.93 / r, (int) std::ceil (24 * r)); up.design (0.93 * std::min (1.0, ratio), 24);
    in.prepare ((int) (fs * 0.4)); for (auto* h : { &dry, &wet }) h->prepare (19200);
    blend.prepare (fs, 15); blend.snap (0); amount.prepare (48000, 30);
    active = false;
    extra = aligned ? 0 : native ? frame : frame + down.half / ratio + up.half + 4; delayMs = (inner + extra) / 48.0;
}
void Denoiser::restart() noexcept
{
    rnnoise_init (st.get(), nullptr); in.clear(); dry.clear(); wet.clear(); written = made = asked = 0; warm = (int) std::ceil ((inner + frame + extra) * ratio); gate.reset();
}
void Denoiser::runFrame() noexcept
{
    float b[frame]; const int l = level.load (std::memory_order_relaxed);
    for (int i = 0; i < frame; ++i) { const auto k = made + i; const float v = native ? in[k] : down.read (in, (double) k * ratio); dry.write (k, v); b[i] = v * 32768.0f; }
    const float voice = rnnoise_process_frame (st.get(), b, b); constexpr float g = 1.0f / 32768;
    float ew = 0, ed = 1e-9f; for (int i = 0; i < frame; ++i) { const float w = b[i] * g, d = dry[made + i - inner]; ew += w * w; ed += d * d; }
    if (l >= 3) gate.decide (voice, l >= 4, ew > 0.3f * ed && ed > frame * 1e-5f); else { gate.reset(); gate.sinceVoice = voice > 0.4f ? 0 : 100; }
    // On a voice the network may take away 10 dB at most: a click then no longer punches a hole in the word.
    amount.set (l == 1 ? 0.65f : gate.sinceVoice < 10 ? 0.68f : 1.0f);
    for (int i = 0; i < frame; ++i)
    {
        const float d = dry[made + i - inner], w = std::isfinite (b[i]) ? b[i] * g : 0.0f;
        wet.write (made + i, gate.next() * (d + amount.next() * (w - d)));
    }
    made += frame;
}
void Denoiser::process (float* x, int n) noexcept
{
    const bool on = level.load (std::memory_order_relaxed) > 0;
    if (! on && blend.value() == 0) { active = false; return; }
    if (! active) { restart(); active = true; blend.snap (0); }
    for (int from = 0; from < n; )                          // chunks keep the histories within bounds
    {
        const int k = std::min (n - from, 2048); for (int i = 0; i < k; ++i) { if (! std::isfinite (x[from + i])) x[from + i] = 0; in.write (written + i, x[from + i]); }       // a broken sample would silence the network for good
        written += k; while (native ? made + frame <= written : (double) (made + frame) * ratio + down.half + 1 < (double) written) runFrame();
        if (aligned && made < written) { aligned = false; extra = frame; delayMs = (inner + extra) / 48.0; warm = std::max (warm, 2 * frame); }     // an unexpected block size
        for (int i = 0; i < k; ++i)
        {
            const int64_t t = asked++; const double at = native ? (double) t - extra : (double) t / ratio - extra; const float w = native ? wet[(int64_t) at] : up.read (wet, at);
            if (warm > 0) --warm; else blend.set (on ? 1.0f : 0.0f);
            const float m = blend.next(); x[from + i] += m * (w - x[from + i]);
        }
        from += k;
    }
}
}
