// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Decides *how much* to shift. Works on the slowly varying centre of a note rather than on
// the raw pitch, so vibrato, scoops and natural jitter ride through untouched.
#pragma once
#include "../dsp/Common.h"

namespace vf
{
enum class Scale { major = 0, minor, chromatic };

struct CorrectionSettings
{
    float amount = 0.8f, speed = 0.5f, humanize = 0.3f, vibrato = 1.0f, transition = 0.4f; // 0..1;
    // amount goes to 2: above 1 the note is held ever harder, up to an instant, flat "hard tune"
    int   key = 0;                      // 0 = C
    Scale scale = Scale::chromatic;
};

bool isNoteAllowed (int midiNote, int key, Scale scale) noexcept;
float nearestAllowedNote (float midi, int key, Scale scale) noexcept;

class PitchCorrector
{
public:
    void prepare (double frameSeconds);
    void reset() noexcept;
    /** Processes one pitch frame; returns the shift in semitones. */
    float process (bool voiced, float midi, const CorrectionSettings& settings) noexcept;
    float targetNote() const noexcept { return note; }   // < 0 when none

private:
    void startNote (float newNote, int framesBack) noexcept;
    float meanOfLast (int n) const noexcept;

    static constexpr int histSize = 512;
    std::array<float, histSize> hist {};
    int head = 0, filled = 0;           // filled = frames belonging to the current note
    double dt = 0.002;
    int maxWindow = 90;
    float note = -1, previous = -1, centre = 0, shift = 0, lag1 = 0;
    int dwell = 0, unvoiced = 1 << 20, age = 0, voicedRun = 0;
    int lastKey = -1; Scale lastScale = Scale::chromatic;
    float transitionLeft = 0;           // seconds
};
} // namespace vf
