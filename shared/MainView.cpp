// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "MainView.h"
#include <complex>

namespace vfapp
{
using namespace juce; using vf::P;
static constexpr const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

//============================================================================== Pitch display
/** 0 = nothing follows the pitch, 1 = something does, 2 = correction is on but the chosen mode has none. */
static int listening (const Processor& p)
{
    const bool none = p.value (P::latencyMode) > 1.5f; if (p.value (P::harmOn) > 0.5f || (! none && (p.value (P::pitchOn) > 0.5f || p.value (P::formant) != 0))) return 1; return none ? 2 : 0;
}
PitchView::PitchView (Processor& p) : proc (p) { setOpaque (true); startTimerHz (40); }
void PitchView::timerCallback()
{
    const auto& t = proc.engine.telemetry; const float s = t.sungNote.load(), o = s > 0 ? s + t.shift.load() : -1;
    const int state = listening (proc); if (std::exchange (message, state) != state) repaint();
    if (s <= 0) { if (++silent == points) { hist.fill ({}); repaint(); } if (silent >= points) return; } else silent = 0;
    hist[(size_t) head] = { s, o, s > 0 ? t.harmony[0].load() : -1, s > 0 ? t.harmony[1].load() : -1 }; head = (head + 1) % points;
    if (o > 0) { const float d = o - centre; if (std::abs (d) > 12) centre = o; else centre += (std::abs (d) > 3 ? 0.12f : 0.01f) * d; }
    repaint();
}
void PitchView::paint (Graphics& g)
{
    g.fillAll (col::card); auto r = getLocalBounds().toFloat(); g.setColour (col::well); g.fillRoundedRectangle (r, 6);
    const float left = 36, span = 11, semi = r.getHeight() / span; const auto y = [&] (float m) { return r.getCentreY() - (m - centre) * semi; };
    const int key = roundToInt (proc.value (P::pitchKey)); const auto sc = (vf::Scale) roundToInt (proc.value (P::pitchScale));
    g.saveState(); g.reduceClipRegion (getLocalBounds().reduced (1)); g.setFont (Look::font (12));
    for (int n = (int) std::floor (centre - span / 2); n <= (int) std::ceil (centre + span / 2); ++n)
    {
        const bool ok = vf::isNoteAllowed (n, key, sc); const int pc = ((n % 12) + 12) % 12;
        if (ok) { g.setColour (col::line.withAlpha (pc == key ? 1.0f : 0.55f)); g.fillRect (left, y ((float) n) - 0.5f, r.getWidth() - left, 1.0f); }
        g.setColour (ok ? col::dim : col::line); g.drawText (String (noteNames[pc]) + String (n / 12 - 1), Rectangle<float> (2, y ((float) n) - 8, left - 6, 16), Justification::centredRight);
    }
    const auto draw = [&] (float Pt::* v, Colour c, float w)
    {
        Path p; bool pen = false; float prev = 0;
        for (int i = 0; i < points; ++i)
        {
            const float m = hist[(size_t) ((head + i) % points)].*v, x = left + (r.getWidth() - left - 6) * (float) i / (points - 1);
            if (m <= 0) { pen = false; continue; }
            if (! pen || std::abs (m - prev) > 5) p.startNewSubPath (x, y (m)); else p.lineTo (x, y (m));
            pen = true; prev = m;
        }
        g.setColour (c); g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
    };
    draw (&Pt::back1, col::text.withAlpha (0.35f), 1.5f); draw (&Pt::back2, col::text.withAlpha (0.35f), 1.5f); draw (&Pt::sung, col::sung.withAlpha (0.8f), 1.5f); draw (&Pt::out, col::accent, 2.5f); g.restoreState();
    g.setFont (Look::font (13));
    if (silent >= points) { g.setColour (col::dim); g.drawFittedText (tr (message == 2 ? "pitch.noLatency" : message == 1 ? "pitch.idle" : "pitch.off"), getLocalBounds().withTrimmedLeft (40).reduced (10), Justification::centred, 2); }
    else
    {
        auto top = getLocalBounds().reduced (8, 5).removeFromTop (18); g.setColour (col::accent); g.drawText (tr ("pitch.corrected"), top.removeFromRight (130), Justification::centredRight);
        g.setColour (col::sung); g.drawText (tr ("pitch.sung"), top.removeFromRight (70), Justification::centredRight);
    }
}

//============================================================================== EQ graph
static constexpr float spectrumFloor = -84.0f;
EqGraph::EqGraph (Processor& p) : proc (p) { level.fill (-120.0f); setOpaque (true); startTimerHz (30); }
static P bandParam (int b, int k) { return (P) ((int) P::b1On + 4 * b + k); }
static P autoParam (int b, int k) { return (P) ((int) P::b1Auto + 2 * b + k); }
/** Refreshes the smoothed spectrum; false when there is nothing left to show. */
bool EqGraph::analyse()
{
    const auto& t = proc.engine.telemetry; static thread_local std::array<std::complex<float>, fftSize> x; const auto end = t.scopePos.load (std::memory_order_acquire); float peak = 0;
    const bool fresh = std::exchange (lastPos, end) != end;
    if (fresh)
    {
        for (int i = 0; i < fftSize; ++i) { const float v = t.scope[(end - (uint32_t) fftSize + (uint32_t) i) % vf::Telemetry::scopeSize].load (std::memory_order_relaxed); peak = jmax (peak, std::abs (v)); x[(size_t) i] = v * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / fftSize)); }
        for (size_t i = 1, j = 0; i < fftSize; ++i) { size_t bit = fftSize >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (x[i], x[j]); }
        for (size_t len = 2; len <= fftSize; len <<= 1)
        {
            const auto step = std::polar (1.0f, -MathConstants<float>::twoPi / (float) len);
            for (size_t i = 0; i < fftSize; i += len) { std::complex<float> w (1); for (size_t k = 0; k < len / 2; ++k) { const auto a = x[i + k], b = x[i + k + len / 2] * w; x[i + k] = a + b; x[i + k + len / 2] = a - b; w *= step; } }
        }
    }
    const float hz = t.scopeRate.load() / fftSize; bool any = false; const auto mag = [] (size_t k) { return std::abs (x[k]) * (4.0f / fftSize); };
    for (size_t i = 0; i < level.size(); ++i)
    {
        float db = -120;
        if (fresh && peak > 1.0e-5f)
        {
            const double f = 20 * std::pow (1000.0, ((double) i + 0.5) / (double) level.size()); const double half = std::pow (1000.0, 0.5 / (double) level.size()); const double lo = f / half / hz, hi = f * half / hz; float m = 0;
            if (hi < fftSize / 2 - 1) { if (hi - lo < 1) { const auto k = (size_t) (f / hz); const float a = (float) (f / hz - (double) k); m = mag (k) + a * (mag (k + 1) - mag (k)); } else for (auto k = (size_t) std::ceil (lo); (double) k <= hi; ++k) m = jmax (m, mag (k)); }
            db = Decibels::gainToDecibels (m, -120.0f) + 4.5f * (float) std::log2 (f / 1000);      // tilted, so that a voice looks roughly level
        }
        auto& v = level[i]; v = db > v ? v + 0.6f * (db - v) : jmax (db, v - 1.6f); any = any || v > spectrumFloor;
    }
    return any;
}
vf::EqSettings EqGraph::settings() const
{
    vf::EqSettings e { proc.value (P::hpfOn) > 0.5f, proc.value (P::lpfOn) > 0.5f, proc.value (P::hpfFreq), proc.value (P::lpfFreq), {} };
    for (int b = 0; b < 5; ++b) e.bands[(size_t) b] = { proc.value (bandParam (b, 0)) > 0.5f, proc.value (bandParam (b, 1)), proc.value (bandParam (b, 2)), proc.value (bandParam (b, 3)), proc.value (autoParam (b, 0)) > 0.5f, proc.value (autoParam (b, 1)) };
    return e;
}
void EqGraph::timerCallback()
{
    const auto e = settings(); const bool on = proc.value (P::eqOn) > 0.5f; bool same = on == lastOn && e.hpfOn == last.hpfOn && e.lpfOn == last.lpfOn && e.hpfFreq == last.hpfFreq && e.lpfFreq == last.lpfFreq;
    for (size_t b = 0; b < 5; ++b) { const auto &x = e.bands[b], &y = last.bands[b]; same = same && x.dynamic == y.dynamic && x.on == y.on && x.freq == y.freq && x.gainDb == y.gainDb && x.q == y.q; }
    bool shifted = false; for (size_t b = 0; b < 5; ++b) { const float g = proc.engine.telemetry.eqGain[b].load (std::memory_order_relaxed); if (e.bands[b].dynamic && std::abs (g - live[b]) > 0.02f) shifted = true; live[b] = g; }
    const bool sound = analyse(); if (! same || shifted || sound || moving) { last = e; lastOn = on; repaint(); } moving = sound;
}
float EqGraph::xOf (double f) const { return (float) (std::log (f / 20) / std::log (1000.0) * getWidth()); }
double EqGraph::fOf (float x) const { return 20 * std::pow (1000.0, (double) x / getWidth()); }
float EqGraph::yOf (double db) const { return (float) (getHeight() * (0.5 - db / 42)); }
Point<float> EqGraph::point (int b) const { return { xOf (proc.value (bandParam (b, 1))), yOf (proc.value (bandParam (b, 2))) }; }
int EqGraph::hit (Point<float> p) const { int best = -1; float d = 16; for (int b = 0; b < 5; ++b) if (const float k = p.getDistanceFrom (point (b)); k < d) { d = k; best = b; } return best; }
void EqGraph::paint (Graphics& g)
{
    g.fillAll (col::card); const auto r = getLocalBounds().toFloat(); g.setColour (col::well); g.fillRoundedRectangle (r, 6); g.setFont (Look::font (11));
    for (double f : { 50., 100., 200., 500., 1000., 2000., 5000., 10000. })
    { g.setColour (col::line.withAlpha (0.6f)); g.fillRect (xOf (f), 0.0f, 1.0f, r.getHeight()); g.setColour (col::dim); g.drawText (f >= 1000 ? String (f / 1000) + "k" : String (f), Rectangle<float> (xOf (f) + 3, r.getHeight() - 15, 30, 14), Justification::left); }
    for (double d : { -12., 0., 12. }) { g.setColour (col::line.withAlpha (d == 0 ? 1.0f : 0.6f)); g.fillRect (0.0f, yOf (d), r.getWidth(), 1.0f); g.setColour (col::dim); g.drawText (String ((int) d), Rectangle<float> (3, yOf (d) - 14, 24, 13), Justification::left); }
    const auto e = settings(); const bool on = proc.value (P::eqOn) > 0.5f; const double fs = jmax (44100.0, proc.currentRate());
    g.saveState(); { Path round; round.addRoundedRectangle (r, 6); g.reduceClipRegion (round); }
    if (moving)
    {
        Path s; s.startNewSubPath (0, r.getHeight()); for (size_t i = 0; i < level.size(); ++i) s.lineTo (((float) i + 0.5f) / (float) level.size() * r.getWidth(), r.getHeight() * jlimit (0.0f, 1.0f, level[i] / spectrumFloor)); s.lineTo (r.getWidth(), r.getHeight()); s.closeSubPath();
        g.setGradientFill (ColourGradient (col::accent.withAlpha (0.38f), 0, 0, col::accent.withAlpha (0.08f), 0, r.getHeight(), false)); g.fillPath (s);
    }
    const auto curve = [&] (const vf::EqSettings& q) { Path p; for (int x = 0; x <= getWidth(); x += 2) { const float y = jlimit (-5.0f, r.getHeight() + 5, yOf (vf::eqMagnitudeDb (q, fOf ((float) x), fs))); if (x == 0) p.startNewSubPath (0, y); else p.lineTo ((float) x, y); } return p; };
    bool dynamic = false; auto now = e; for (size_t b = 0; b < 5; ++b) if (on && e.bands[b].on && e.bands[b].dynamic) { dynamic = true; now.bands[b].gainDb = live[b]; }
    if (dynamic) { g.setColour (col::accent.withAlpha (0.35f)); g.strokePath (curve (e), PathStrokeType (1.2f)); }        // the limit; the bright line is what happens now
    g.setColour (on ? col::accent : col::dim); g.strokePath (curve (now), PathStrokeType (2)); g.restoreState();
    for (int b = 0; dynamic && b < 5; ++b) if (now.bands[(size_t) b].dynamic && now.bands[(size_t) b].on)
    {
        const auto end = point (b); const Point<float> at (end.x, yOf (now.bands[(size_t) b].gainDb)); g.setColour (col::sung.withAlpha (0.6f)); g.drawLine ({ { end.x, yOf (0) }, end }, 1.0f); g.setColour (col::sung); g.fillEllipse (Rectangle<float> (8, 8).withCentre (at));
    }
    for (int b = 0; b < 5; ++b)
    {
        const auto c = Rectangle<float> (17, 17).withCentre (point (b)); const bool act = on && e.bands[(size_t) b].on; g.setColour (b == selected ? col::accent : col::card); g.fillEllipse (c);
        g.setColour (act ? (e.bands[(size_t) b].dynamic ? col::sung : col::accent) : col::dim); g.drawEllipse (c, 1.5f); g.setColour (b == selected ? col::back : col::text); g.setFont (Look::font (11, true)); g.drawText (String (b + 1), c, Justification::centred);
    }
}
void EqGraph::mouseDown (const MouseEvent& e)
{
    const int b = hit (e.position); if (b < 0) return; selected = b; if (onSelect) onSelect (b); repaint(); dragging = true;
    proc.param (bandParam (b, 1)).beginChangeGesture(); proc.param (bandParam (b, 2)).beginChangeGesture();
}
void EqGraph::mouseDrag (const MouseEvent& e)
{
    if (! dragging) return; auto &f = proc.param (bandParam (selected, 1)), &g = proc.param (bandParam (selected, 2));
    f.setValueNotifyingHost (f.convertTo0to1 ((float) jlimit (20.0, 20000.0, fOf (e.position.x)))); g.setValueNotifyingHost (g.convertTo0to1 ((float) jlimit (-18.0, 18.0, (0.5 - e.position.y / getHeight()) * 42)));
}
void EqGraph::mouseUp (const MouseEvent&) { if (dragging) { proc.param (bandParam (selected, 1)).endChangeGesture(); proc.param (bandParam (selected, 2)).endChangeGesture(); dragging = false; } }
void EqGraph::mouseDoubleClick (const MouseEvent& e) { if (const int b = hit (e.position); b >= 0) proc.setValue (bandParam (b, 2), 0); }
void EqGraph::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) { if (const int b = hit (e.position); b >= 0) proc.setValue (bandParam (b, 3), proc.value (bandParam (b, 3)) * std::pow (2.0f, w.deltaY)); }

