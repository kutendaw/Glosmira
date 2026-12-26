// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "VocalEngine.h"

namespace vf
{
int VocalEngine::latencyFor (int m) const noexcept
{
    if (m == 2) return limiter.latency();
    return (int) std::lround (fs * (m == 1 ? lowLatencyMs : highQualityMs) * 0.001) + limiter.latency();
}

void VocalEngine::prepare (double sampleRate)
{
    fs = sampleRate; scopeStep = std::max (1, (int) std::lround (fs / 48000)); scopeCount = 0; scopeSum = 0; telemetry.scopeRate = (float) (fs / scopeStep);
    detector.prepare (fs); corrector.prepare (detector.frameSeconds());
    shifter.prepare (fs, (int) std::lround (fs * highQualityMs * 0.001)); harmony.prepare (fs, detector.frameSeconds(), shifter.latency());
    fun.prepare (fs); eq.prepare (fs); deesser.prepare (fs); comp.prepare (fs); sat.prepare (fs); doubler.prepare (fs);
    delay.prepare (fs); reverb.prepare (fs); limiter.prepare (fs);
    for (auto* s : { &pitchSw, &funSw, &eqSw, &deessSw, &compSw, &satSw, &dblSw, &delaySw, &revSw, &limSw }) s->prepare (fs);
    for (auto* r : { &inGain, &outGain, &wet, &bypass }) r->prepare (fs, 20); swap.prepare (fs, 8); dryLate.prepare (fs, 12);
    rawL.prepare (latencyFor (0) + 64); rawR.prepare (latencyFor (0) + 64);
    reset();
}

void VocalEngine::reset() noexcept
{
    detector.reset(); corrector.reset(); shifter.reset(); harmony.reset(); detecting = false;
    fun.reset(); eq.reset(); deesser.reset(); comp.reset(); sat.reset(); doubler.reset(); delay.reset(); reverb.reset(); limiter.reset();
    rawL.clear(); rawR.clear(); pos = 0; primed = false;
}

void VocalEngine::process (float* l, float* r, int n, const ParamValues& p, double bpm) noexcept
{
    const ScopedFlushDenormals noDenormals;
    for (int i = 0; i < n; i += subBlock) processSub (l + i, r + i, std::min (subBlock, n - i), p, bpm);
}

void VocalEngine::runPitch (float* l, float* r, int n, const ParamValues& p) noexcept
{
    const bool on = p.on (P::pitchOn) && mode != 2;
    pitchSw.set (on);
    CorrectionSettings cs;
    cs.amount = p.get (P::pitchAmount) * 0.01f; cs.speed = p.get (P::pitchSpeed) * 0.01f;
    cs.humanize = p.get (P::pitchHumanize) * 0.01f; cs.vibrato = p.get (P::pitchVibrato) * 0.01f;
    cs.transition = p.get (P::pitchTransition) * 0.01f;
    cs.key = p.choice (P::pitchKey); cs.scale = (Scale) p.choice (P::pitchScale);

    // Size of the voice needs the shifter's look-ahead, so it rests in the mode without correction. Backing
    // voices do not: they may come in a little late while the lead stays immediate.
    const float timbre = mode == 2 ? 0.0f : p.get (P::formant) * 0.01f * formantRange; shifter.setFormant (timbre);
    harmony.update ({ p.on (P::harmOn), { p.choice (P::harm1), p.choice (P::harm2) }, { p.get (P::harm1Level) * 0.01f, p.get (P::harm2Level) * 0.01f }, p.get (P::harmWidth) * 0.01f, p.get (P::harmHuman) * 0.01f });

    const bool backing = harmony.active(), idle = pitchSw.idle() && ! backing && timbre == 0.0f;
    if (! idle && ! detecting) { detector.reset(); corrector.reset(); } detecting = ! idle;
    if (idle) shifter.pushControl ({ -1e18, 0, 0, false });
    for (int i = 0; i < n; ++i)
    {
        const float fade = pitchSw.next(), in = 0.5f * (l[i] + r[i]);
        if (! idle && detector.push (in))
        {
            const auto& f = detector.frame();
            const float midi = f.voiced ? 69.0f + 12.0f * std::log2 (f.f0 / 440.0f) : -1.0f;
            const float shift = corrector.process (f.voiced, midi, cs);
            // Detector and shifter count samples from different origins.
            shifter.pushControl ({ shifter.time() - (detector.time() - f.centre), f.period, shift * fade, f.voiced });
            if (backing) harmony.pushFrame (f, detector.time() - f.centre, midi, corrector.targetNote(), shift * fade, timbre, cs.key, cs.scale);
            for (int v = 0; v < Harmony::voices; ++v) { const float s = harmony.shiftOf (v); telemetry.harmony[(size_t) v].store (f.voiced && s != 0 ? midi + s : 0.0f, std::memory_order_relaxed); }
            telemetry.sungNote.store (midi, std::memory_order_relaxed);
            telemetry.targetNote.store (f.voiced ? corrector.targetNote() : -1.0f, std::memory_order_relaxed);
            telemetry.shift.store (f.voiced ? shift * fade : 0.0f, std::memory_order_relaxed);
        }
        if (mode != 2) shifter.process (l[i], r[i]);
        if (backing) harmony.process (in, l[i], r[i]);
    }
    if (idle) { telemetry.sungNote.store (-1, std::memory_order_relaxed); telemetry.targetNote.store (-1, std::memory_order_relaxed); telemetry.shift.store (0, std::memory_order_relaxed); for (auto& h : telemetry.harmony) h.store (0, std::memory_order_relaxed); }
}

template <typename M>
void VocalEngine::runModule (M& m, ModuleSwitch& sw, float* l, float* r, int n) noexcept
{
    if (sw.idle()) return;
    for (int i = 0; i < n; ++i)
    {
        const float dl = l[i], dr = r[i], w = sw.next();
        m.process (l[i], r[i]);
        if (w < 1.0f) { l[i] = dl + w * (l[i] - dl); r[i] = dr + w * (r[i] - dr); }
    }
}

static float delayMs (const ParamValues& p, double bpm) noexcept
{
    if (! p.on (P::delaySync) || bpm < 20 || bpm > 999) return p.get (P::delayTime);
    static constexpr double beats[] = { 4, 2, 4.0 / 3, 1.5, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.25 };
    return (float) std::min (60000.0 / bpm * beats[std::clamp (p.choice (P::delayDivision), 0, 9)], StereoDelay::maxSeconds * 1000);
}

void VocalEngine::processSub (float* l, float* r, int n, const ParamValues& p, double bpm) noexcept
{
    const int wantedMode = p.choice (P::latencyMode);
    if (primed && wantedMode != mode) swap.set (0);
    if (! primed || (wantedMode != mode && swap.value() == 0))
    {
        if (primed) swapHold = latencyFor (wantedMode) - limiter.latency() + 1; else { swap.snap (1); swapHold = 0; }
        mode = wantedMode;
        shifter.setLatency (latencyFor (mode) - limiter.latency()); harmony.setLatency (latencyFor (mode == 2 ? 1 : mode) - limiter.latency());
    }

    // --- parameter snapshot -------------------------------------------------------------
    const auto pct = [&p] (P id) { return p.get (id) * 0.01f; };
    inGain.set (dbToGain (p.get (P::inputGain))); outGain.set (dbToGain (p.get (P::outputGain)));
    wet.set (pct (P::dryWet)); bypass.set (p.on (P::bypass) ? 1.0f : 0.0f);
    if (! primed)
    {
        for (auto* x : { &inGain, &outGain, &wet, &bypass }) x->snap (x->target());
        pitchSw.snap (p.on (P::pitchOn) && mode != 2); funSw.snap (p.on (P::funOn)); eqSw.snap (p.on (P::eqOn)); deessSw.snap (p.on (P::deessOn));
        compSw.snap (p.on (P::compOn)); satSw.snap (p.on (P::satOn)); dblSw.snap (p.on (P::doublerOn)); delaySw.snap (p.on (P::delayOn));
        revSw.snap (p.on (P::reverbOn)); limSw.snap (p.on (P::limiterOn)); dryLate.snap (p.on (P::satOn) ? 1.0f : 0.0f);
    }
    dryLate.set (p.on (P::satOn) ? 1.0f : 0.0f);
    EqSettings es { p.on (P::hpfOn), p.on (P::lpfOn), p.get (P::hpfFreq), p.get (P::lpfFreq), {} };
    for (int b = 0; b < 5; ++b)
    {
        const int base = (int) P::b1On + 4 * b;
        es.bands[(size_t) b] = { p.on ((P) base), p.get ((P) (base + 1)), p.get ((P) (base + 2)), p.get ((P) (base + 3)), p.on ((P) ((int) P::b1Auto + 2 * b)), p.get ((P) ((int) P::b1Thr + 2 * b)) };
    }
    fun.update ({ p.get (P::funTone), pct (P::funCrush), pct (P::funNoise), pct (P::funChop), p.get (P::funChopRate), pct (P::funDrop) });
    deesser.update ({ p.get (P::deessFreq), p.get (P::deessThreshold), p.get (P::deessReduction), pct (P::deessIntensity) });
    comp.update ({ p.get (P::compThreshold), p.get (P::compRatio), p.get (P::compAttack), p.get (P::compRelease), p.get (P::compKnee), p.get (P::compMakeup) });
    sat.update ({ pct (P::satDrive), pct (P::satHarmonics), p.get (P::satLevel) });
    doubler.update ({ pct (P::doublerLevel), pct (P::doublerWidth), pct (P::doublerDetune) });
    delay.update ({ delayMs (p, bpm), pct (P::delayFeedback), pct (P::delayMix) });
    reverb.update ({ pct (P::reverbSize), p.get (P::reverbDecay), p.get (P::reverbPreDelay), pct (P::reverbDamping), pct (P::reverbMix) });
    limiter.update (p.get (P::limiterCeiling));
    if (funSw.set (p.on (P::funOn))) fun.reset();
    if (eqSw.set (p.on (P::eqOn))) eq.reset();
    if (! eqSw.idle()) eq.update (es, n);
    if (deessSw.set (p.on (P::deessOn))) deesser.reset();
    if (compSw.set (p.on (P::compOn))) comp.reset();
    if (satSw.set (p.on (P::satOn))) sat.reset();
    if (dblSw.set (p.on (P::doublerOn))) doubler.reset();
    limSw.set (p.on (P::limiterOn));
    if (delaySw.set (p.on (P::delayOn))) delay.reset();
    if (revSw.set (p.on (P::reverbOn))) reverb.reset();
    primed = true;

    // --- input ---------------------------------------------------------------------------
    const int64_t start = pos; const int total = latencySamples(), pitchLat = shifter.latency();
    float peak = 0;
    for (int i = 0; i < n; ++i)
    {
        if (! std::isfinite (l[i]) || std::abs (l[i]) > 1e6f) l[i] = 0;
        if (! std::isfinite (r[i]) || std::abs (r[i]) > 1e6f) r[i] = 0;
        rawL.write (pos, l[i]); rawR.write (pos, r[i]); ++pos;
        const float g = inGain.next(); l[i] *= g; r[i] *= g;
        peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
    }
    if (peak >= 0.999f) telemetry.inClip.store (true, std::memory_order_relaxed);
    const auto raise = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    raise (telemetry.inPeak, peak);

    std::array<float, subBlock> sw;
    for (int i = 0; i < n; ++i) { if (swapHold > 0 && --swapHold == 0 && wantedMode == mode) swap.set (1); const float s = swap.next(); sw[(size_t) i] = s * s * (3 - 2 * s); }
    if (swapHold == 0 && wantedMode == mode) swap.set (1);

    // --- module chain --------------------------------------------------------------------
    for (auto m : order) switch (m)
    {
        case Module::pitch:      runPitch (l, r, n, p); for (int i = 0; i < n; ++i) { l[i] *= sw[(size_t) i]; r[i] *= sw[(size_t) i]; } break;
        case Module::fun:        runModule (fun, funSw, l, r, n); break;
        case Module::eq:
        {
            runModule (eq, eqSw, l, r, n);
            for (int b = 0; b < 5; ++b) telemetry.eqGain[(size_t) b].store (eqSw.idle() ? 0.0f : eq.bandGain (b), std::memory_order_relaxed);
            auto w = telemetry.scopePos.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i)
            {
                scopeSum += 0.5f * (l[i] + r[i]); if (++scopeCount < scopeStep) continue;
                telemetry.scope[w++ % Telemetry::scopeSize].store (scopeSum / (float) scopeStep, std::memory_order_relaxed); scopeSum = 0; scopeCount = 0;
            }
            telemetry.scopePos.store (w, std::memory_order_release); break;
        }
        case Module::deesser:    runModule (deesser, deessSw, l, r, n); break;
        case Module::compressor: runModule (comp, compSw, l, r, n); break;
        case Module::saturation: runModule (sat, satSw, l, r, n); break;
        case Module::doubler:    runModule (doubler, dblSw, l, r, n); break;
        case Module::delay:      runModule (delay, delaySw, l, r, n); break;
        case Module::reverb:     runModule (reverb, revSw, l, r, n); break;
    }

