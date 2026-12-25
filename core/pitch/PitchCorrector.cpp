// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "PitchCorrector.h"

namespace vf
{
bool isNoteAllowed (int n, int key, Scale scale) noexcept
{
    static constexpr int masks[] = { 0b101010110101 /*major*/, 0b010110101101 /*natural minor*/, 0xFFF };
    const int pc = (((n - key) % 12) + 12) % 12;
    return ((masks[(int) scale] >> pc) & 1) != 0;
}

float nearestAllowedNote (float midi, int key, Scale scale) noexcept
{
    const int base = (int) std::floor (midi);
    float best = midi, dist = 100;
    for (int n = base - 2; n <= base + 3; ++n)
        if (isNoteAllowed (n, key, scale) && std::abs ((float) n - midi) < dist) { dist = std::abs ((float) n - midi); best = (float) n; }
    return best;
}

void PitchCorrector::prepare (double frameSeconds)
{
    dt = frameSeconds;
    maxWindow = std::min (histSize - 1, (int) (0.19 / dt));   // about one slow vibrato cycle
    reset();
}

void PitchCorrector::reset() noexcept
{
    head = filled = dwell = age = voicedRun = 0; unvoiced = 1 << 20;
    note = previous = -1; centre = shift = lag1 = 0; transitionLeft = 0;
}

float PitchCorrector::meanOfLast (int n) const noexcept
{
    n = std::clamp (n, 1, histSize - 1);
    float s = 0;
    for (int i = 0; i < n; ++i) s += hist[(size_t) ((head - 1 - i + histSize) % histSize)];
    return s / (float) n;
}

void PitchCorrector::startNote (float newNote, int framesBack) noexcept
{
    note = newNote; filled = std::max (1, framesBack); age = framesBack; dwell = 0;
}

float PitchCorrector::process (bool voiced, float midi, const CorrectionSettings& settings) noexcept
{
    CorrectionSettings s = settings;
    const float hard = std::clamp (s.amount - 1.0f, 0.0f, 1.0f);
    s.amount = std::min (s.amount, 1.0f);
    s.humanize *= 1 - hard; s.vibrato *= 1 - hard; s.transition *= 1 - hard;
    const auto toFrames = [this] (double sec) { return (int) (sec / dt); };
    if (! voiced)
    {
        voicedRun = 0;
        if (unvoiced < (1 << 20)) ++unvoiced;
        if (unvoiced > toFrames (0.15)) note = -1;
        return shift;                       // held: only unvoiced material is playing
    }
    if (unvoiced > 0)
    {
        // New voiced segment. After a real gap start from "no correction"; after a short
        // consonant continue from where we were.
        previous = unvoiced > toFrames (0.15) ? -1.0f : note;
        if (previous < 0) shift = lag1 = 0;
        note = -1;                          // a consonant often starts a new note: choose afresh
        filled = 0; dwell = 0; unvoiced = 0; age = 0;
    }
    hist[(size_t) head] = midi; head = (head + 1) % histSize;
    ++filled; ++age; ++voicedRun;

    if (s.key != lastKey || s.scale != lastScale)
    {
        lastKey = s.key; lastScale = s.scale;
        if (note >= 0) startNote (nearestAllowedNote (meanOfLast (std::min (filled, maxWindow)), s.key, s.scale), filled);
    }

    if (note < 0)
    {
        if (voicedRun < toFrames (0.024)) return shift;     // let the onset settle first
        const int n = toFrames (0.012);
        const float now = meanOfLast (n); float pick = nearestAllowedNote (now, s.key, s.scale);
        // ... but do not flip between neighbours when the pitch sits near the boundary.
        if (previous >= 0 && isNoteAllowed ((int) previous, s.key, s.scale)
            && std::abs (now - previous) < 0.5f * std::abs (pick - previous) + 0.12f) pick = previous;
        startNote (pick, n);
    }
    else
    {
        // Leave the current note only when the singer has really moved: past the boundary plus
        // hysteresis, for longer than a vibrato crest would last. Big leaps confirm quickly.
        const float cand = nearestAllowedNote (midi, s.key, s.scale);
        const float beyond = std::abs (midi - note) - 0.5f * std::abs (cand - note);
        if (cand != note && beyond > 0.12f)
        {
            ++dwell;
            const float dist = std::abs (midi - note);
            const double need = (dist > 2.5f ? 0.024 : dist > 1.6f ? 0.045 : 0.072) * (1.0 - 0.6 * hard);
            if (dwell >= toFrames (need))
            {
                const int n = std::min (dwell, toFrames (0.01));
                startNote (nearestAllowedNote (meanOfLast (n), s.key, s.scale), n);
                transitionLeft = 0.25f * s.transition;
            }
        }
        else dwell = 0;
    }

    // While a move is unconfirmed the centre is frozen, so the glide passes through as sung.
    if (dwell == 0 || filled < 4) centre = meanOfLast (std::min (filled, maxWindow));

    const float error = note - centre;
    const float tolerance = 0.18f * s.humanize;             // semitones left mostly alone
    const float soft = std::abs (error) / (std::abs (error) + tolerance + 1e-6f);
    const float wobble = dwell == 0 ? midi - centre : std::clamp (midi - centre, -0.7f - 0.8f * hard, 0.7f + 0.8f * hard); // vibrato + jitter around the centre
    const float settle = std::max (hard, std::min (1.0f, (float) (age * dt / 0.12)));
    const float target = s.amount * (error * soft - (1.0f - s.vibrato) * std::clamp (wobble, -1.5f, 1.5f) * settle);

    // Speed 0..1 -> 350..6 ms. Transitions and long, humanised notes are slower.
    double tau = 0.350 * std::pow (0.006 / 0.350, (double) s.speed);
    tau *= std::pow (0.002 / tau, (double) hard);           // glides to 2 ms at full strength
    tau *= 1.0 + 1.5 * s.humanize * std::min (1.0, age * dt / 0.6);
    if (transitionLeft > 0) { tau += 0.12 * s.transition; transitionLeft -= (float) dt; }

    // Two cascaded one-poles: no slope discontinuity, hence no audible pitch corner.
    const float a = (float) (1.0 - std::exp (-dt / (0.5 * tau)));
    lag1 += a * (target - lag1);
    shift += a * (lag1 - shift);
    return shift;
}
} // namespace vf