//============================================================================== Meters
Meters::Meters (Processor& p) : proc (p) { setTooltip (tr ("meter.clip")); startTimerHz (30); }
void Meters::retranslate() { setTooltip (tr ("meter.clip")); repaint(); }
void Meters::timerCallback()
{
    auto& t = proc.engine.telemetry; const float v[3] = { t.inPeak.exchange (0), t.outPeakL.exchange (0), t.outPeakR.exchange (0) };
    for (size_t i = 0; i < 3; ++i) { const float d = jmax (-80.0f, vf::gainToDb (v[i])); level[i] = jmax (d, level[i] - 1.1f); hold[i] = jmax (d, hold[i] - 0.25f); }
    repaint();
}
void Meters::mouseDown (const MouseEvent&) { proc.engine.telemetry.inClip = false; proc.engine.telemetry.outClip = false; repaint(); }
void Meters::paint (Graphics& g)
{
    const auto& t = proc.engine.telemetry; g.setFont (Look::font (12, true)); const int w = getWidth(); const float bars[3] = { w * 0.2f, w * 0.62f, w * 0.79f };
    g.setColour (col::dim); g.drawText (tr ("meter.in"), 0, 0, w / 2, 16, Justification::centred); g.drawText (tr ("meter.out"), w / 2, 0, w / 2, 16, Justification::centred);
    const float top = 28, h = (float) getHeight() - top - 18; const auto y = [&] (float db) { return top + h * jlimit (0.0f, 1.0f, -db / 60.0f); };
    for (int i = 0; i < 3; ++i)
    {
        const float x = bars[i], bw = w * 0.13f; const bool clip = i == 0 ? t.inClip.load() : t.outClip.load(); g.setColour (clip ? col::warn : col::line); g.fillRoundedRectangle (x, 19, bw, 6, 2);
        g.setColour (col::well); g.fillRect (x, top, bw, h); ColourGradient grad (col::warn, 0, top, col::accent, 0, top + h * 0.3f, false); grad.addColour (0.5, col::sung); g.setGradientFill (grad); g.fillRect (x, y (level[(size_t) i]), bw, top + h - y (level[(size_t) i]));
        if (hold[(size_t) i] > -60) { g.setColour (col::text); g.fillRect (x, y (hold[(size_t) i]), bw, 1.5f); }
    }
    g.setFont (Look::font (10)); g.setColour (col::dim); for (int d : { 0, -12, -24, -48 }) g.drawText (String (d), Rectangle<float> (w * 0.34f, y ((float) d) - 6, w * 0.26f, 12), Justification::centred);
    const float pk = jmax (hold[1], hold[2]); g.setFont (Look::font (12)); g.drawText (hold[0] > -79 ? String (hold[0], 1) : "-", 0, getHeight() - 16, w / 2, 16, Justification::centred); g.drawText (pk > -79 ? String (pk, 1) : "-", w / 2, getHeight() - 16, w / 2, 16, Justification::centred);
}