    // --- output --------------------------------------------------------------------------
    float pl = 0, pr = 0; bool broken = false;
    for (int i = 0; i < n; ++i)
    {
        const int64_t t = start + i;
        const float w = wet.next(), g = outGain.next(), in = inGain.value(), b = bypass.next();
        if (w < 1.0f)
        {
            // The oversampling filters of the saturation hold the voice back by about 3.5 samples; without this the two would comb.
            const float late = dryLate.next(), g0 = (1 - w) * in * sw[(size_t) i]; const int64_t d = t - pitchLat;
            l[i] = w * l[i] + g0 * (rawL[d] + late * (rawL[d - 4] - rawL[d]));
            r[i] = w * r[i] + g0 * (rawR[d] + late * (rawR[d - 4] - rawR[d]));
        }
        else dryLate.next();
        l[i] *= g; r[i] *= g;
        if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) { l[i] = r[i] = 0; broken = true; }
        limiter.process (l[i], r[i], limSw.next());
        if (b > 0) { l[i] += b * (sw[(size_t) i] * rawL[t - total] - l[i]); r[i] += b * (sw[(size_t) i] * rawR[t - total] - r[i]); }
        pl = std::max (pl, std::abs (l[i])); pr = std::max (pr, std::abs (r[i]));
    }
    if (broken) reset();
    raise (telemetry.outPeakL, pl); raise (telemetry.outPeakR, pr);
    if (std::max (pl, pr) > 1.0f) telemetry.outClip.store (true, std::memory_order_relaxed);
    telemetry.compGr.store (compSw.idle() ? 0.0f : comp.reductionDb(), std::memory_order_relaxed);
    telemetry.deessGr.store (deessSw.idle() ? 0.0f : deesser.reductionDb(), std::memory_order_relaxed);
    telemetry.limitGr.store (limSw.idle() ? 0.0f : limiter.reductionDb(), std::memory_order_relaxed);
}
} // namespace vf
