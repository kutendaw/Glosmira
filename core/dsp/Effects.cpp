// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Effects.h"

namespace vf
{
static float coeff (double fs, double ms) noexcept { return (float) (1.0 - std::exp (-1.0 / (fs * ms * 0.001))); }

//============================================================================== EQ
static constexpr double cutQ[2] = { 0.5412, 1.3066 };

Svf::Type eqBandType (int b) noexcept
{
    return b == 0 ? Svf::Type::lowShelf : b == 4 ? Svf::Type::highShelf : Svf::Type::bell;
}

double eqMagnitudeDb (const EqSettings& e, double f, double fs)
{
    double db = 0;
    for (double q : cutQ)
    {
        if (e.hpfOn) db += Svf::Coeffs::make (Svf::Type::highpass, fs, e.hpfFreq, q).magnitudeDb (f, fs);
        if (e.lpfOn) db += Svf::Coeffs::make (Svf::Type::lowpass, fs, e.lpfFreq, q).magnitudeDb (f, fs);
    }
    for (int i = 0; i < 5; ++i)
        if (const auto& b = e.bands[(size_t) i]; b.on)
            db += Svf::Coeffs::make (eqBandType (i), fs, b.freq, b.q, b.gainDb).magnitudeDb (f, fs);
    return db;
}

void Equalizer::prepare (double sr)
{
    fs = sr;
    s[0].type = s[1].type = Svf::Type::highpass; s[7].type = s[8].type = Svf::Type::lowpass;
    for (int i = 0; i < 5; ++i) s[(size_t) i + 2].type = eqBandType (i);
    envK = coeff (fs, 6); reset();
}
void Equalizer::reset() noexcept { for (auto& x : s) { x.l.reset(); x.r.reset(); x.primed = false; } for (auto& d : det) { d.f.reset(); d.env = d.held = 0; } }
float Equalizer::share (float level, float threshold) noexcept
{
    const float t = std::clamp ((level - threshold) / 10.0f, 0.0f, 1.0f); return t * t * (3 - 2 * t);      // full effect 10 dB above
}

void Equalizer::glide (Section& x, bool on, float f, float g, float q, float k) noexcept
{
    if (! x.primed) { x.f = f; x.g = g; x.q = q; x.on = on ? 1.0f : 0.0f; }
    else
    {
        x.f *= std::pow (f / x.f, k); x.g += k * (g - x.g); x.q *= std::pow (q / x.q, k);
        if (std::abs (x.f - f) < 0.01f) x.f = f;
    }
    x.tOn = on ? 1.0f : 0.0f;
    x.target = Svf::Coeffs::make (x.type, fs, x.f, x.q, x.g);
    if (! x.primed) { x.c = x.target; x.primed = true; }
}

void Equalizer::update (const EqSettings& e, int n) noexcept
{
    const float k = (float) (1.0 - std::exp (-n / (fs * 0.015)));
    for (int i = 0; i < 2; ++i)
    {
        glide (s[(size_t) i], e.hpfOn, e.hpfFreq, 0, (float) cutQ[i], k);
        glide (s[(size_t) i + 7], e.lpfOn, e.lpfFreq, 0, (float) cutQ[i], k);
    }
    for (int i = 0; i < 5; ++i)
    {
        const auto& b = e.bands[(size_t) i]; auto& d = det[(size_t) i]; float gain = b.gainDb; const bool on = b.on && b.dynamic;
        if (on)
        {
            if (! d.on) { d.f.reset(); d.env = d.held = 0; }
            // Listens to what the band acts on: below a low shelf, above a high shelf, around a bell. 0 dB = full-scale sine.
            d.c = Svf::Coeffs::make (i == 0 ? Svf::Type::lowpass : i == 4 ? Svf::Type::highpass : Svf::Type::bell, fs, b.freq, i == 0 || i == 4 ? 0.7071 : b.q);
            if (i > 0 && i < 4) { d.c.m0 = d.c.m2 = 0; d.c.m1 = d.c.k; }         // band-pass, 0 dB at the centre
            d.held = std::max (d.env, d.held * (float) std::exp (-n / (fs * 0.110)));      // quick to act, 110 ms to let go
            gain *= share (10 * std::log10 (2 * d.held + 1e-12f), b.threshold);
        }
        d.on = on; anyDynamic = i == 0 ? on : anyDynamic || on;
        glide (s[(size_t) i + 2], b.on, b.freq, gain, b.q, k);
    }
}

void Equalizer::process (float& l, float& r) noexcept
{
    const float step = (float) (1.0 / (fs * 0.012));
    if (anyDynamic) for (auto& d : det) if (d.on) { const float v = (float) d.f.process (0.5f * (l + r), d.c), e = v * v; d.env += envK * (e - d.env); }
    for (auto& x : s)
    {
        if (x.on != x.tOn) x.on = x.tOn > x.on ? std::min (1.0f, x.on + step) : std::max (0.0f, x.on - step);
        else if (x.on == 0.0f) { x.l.reset(); x.r.reset(); continue; }
        // Slide coefficients per sample towards the block target: no zipper noise.
        if (x.c.a1 != x.target.a1 || x.c.m1 != x.target.m1 || x.c.m0 != x.target.m0 || x.c.m2 != x.target.m2)
        {
            const auto mv = [] (double& v, double t) { v += 0.06 * (t - v); if (std::abs (v - t) < 1e-9) v = t; };
            mv (x.c.a1, x.target.a1); mv (x.c.a2, x.target.a2); mv (x.c.a3, x.target.a3);
            mv (x.c.m0, x.target.m0); mv (x.c.m1, x.target.m1); mv (x.c.m2, x.target.m2);
        }
        l += x.on * ((float) x.l.process (l, x.c) - l);
        r += x.on * ((float) x.r.process (r, x.c) - r);
    }
}

//============================================================================== Compressor
float Compressor::curve (float lev, const CompressorSettings& s) noexcept
{
    const float over = lev - s.threshold, slope = 1.0f / s.ratio - 1.0f;
    if (2 * over <= -s.kneeDb) return 0;
    if (2 * over < s.kneeDb) { const float t = over + 0.5f * s.kneeDb; return slope * t * t / (2 * s.kneeDb); }
    return slope * over;
}
void Compressor::prepare (double sr) { fs = sr; rmsK = coeff (fs, 3.0); makeup.prepare (fs, 20); makeup.snap (0); reset(); }
void Compressor::reset() noexcept { gr = 0; rms = 0; }
void Compressor::update (const CompressorSettings& n) noexcept
{
    s = n; att = coeff (fs, s.attackMs); rel = coeff (fs, s.releaseMs); makeup.set (s.makeupDb);
}
void Compressor::process (float& l, float& r) noexcept
{
    // Level = short RMS (referenced so a sine reads its peak level), stereo-linked.
    const float e = std::max (l * l, r * r);
    rms += rmsK * (e - rms);
    const float want = curve (10.0f * std::log10 (2.0f * rms + 1e-12f), s);
    gr += (want < gr ? att : rel) * (want - gr);
    const float g = dbToGain (gr + makeup.next());
    l *= g; r *= g;
}

//============================================================================== De-esser
void DeEsser::prepare (double rate)
{
    fs = rate; envAtt = coeff (fs, 0.5); envRel = coeff (fs, 12); gAtt = coeff (fs, 1.0); gRel = coeff (fs, 45); reset();
}
void DeEsser::reset() noexcept { for (auto* f : { &hl, &hr, &sl, &sr }) f->reset(); hiEnv = loEnv = gr = 0; freq = s.freq; tune(); }
void DeEsser::tune() noexcept
{
    c = Svf::Coeffs::make (Svf::Type::highpass, fs, freq, 0.7071);
    shelfG = std::tan (kPi * std::min (0.8 * freq, 0.45 * fs) / fs);
}
void DeEsser::update (const DeEsserSettings& n) noexcept
{
    s = n;
    if (freq != s.freq) { freq += 0.1f * (s.freq - freq); if (std::abs (freq - s.freq) < 1) freq = s.freq; tune(); }
}
void DeEsser::process (float& l, float& r) noexcept
{
    const float a = (float) hl.process (l, c), b = (float) hr.process (r, c);
    const auto follow = [this] (float& env, float x) { env += (x > env ? envAtt : envRel) * (x - env); };
    follow (hiEnv, std::max (std::abs (a), std::abs (b)));
    follow (loEnv, std::max (std::abs (l - a), std::abs (r - b)));
    const float hi = gainToDb (hiEnv), over = hi - s.threshold;
    // Only treat it as sibilance when the band is prominent against the rest of the voice.
    const float prominence = std::clamp ((hi - gainToDb (loEnv) + 14.0f) / 10.0f, 0.0f, 1.0f);
    const float want = over > 0 ? -std::min (s.reductionDb, over * 2.0f * s.intensity) * prominence : 0.0f;
    gr += (want < gr ? gAtt : gRel) * (want - gr);
    // Dynamic high shelf: flat when idle, and in phase, so the reduction is what the meter says.
    const double A2 = dbToGain (0.5f * gr), A4 = std::sqrt (A2);
    Svf::Coeffs h; h.g = shelfG * A4; h.k = 1.4142;
    h.a1 = 1.0 / (1.0 + h.g * (h.g + h.k)); h.a2 = h.g * h.a1; h.a3 = h.g * h.a2;
    h.m0 = A2 * A2; h.m1 = h.k * (1 - A2) * A2; h.m2 = 1 - A2 * A2;
    l = (float) sl.process (l, h); r = (float) sr.process (r, h);
}

//============================================================================== Saturation
void Saturator::prepare (double fs)
{
    static constexpr double q[4] = { 0.5098, 0.6013, 0.9, 2.5629 };      // 8th-order Butterworth
    for (int i = 0; i < 4; ++i) lp[(size_t) i] = Svf::Coeffs::make (Svf::Type::lowpass, fs * 4, fs * 0.45, q[i]);
    dcR = std::exp (-2 * kPi * 8.0 / fs);
    for (auto* x : { &drive, &bias, &level }) x->prepare (fs, 20);
    drive.snap (1); bias.snap (0); level.snap (1);
    reset();
}
void Saturator::reset() noexcept { cl = {}; cr = {}; }
void Saturator::update (const SaturatorSettings& s) noexcept
{
    drive.set (dbToGain (24.0f * s.drive)); bias.set (0.6f * s.harmonics); level.set (dbToGain (s.levelDb));
}
float Saturator::shape (Channel& c, float x, double g, double b) noexcept
{
    // tanh with a bias: the bias adds even harmonics. Normalised so that a signal around
    // -12 dBFS keeps roughly its loudness whatever the drive.
    const double tb = std::tanh (b), ref = 0.25;
    const double norm = ref / (0.5 * (std::tanh (g * ref + b) - std::tanh (-g * ref + b)));
    double out = 0;
    for (int k = 0; k < 4; ++k)
    {
        double v = k == 0 ? 4.0 * x : 0.0;
        for (int i = 0; i < 4; ++i) v = c.up[(size_t) i].process (v, lp[(size_t) i]);
        v = (std::tanh (g * v + b) - tb) * norm;
        for (int i = 0; i < 4; ++i) v = c.down[(size_t) i].process (v, lp[(size_t) i]);
        if (k == 0) out = v;
    }
    const double y = out - c.dcX + dcR * c.dcY; c.dcX = out; c.dcY = y;
    return (float) y;
}
void Saturator::process (float& l, float& r) noexcept
{
    const double g = drive.next(), b = bias.next(); const float o = level.next();
    const bool mono = l == r && std::memcmp (&cl, &cr, sizeof (cl)) == 0;
    l = o * shape (cl, l, g, b);
    if (mono) { cr = cl; r = l; } else r = o * shape (cr, r, g, b);
}

//============================================================================== Fun
void FunBox::prepare (double sr)
{
    fs = sr; for (auto* h : { &hl, &hr }) h->prepare ((int) (fs * 0.5)); wake.prepare (fs); fadeLen = (int) (fs * 0.006);
    kBright = (float) (1 - std::exp (-2 * kPi * 5000 / fs)); kDull = (float) (1 - std::exp (-2 * kPi * 500 / fs)); kRumble = (float) (1 - std::exp (-2 * kPi * 120 / fs));
    for (auto* x : { &tone, &crush, &noise, &chop }) { x->prepare (fs, 30); x->snap (0); } gate.prepare (fs, 3); reset();
}
void FunBox::reset() noexcept
{
    hl.clear(); hr.clear(); wake.restart(); pos = 0; seed = 0x5eed1234u; ratio = 1; lag = oldLag = minLag = maxLag = fs * 0.012; fade = 0;
    held = 1; hx = hy = 0; hum = turn = 0; bright = dull = rumble = 0; segment = 0; lost = stutter = false; gate.snap (1);
}
void FunBox::update (const FunSettings& s) noexcept
{
    ratio = std::exp2 (s.tone / 12.0); tone.set (std::abs (s.tone) > 0.05f ? 1.0f : 0.0f);
    minLag = SincTable::half + 4 + fadeLen * std::max (0.0, ratio - 1); maxLag = minLag + fs * 0.020;
    crush.set (std::min (1.0f, s.crush * 10)); step = std::min (1.0, 22000 * std::pow (0.16, (double) s.crush) / fs); scale = std::exp2 (12.0 - 8.0 * s.crush);
    noise.set (0.35f * s.noise * s.noise); chop.set (s.chop); turnInc = s.chopHz / fs; dropChance = s.drop;
}
/** The jump of 5..18 ms whose waveform continues best what is sounding now. */
double FunBox::splice (double from, bool older) const noexcept
{
    const int dec = std::max (1, (int) (fs / 12000)), len = (int) (fs * 0.008) / dec, lo = (int) (fs * 0.005), hi = (int) (fs * 0.018); const auto a = (int64_t) from;
    const auto score = [&] (int jump) { const int64_t b = older ? a - jump : a + jump; float c = 0, e = 1e-6f; for (int i = 0; i < len; ++i) { const float q = hl[b - i * dec]; c += hl[a - i * dec] * q; e += q * q; } return c / std::sqrt (e); };
    int best = lo; float top = -1e9f; for (int j = lo; j <= hi; j += dec) if (const float v = score (j); v > top) { top = v; best = j; }
    const int mid = best; for (int j = std::max (lo, mid - dec + 1); j < mid + dec; ++j) if (const float v = score (j); v > top) { top = v; best = j; }
    return best;
}
void FunBox::process (float& l, float& r) noexcept
{
    const float w = wake.next(); hl.write (pos, l * w); hr.write (pos, r * w);

    if (const float t = tone.next(); t > 0)             // resampled voice: size of the throat changes too
    {
        lag += 1 - ratio; oldLag += 1 - ratio;
        if (fade == 0 && (ratio > 1 ? lag < minLag : lag > maxLag)) { const double j = splice ((double) pos - lag, ratio > 1); oldLag = lag; lag += ratio > 1 ? j : -j; fade = fadeLen; }
        lag = std::clamp (lag, SincTable::half + 2.0, fs * 0.2); oldLag = std::clamp (oldLag, SincTable::half + 2.0, fs * 0.2);
        float a = sinc.read (hl, (double) pos - lag), b = sinc.read (hr, (double) pos - lag);
        if (fade > 0) { const float k = (float) fade-- / (float) fadeLen, q = k * k * (3 - 2 * k); a += q * (sinc.read (hl, (double) pos - oldLag) - a); b += q * (sinc.read (hr, (double) pos - oldLag) - b); }
        l += t * (a - l); r += t * (b - r);
    }
    if (--segment <= 0)                                 // the network decides every 40..160 ms
    {
        segment = (int) (fs * (0.10 + 0.06 * white())); lost = 0.5f + 0.5f * white() < 0.6f * dropChance; stutter = lost && white() > 0;
        loop = (int) (fs * 0.045); loopFrom = pos - loop; into = 0; gate.set (lost && ! stutter ? 0.0f : 1.0f);
    }
    if (stutter) { l = hl[loopFrom + into]; r = hr[loopFrom + into]; if (++into >= loop) into = 0; }
    const float open = gate.next(); l *= open; r *= open;

    if (const float g = noise.next(); g > 0)
    {
        const float x = white(); bright += kBright * (x - bright); dull += kDull * (bright - dull); rumble += kRumble * (x - rumble);
        hum += 50 / fs; if (hum >= 1) hum -= 1; const float s = (float) std::sin (2 * kPi * hum), buzz = s * s * s * s * s;
        const float add = g * (0.8f * (bright - dull) + 1.6f * rumble + 0.12f * buzz); l += add; r += add;
    }
    if (const float c = crush.next(); c > 0)
    {
        held += step; if (held >= 1) { held -= 1; const float k = (float) scale; hx = std::round (l * k) / k; hy = std::round (r * k) / k; }
        l += c * (hx - l); r += c * (hy - r);
    }
    turn += turnInc; if (turn >= 1) turn -= 1;
    if (const float d = chop.next(); d > 0) { const float e = (float) (0.5 - 0.5 * std::cos (2 * kPi * turn)), g = (1 - d * e * std::sqrt (e)) * (1 + 0.4f * d); l *= g; r *= g; }
    ++pos;
}

//============================================================================== Doubler
void Doubler::prepare (double sr)
{
    fs = sr; line.prepare ((int) (fs * 0.05) + 64); hpC = Svf::Coeffs::make (Svf::Type::highpass, fs, 160, 0.7071);
    for (auto* x : { &level, &width, &depth }) { x->prepare (fs, 40); x->snap (0); } wake.prepare (fs); reset();
}
void Doubler::reset() noexcept { wake.restart(); line.clear(); hp.reset(); pos = 0; phA = 0; phB = 0.25; }
void Doubler::update (const DoublerSettings& s) noexcept { level.set (s.level * 0.9f); width.set (s.width); depth.set (s.detune * 0.0030f); }
void Doubler::process (float& l, float& r) noexcept
{
    // Lows stay out of the copies, so the voice keeps a solid centre and folds to mono safely.
    line.write (pos, (float) hp.process (0.5f * (l + r) * wake.next(), hpC));
    phA += 0.31 / fs; phB += 0.43 / fs; if (phA >= 1) phA -= 1; if (phB >= 1) phB -= 1;
    const double d = depth.next();                      // slow sine on the delay = a few cents of detune
    const float a = sinc.read (line, (double) pos - fs * (0.0130 + d * (1 + std::sin (2 * kPi * phA))));
    const float b = sinc.read (line, (double) pos - fs * (0.0190 + d * (1 + std::sin (2 * kPi * phB))));
    ++pos; const float g = level.next(), w = 0.5f * width.next(), n = 0.5f + w, m = 0.5f - w;
    l += g * (n * a + m * b); r += g * (n * b + m * a);
}

//============================================================================== Delay
void StereoDelay::prepare (double sr)
{
    fs = sr; for (auto* h : { &bl, &br }) h->prepare ((int) (fs * maxSeconds) + 64);
    fb.prepare (fs, 30); mix.prepare (fs, 30); fadeInc = (float) (1.0 / (fs * 0.04)); damp = (float) (1.0 - std::exp (-2 * kPi * 6500 / fs));
    fb.snap (0); mix.snap (0); wake.prepare (fs); wanted = 0; reset();
}
void StereoDelay::reset() noexcept { wake.restart(); origin = pos; dl = dr = 0; cur = next = wanted; fade = 1; }   // O(1): old content is ignored, not cleared
void StereoDelay::update (const DelaySettings& s) noexcept
{
    wanted = std::clamp (std::floor (s.timeMs * 0.001 * fs), 1.0, std::floor (fs * maxSeconds));
    if (cur == 0) cur = next = wanted;
    fb.set (std::clamp (s.feedback, 0.0f, 0.95f)); mix.set (s.mix);
}
void StereoDelay::process (float& l, float& r) noexcept
{
    // Time changes crossfade between two taps instead of bending pitch.
    if (fade >= 1.0f && wanted != next) { cur = next; next = wanted; fade = 0; }
    const auto tap = [this] (const History& h, double d) { const int64_t i = pos - (int64_t) d; return i >= origin ? h[i] : 0.0f; };
    float a = tap (bl, next), b = tap (br, next);
    if (fade < 1.0f)
    {
        fade = std::min (1.0f, fade + fadeInc);
        a = fade * a + (1 - fade) * tap (bl, cur); b = fade * b + (1 - fade) * tap (br, cur);
    }
    const float f = fb.next(), m = mix.next();
    dl += damp * (a - dl); dr += damp * (b - dr);
    const float w = wake.next(); bl.write (pos, w * l + f * dl); br.write (pos, w * r + f * dr); ++pos;
    l += m * (a - l); r += m * (b - r);
}

//============================================================================== Reverb
void Reverb::prepare (double sr)
{
    fs = sr;
    pre.prepare ((int) (fs * 0.21) + 8);
    static constexpr double apMs[4] = { 4.77, 3.59, 12.73, 9.31 };   // input diffuser lengths after J. Dattorro, "Effect Design, Part 1", JAES 1997
    for (int i = 0; i < 4; ++i) { apLen[(size_t) i] = (int) (apMs[i] * 0.001 * fs); ap[(size_t) i].prepare (apLen[(size_t) i] + 4); }
    for (auto& h : line) h.prepare ((int) (fs * 0.16) + 16);
    glide = coeff (fs, 120); lowK = (float) (1 - std::exp (-2 * kPi * 140 / fs)); lfoInc = (float) (2 * kPi * 0.6 / fs);
    mix.prepare (fs, 30); mix.snap (0); wake.prepare (fs); reset();
}
void Reverb::reset() noexcept
{
    wake.restart(); pre.clear(); for (auto& h : ap) h.clear(); for (auto& h : line) h.clear();
    state.fill (0); vel.fill (0); pos = 0; low = lfo = 0; primed = false;
}
void Reverb::update (const ReverbSettings& s) noexcept
{
    static constexpr double ms[8] = { 29.7, 34.1, 39.3, 43.7, 50.3, 57.1, 63.7, 71.9 };
    const double scale = 0.35 + 1.55 * s.size;
    for (size_t i = 0; i < 8; ++i)
    {
        lenTarget[i] = (float) (ms[i] * scale * 0.001 * fs);
        gainTarget[i] = (float) std::pow (10.0, -3.0 * (ms[i] * scale * 0.001) / std::max (0.05f, s.decay));
    }
    preTarget = (float) (s.preDelayMs * 0.001 * fs);
    damp = (float) (1.0 - std::exp (-2 * kPi * (14000.0 * std::pow (0.1, (double) s.damping)) / fs));
    mix.set (s.mix);
    if (! primed) { len = lenTarget; gain = gainTarget; preLen = preTarget; primed = true; }
}
void Reverb::process (float& l, float& r) noexcept
{
    const auto lerp = [] (const History& h, int64_t p, float d)
    { const auto i = (int64_t) d; const float f = d - (float) i; return h[p - i] + f * (h[p - i - 1] - h[p - i]); };

    float in = 0.5f * (l + r) * wake.next();
    low += lowK * (in - low); in -= low;                    // keep rumble out of the tail
    pre.write (pos, in);
    // Lengths move with bounded, smoothed speed: gentle, never a pitch dive or a click.
    const auto slide = [this] (float& x0, float& v, float target)
    { v += 0.002f * (std::clamp (glide * (target - x0), -0.12f, 0.12f) - v); x0 += v; };
    slide (preLen, vel[8], preTarget);
    float x = lerp (pre, pos, std::max (0.0f, preLen));
    for (size_t i = 0; i < 4; ++i)
    {
        const float d = ap[i][pos - apLen[i]], v = x - 0.62f * d;
        ap[i].write (pos, v); x = d + 0.62f * v;
    }
    lfo += lfoInc; if (lfo > (float) (2 * kPi)) lfo -= (float) (2 * kPi);
    // Every line drifts at a phase of its own, so no resonance stays in one place and rings.
    static constexpr float h = 0.70710678f, px[8] = { 1, -h, 0, h, -1, h, 0, -h }, py[8] = { 0, h, -1, h, 0, -h, 1, -h };
    const float depth = (float) (fs * 0.00025), s = depth * std::sin (lfo), c = depth * std::cos (lfo);
    std::array<float, 8> o; float sum = 0;
    for (size_t i = 0; i < 8; ++i)
    {
        slide (len[i], vel[i], lenTarget[i]);
        const float v = lerp (line[i], pos - 1, len[i] + px[i] * s + py[i] * c + depth + 6.0f);
        state[i] += damp * (v - state[i]);
        gain[i] += glide * (gainTarget[i] - gain[i]);
        o[i] = state[i] * gain[i]; sum += o[i];
    }
    sum *= 0.25f;                                           // Householder feedback matrix
    for (size_t i = 0; i < 8; ++i) line[i].write (pos, x * ((i & 2) != 0 ? -0.5f : 0.5f) + o[i] - sum);
    ++pos;
    const float wl = 0.6f * (o[0] - o[2] + o[4] - o[6]), wr = 0.6f * (o[1] - o[3] + o[5] - o[7]);
    const float m = mix.next();
    l += m * (wl - l); r += m * (wr - r);
}

//============================================================================== Limiter
void Limiter::prepare (double fs)
{
    look = (int) std::lround (fs * 0.0015);
    bl.prepare (look + 4); br.prepare (look + 4);
    box.assign ((size_t) look, 1.0f); dq.assign ((size_t) look + 4, { 0, 1.0f }); rel = coeff (fs, 70); reset();
}
void Limiter::reset() noexcept
{
    bl.clear(); br.clear(); std::fill (box.begin(), box.end(), 1.0f); boxSum = look; pos = 0; qh = qt = 0; held = lastGain = 1;
}
void Limiter::process (float& l, float& r, float amount) noexcept
{
    const float pk = std::max (std::abs (l), std::abs (r));
    const float need = 1.0f + amount * ((pk > ceiling ? ceiling / pk : 1.0f) - 1.0f);
    // Sliding minimum over the look-ahead, instant hold / smooth release, then a box average.
    const size_t cap = dq.size();
    while (qh != qt && dq[(qt + cap - 1) % cap].g >= need) qt = (qt + cap - 1) % cap;
    dq[qt] = { pos, need }; qt = (qt + 1) % cap;
    while (dq[qh].i <= pos - look - 1) qh = (qh + 1) % cap;
    const float mn = dq[qh].g;
    held = mn < held ? mn : held + rel * (mn - held);
    auto& slot = box[(size_t) (pos % look)];
    boxSum += (double) held - slot; slot = held;
    if (pos % look == 0) { boxSum = 0; for (float v : box) boxSum += v; }   // no drift
    const float g = lastGain = (float) std::min (1.0, boxSum / look);
    bl.write (pos, l); br.write (pos, r);
    l = bl[pos - look] * g; r = br[pos - look] * g;
    if (amount >= 1.0f) { l = std::clamp (l, -ceiling, ceiling); r = std::clamp (r, -ceiling, ceiling); }
    ++pos;
}
} // namespace vf