//============================================================================== Main view
MainView::MainView (Processor& p, Settings& s, const String& appName)
    : proc (p), settings (s), app (appName), presets (appName), bypass (p, P::bypass),
      pitch (p, "section.pitch", P::pitchOn), eq (p, "section.eq", P::eqOn), deess (p, "section.deesser", P::deessOn, &p.engine.telemetry.deessGr),
      comp (p, "section.compressor", P::compOn, &p.engine.telemetry.compGr), sat (p, "section.saturation", P::satOn), doubler (p, "section.doubler", P::doublerOn), delay (p, "section.delay", P::delayOn), reverb (p, "section.reverb", P::reverbOn), timbre (p, "section.timbre", P::count), harmony (p, "section.harmony", P::harmOn), extra (p.has (P::funOn) ? width - pluginWidth : 0),
      pitchView (p), key (p, P::pitchKey), scale (p, P::pitchScale), latency (p, P::latencyMode),
      amount (p, P::pitchAmount), speed (p, P::pitchSpeed), humanize (p, P::pitchHumanize), vibrato (p, P::pitchVibrato), transition (p, P::pitchTransition), size (p, P::formant),
      graph (p), hpfOn (p, P::hpfOn), lpfOn (p, P::lpfOn), bandOn (p, P::b2On, "bandOn"), bandAuto (p, P::b2Auto, "bandAuto"), hpf (p, P::hpfFreq), lpf (p, P::lpfFreq), bandF (p, P::b2Freq, "bandFreq"), bandG (p, P::b2Gain, "bandGain"), bandQ (p, P::b2Q, "bandQ"), bandThr (p, P::b2Thr, "bandThr"),
      meters (p), inGain (p, P::inputGain), outGain (p, P::outputGain), wet (p, P::dryWet), ceiling (p, P::limiterCeiling), limiter (p, P::limiterOn)
{
    Theme::get().set (settings.get ("theme").toString()); Theme::get().addChangeListener (this); look.refresh(); setLookAndFeel (&look);
    const auto saved = settings.get ("language").toString(); Strings::get().setLanguage (saved.isNotEmpty() ? saved : Strings::systemLanguage()); Strings::get().addChangeListener (this);
    for (Component* c : std::initializer_list<Component*> { &presetButton, &saveButton, &about, &language, &colour, &undo, &redo, &bypass, &pitch, &eq, &timbre, &harmony, &deess, &comp, &sat, &doubler, &delay, &reverb, &meters, &inGain, &outGain, &wet, &ceiling, &limiter }) addAndMakeVisible (c);
    for (Component* c : std::initializer_list<Component*> { &pitchView, &key, &scale, &latency, &amount, &speed, &humanize, &vibrato, &transition }) pitch.addAndMakeVisible (c);
    for (Component* c : std::initializer_list<Component*> { &graph, &hpfOn, &lpfOn, &bandOn, &bandAuto, &hpf, &lpf, &bandF, &bandG, &bandQ, &bandThr }) eq.addAndMakeVisible (c);
    for (int b = 0; b < 5; ++b) { auto& t = bandButtons[(size_t) b]; t.setButtonText (String (b + 1)); t.onClick = [this, b] { selectBand (b); }; eq.addAndMakeVisible (t); }
    // A dynamic band needs something to do.
    bandAuto.onClick = [this] { if (bandAuto.getToggleState() && std::abs (proc.value (bandParam (graph.selected, 2))) < 0.5f) proc.setValue (bandParam (graph.selected, 2), -6); };
    graph.onSelect = [this] (int b) { selectBand (b); };
    const auto knob = [this] (P id) -> Component* { return owned.add (new Knob (proc, id)); };
    timbre.addRow ({ &size }, 128);
    harmony.addRow ({ owned.add (new Choice (proc, P::harm1)), knob (P::harm1Level), owned.add (new Choice (proc, P::harm2)), knob (P::harm2Level), knob (P::harmWidth), knob (P::harmHuman) }, 128);
    deess.addGrid ({ knob (P::deessFreq), knob (P::deessThreshold), knob (P::deessReduction), knob (P::deessIntensity) }, 2);
    comp.addGrid ({ knob (P::compThreshold), knob (P::compRatio), knob (P::compAttack), knob (P::compRelease), knob (P::compKnee), knob (P::compMakeup) }, 2);
    sat.addGrid ({ knob (P::satDrive), knob (P::satHarmonics), knob (P::satLevel) }, 1);
    doubler.addGrid ({ knob (P::doublerLevel), knob (P::doublerWidth), knob (P::doublerDetune) }, 1);
    if (extra > 0) { fun = std::make_unique<Card> (p, "section.fun", P::funOn); addAndMakeVisible (*fun); fun->addGrid ({ knob (P::funTone), knob (P::funCrush), knob (P::funNoise), knob (P::funDrop), knob (P::funChop), knob (P::funChopRate) }, 2); }
    delay.addGrid ({ knob (P::delayTime), knob (P::delayFeedback), knob (P::delayMix), owned.add (new Choice (proc, P::delayDivision)), owned.add (new Switch (proc, P::delaySync)) }, 2);
    reverb.addGrid ({ knob (P::reverbSize), knob (P::reverbDecay), knob (P::reverbPreDelay), knob (P::reverbDamping), knob (P::reverbMix) }, 2);
    presetButton.onClick = [this] { presetMenu(); };
    saveButton.onClick = [this] { if (proc.presetName.isEmpty() || proc.presetName.startsWith ("factory:")) saveAs(); else store (proc.presetName); };
    about.onClick = [this] { notify ("about.text"); }; colour.onClick = [this] { colourMenu(); };
    language.onClick = [this] { auto& t = Strings::get(); t.setLanguage (t.language() == "ru" ? "en" : "ru"); };
    undo.onClick = [this] { proc.steps.undo(); timerCallback(); }; redo.onClick = [this] { proc.steps.redo(); timerCallback(); };
    setWantsKeyboardFocus (true); selectBand (1); setSize (pluginWidth + extra, height); retranslateTree (*this); startTimerHz (4);
}
MainView::~MainView() { proc.steps.abandon(); Strings::get().removeChangeListener (this); Theme::get().removeChangeListener (this); dialog.reset(); setLookAndFeel (nullptr); }
void MainView::changeListenerCallback (ChangeBroadcaster*) { settings.set ("language", Strings::get().language()); settings.set ("theme", Theme::get().current()); settings.save(); look.refresh(); sendLookAndFeelChange(); retranslateTree (*this); repaint(); }
void MainView::retranslate()
{
    about.setButtonText ("i"); about.setTooltip (tr ("about.tip")); about.setTitle (tr ("about.tip")); saveButton.setButtonText (tr ("preset.save")); language.setButtonText (Strings::get().language() == "ru" ? "EN" : "RU"); language.setTooltip (tr ("button.language")); colour.setButtonText (tr ("button.colour")); colour.setTooltip (tr ("tip.colour")); presetButton.setTooltip (tr ("preset.tip"));
    undo.setTooltip (tr ("button.undo")); undo.setTitle (tr ("button.undo")); redo.setTooltip (tr ("button.redo")); redo.setTitle (tr ("button.redo")); timerCallback();
}
void MainView::colourMenu()
{
    PopupMenu m; m.setLookAndFeel (&look); const auto ids = Theme::all();
    for (int i = 0; i < ids.size(); ++i)
    {
        auto dot = std::make_unique<DrawablePath>(); Path p; p.addEllipse (0, 0, 16, 16); dot->setPath (p); dot->setFill (Theme::sample (ids[i]));
        m.addItem (i + 1, tr ("theme." + ids[i]), true, false, std::move (dot));
    }
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (colour), [ids] (int r) { if (r > 0) Theme::get().set (ids[r - 1]); });
}
void MainView::timerCallback()
{
    presetButton.setButtonText (presets.displayName (proc)); undo.setEnabled (proc.steps.canUndo()); redo.setEnabled (proc.steps.canRedo());
    const bool none = proc.value (P::latencyMode) > 1.5f; size.setEnabled (! none); timbre.setHint (tr (none ? "timbre.off" : "timbre.hint"));
    const int k = roundToInt (proc.value (P::pitchKey)), s = roundToInt (proc.value (P::pitchScale)); harmony.setHint (s == 2 ? tr ("harmony.needKey") : String (noteNames[k]) + ", " + tr (s == 0 ? "choice.Major" : "choice.Minor").toLowerCase());
}
/** The letters are matched by key, so the shortcuts also work in the Russian layout. */
bool MainView::keyPressed (const KeyPress& k)
{
    const auto m = k.getModifiers(); if (! m.isCommandDown() || m.isAltDown()) return false; const int c = k.getKeyCode(); const auto is = [c] (std::initializer_list<int> l) { return std::find (l.begin(), l.end(), c) != l.end(); };
    const bool z = is ({ 'z', 'Z', 0x44f, 0x42f }), y = is ({ 'y', 'Y', 0x43d, 0x41d }); if (! z && ! y) return false;
    if (y || m.isShiftDown()) proc.steps.redo(); else proc.steps.undo(); timerCallback(); return true;
}
void MainView::selectBand (int b)
{
    graph.selected = b; graph.repaint(); for (int i = 0; i < 5; ++i) bandButtons[(size_t) i].setToggleState (i == b, dontSendNotification);
    bandOn.bind (bandParam (b, 0)); bandF.bind (bandParam (b, 1)); bandG.bind (bandParam (b, 2)); bandQ.bind (bandParam (b, 3)); bandAuto.bind (autoParam (b, 0)); bandThr.bind (autoParam (b, 1));
}
void MainView::paint (Graphics& g)
{
    g.fillAll (col::back); g.setFont (Look::font (22, true)); g.setColour (col::text); g.drawText ("Glos", 14, 8, 60, 34, Justification::centredLeft);
    g.setColour (col::accent); g.drawText ("mira", 14 + (int) GlyphArrangement::getStringWidth (Look::font (22, true), "Glos"), 8, 70, 34, Justification::centredLeft);
    g.setColour (col::card); g.fillRoundedRectangle (1022 + extra, 50, 148, 766, 8);
}
void MainView::resized()
{
    about.setBounds (120, 13, 24, 24); presetButton.setBounds (380 + extra / 2, 11, 330, 28); saveButton.setBounds (718 + extra / 2, 11, 110, 28); bypass.setBounds (908 + extra, 11, 120, 28); colour.setBounds (1036 + extra, 11, 78, 28); language.setBounds (1122 + extra, 11, 48, 28);
    undo.setBounds (154, 11, 32, 28); redo.setBounds (190, 11, 32, 28);
    timbre.setBounds (10, 386, 226, 100); harmony.setBounds (244, 386, 768 + extra, 100);
    pitch.setBounds (10, 50, 570 + extra / 2, 326); eq.setBounds (590 + extra / 2, 50, 422 + extra / 2, 326);
    { auto r = pitch.content(); pitchView.setBounds (r.removeFromTop (140)); r.removeFromTop (6); auto row = r.removeFromTop (46); const int w = row.getWidth() / 3;
      key.setBounds (row.removeFromLeft (w).withTrimmedRight (8)); scale.setBounds (row.removeFromLeft (w).withTrimmedRight (8)); latency.setBounds (row);
      r.removeFromTop (2); const int k = r.getWidth() / 5; for (auto* x : { &amount, &speed, &humanize, &vibrato, &transition }) x->setBounds (r.removeFromLeft (k).reduced (2, 0)); }
    { auto r = eq.content(); graph.setBounds (r.removeFromTop (150)); r.removeFromTop (6); auto row = r.removeFromTop (26); hpfOn.setBounds (row.removeFromLeft (112)); lpfOn.setBounds (row.removeFromLeft (118));
      for (auto& b : bandButtons) b.setBounds (row.removeFromLeft (row.getWidth() > 90 ? 32 : 30).reduced (2, 1)); 
      r.removeFromTop (4); const int k = r.getWidth() / 5; hpf.setBounds (r.removeFromLeft (k)); lpf.setBounds (r.removeFromLeft (k)); auto top = r.removeFromTop (22); bandOn.setBounds (top.removeFromLeft (top.getWidth() / 2).withTrimmedLeft (6)); bandAuto.setBounds (top.withTrimmedLeft (6)); const int k4 = r.getWidth() / 4; for (auto* x : { &bandF, &bandG, &bandQ, &bandThr }) x->setBounds (r.removeFromLeft (k4)); }
    int x = 10; const auto place = [&x] (Card& c, int w) { c.setBounds (x, 496, w, 320); x += w + 8; };
    if (fun != nullptr) { place (deess, 170); place (comp, 180); place (sat, 114); place (doubler, 108); place (*fun, 182); place (delay, 180); place (reverb, 180); }
    else { place (deess, 176); place (comp, 186); place (sat, 114); place (doubler, 114); place (delay, 186); place (reverb, 186); }
    Rectangle<int> r (1030 + extra, 58, 132, 750); meters.setBounds (r.removeFromTop (338)); r.removeFromTop (6);
    for (auto* k : { &inGain, &outGain, &wet }) k->setBounds (r.removeFromTop (90)); limiter.setBounds (r.removeFromTop (28)); ceiling.setBounds (r.removeFromTop (90));
}

//------------------------------------------------------------------------------ presets
void MainView::presetMenu()
{
    PopupMenu m; m.setLookAndFeel (&look); const auto cur = proc.presetName; const bool isFactory = cur.startsWith ("factory:"), isCustom = cur.isNotEmpty() && ! isFactory;
    PopupMenu jokes; jokes.setLookAndFeel (&look); bool inJokes = false; m.addItem (1, tr ("preset.new")); m.addSectionHeader (tr ("preset.factory"));
    for (int i = 0; i < (int) presets.factory().size(); ++i) { const auto& f = presets.factory()[(size_t) i]; (f.fun ? jokes : m).addItem (100 + i, tr ("preset." + f.id), true, cur == "factory:" + f.id); inJokes = inJokes || (f.fun && cur == "factory:" + f.id); }
    if (extra > 0) m.addSubMenu (tr ("preset.fun"), jokes, true, nullptr, inJokes);
    m.addSectionHeader (tr ("preset.custom")); const auto mine = presets.custom(); if (mine.isEmpty()) m.addItem (-1, tr ("preset.none"), false); for (int i = 0; i < mine.size(); ++i) m.addItem (1000 + i, mine[i], true, cur == mine[i]);
    m.addSeparator(); m.addItem (2, tr ("preset.saveAs")); m.addItem (3, tr ("preset.restore"), isFactory && presets.isModified (proc)); m.addItem (4, tr ("preset.rename"), isCustom); m.addItem (5, tr ("preset.delete"), isCustom);
    m.addSeparator(); m.addItem (6, tr ("preset.import")); m.addItem (7, tr ("preset.export"), isCustom); m.addItem (8, tr ("preset.share." + app), isCustom);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (presetButton).withMinimumWidth (presetButton.getWidth()), [safe = SafePointer<MainView> (this), mine, cur] (int r)
    {
        if (safe == nullptr || r == 0) return; auto& v = *safe; auto& ps = v.presets;
        if (r == 1) Presets::loadNeutral (v.proc);
        else if (r == 2) v.saveAs();
        else if (r == 3) ps.restoreFactory (v.proc);
        else if (r == 4) v.askName ("preset.rename", cur, [&v, cur] (String n) { if (n == cur) return; if (v.presets.rename (cur, n)) v.proc.presetName = n; else v.notify (Presets::validName (n) ? "preset.failed" : "preset.badName"); });
        else if (r == 5) v.confirm ("preset.confirmDelete", "button.delete", [&v, cur] { if (v.presets.remove (cur)) v.proc.presetName = {}; else v.notify ("preset.failed"); });
        else if (r == 6 || r == 7)
        {
            const bool in = r == 6; v.chooser = std::make_unique<FileChooser> (tr (in ? "preset.import" : "preset.export"), File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (in ? String() : cur + ".glospreset"), "*.glospreset");
            v.chooser->launchAsync ((in ? FileBrowserComponent::openMode : FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting) | FileBrowserComponent::canSelectFiles, [safe, in, cur] (const FileChooser& c)
            {
                if (safe == nullptr || c.getResult() == File()) return;
                if (in) { const auto n = safe->presets.importFrom (c.getResult()); if (n.isEmpty() || ! safe->presets.loadCustom (safe->proc, n)) safe->notify ("preset.failed"); }
                else if (! safe->presets.exportTo (cur, c.getResult())) safe->notify ("preset.failed");
            });
        }
        else if (r == 8) { if (! ps.copyToOtherApp (cur)) v.notify ("preset.failed"); }
        else if (r >= 1000) { if (! ps.loadCustom (v.proc, mine[r - 1000])) v.notify ("preset.failed"); }
        else if (r >= 100) ps.loadFactory (v.proc, r - 100);
        v.timerCallback();
    });
}
void MainView::showDialog (std::unique_ptr<AlertWindow> w, std::function<void (int)> done)
{
    dialog = std::move (w); dialog->setLookAndFeel (&look); dialog->centreAroundComponent (this, dialog->getWidth(), dialog->getHeight());
    dialog->enterModalState (true, ModalCallbackFunction::create ([safe = SafePointer<MainView> (this), done] (int r) { if (safe != nullptr) { safe->dialog->setVisible (false); done (r); } }), false);
}
void MainView::askName (const String& title, const String& initial, std::function<void (String)> done)
{
    auto w = std::make_unique<AlertWindow> (tr (title).upToLastOccurrenceOf ("...", false, false), String(), MessageBoxIconType::NoIcon, this); w->addTextEditor ("name", initial, tr ("preset.name"));
    w->addButton (tr ("button.ok"), 1, KeyPress (KeyPress::returnKey)); w->addButton (tr ("button.cancel"), 0, KeyPress (KeyPress::escapeKey));
    showDialog (std::move (w), [this, done] (int r) { if (r == 1) { const auto n = dialog->getTextEditorContents ("name").trim(); MessageManager::callAsync ([safe = SafePointer<MainView> (this), done, n] { if (safe != nullptr) done (n); }); } });
}
void MainView::confirm (const String& text, const String& ok, std::function<void()> done)
{
    auto w = std::make_unique<AlertWindow> ("Glosmira", tr (text), MessageBoxIconType::QuestionIcon, this); w->addButton (tr (ok), 1); w->addButton (tr ("button.cancel"), 0, KeyPress (KeyPress::escapeKey));
    showDialog (std::move (w), [this, done] (int r) { if (r == 1) MessageManager::callAsync ([safe = SafePointer<MainView> (this), done] { if (safe != nullptr) done(); }); });
}
void MainView::notify (const String& text)
{
    auto w = std::make_unique<AlertWindow> (text == "about.text" ? "Glosmira " VF_VERSION : "Glosmira", tr (text), text == "about.text" ? MessageBoxIconType::NoIcon : MessageBoxIconType::WarningIcon, this); w->addButton (tr ("button.ok"), 1, KeyPress (KeyPress::returnKey), KeyPress (KeyPress::escapeKey)); showDialog (std::move (w), [] (int) {});
}
void MainView::store (const String& n) { if (presets.save (proc, n)) proc.presetName = n; else notify (Presets::validName (n) ? "preset.failed" : "preset.badName"); timerCallback(); }
void MainView::saveAs()
{
    askName ("preset.saveAs", proc.presetName.startsWith ("factory:") ? tr ("preset." + proc.presetName.substring (8)) : proc.presetName, [this] (String n)
    { if (presets.custom().contains (n, true) && n != proc.presetName) confirm ("preset.exists", "button.replace", [this, n] { store (n); }); else store (n); });
}
}
