// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Undo and redo.
#include "MainView.h"
#include <catch_amalgamated.hpp>
using namespace vfapp; using namespace juce; using vf::P;
static void turn (int ms = 30) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static bool near (float a, double b) { return std::abs (a - b) < 0.02; }

TEST_CASE ("Undo and redo step through what the user did", "[app]")
{
    Processor p (GENERATE (true, false)); auto& v = p.steps; Presets ps ("Plugin"); CHECK_FALSE (v.canUndo()); CHECK_FALSE (v.canRedo()); v.undo(); v.redo();
    p.setValue (P::compRatio, 7); turn(); p.setValue (P::eqOn, 1); turn(); CHECK (v.canUndo());
    v.undo(); CHECK (p.value (P::eqOn) == 0); CHECK (near (p.value (P::compRatio), 7)); v.undo(); CHECK (near (p.value (P::compRatio), 3)); CHECK_FALSE (v.canUndo());
    v.redo(); v.redo(); CHECK (p.value (P::eqOn) == 1); CHECK (near (p.value (P::compRatio), 7)); CHECK_FALSE (v.canRedo());
    v.undo(); p.setValue (P::satOn, 1); turn(); CHECK_FALSE (v.canRedo());                             // a new change ends the old branch
    // A whole preset is one step, its name included.
    ps.loadFactory (p, 1); turn(); const auto name = p.presetName; CHECK (name.isNotEmpty()); v.undo(); CHECK (p.presetName.isEmpty()); CHECK (near (p.value (P::compRatio), 7)); CHECK (p.value (P::satOn) == 1); v.redo(); CHECK (p.presetName == name); CHECK_FALSE (ps.isModified (p));
    // A drag is one step however many values it passes; undo waits until the knob is released.
    auto& g = p.param (P::outputGain); g.beginChangeGesture(); for (int i = 1; i <= 20; ++i) { g.setValueNotifyingHost (g.convertTo0to1 ((float) i * 0.5f)); turn (2); } v.undo(); CHECK (near (p.value (P::outputGain), 10)); g.endChangeGesture(); turn(); v.undo(); CHECK (near (p.value (P::outputGain), 0)); CHECK (p.presetName == name);
    // Quick turns of the wheel join, switches do not. Bypass is not a step. Automation has no gesture.
    v.clear(); for (int i = 1; i <= 5; ++i) { p.setValue (P::dryWet, 100.0f - (float) i); turn (5); } v.undo(); CHECK (near (p.value (P::dryWet), 100)); CHECK_FALSE (v.canUndo());
    v.clear(); p.setValue (P::eqOn, 0); turn (5); p.setValue (P::eqOn, 1); turn (5); v.undo(); CHECK (p.value (P::eqOn) == 0); v.clear(); p.setValue (P::bypass, 1); turn(); g.setValueNotifyingHost (0.9f); turn(); CHECK_FALSE (v.canUndo());
    // A window closed while a knob is held must not block the steps.
    { Settings s ("Plugin"); MainView w (p, s, "Plugin"); g.beginChangeGesture(); g.setValueNotifyingHost (0.3f); } g.endChangeGesture(); turn(); CHECK (v.canUndo()); v.undo(); CHECK (near (p.value (P::outputGain), g.convertFrom0to1 (0.9f))); CHECK_FALSE (v.canUndo());
    // Undo right after the change, before the message loop has run.
    const float knee = p.value (P::compKnee); p.setValue (P::compKnee, 2); CHECK (v.canUndo()); v.undo(); CHECK (near (p.value (P::compKnee), knee));
    for (int i = 0; i < 150; ++i) { p.setValue (P::eqOn, (float) (i % 2)); turn (1); } int n = 0; while (v.canUndo() && n < 500) { v.undo(); ++n; } CHECK (n == 100);
}

TEST_CASE ("State of version 1.0.2 loads and sounds the same", "[app]")
{
    // What 1.0.2 stored: no new parameters.
    Processor p, old; p.setValue (P::harmOn, 1); p.setValue (P::formant, 50); old.setValue (P::compRatio, 8); auto t = old.state.copyState();
    for (int i = t.getNumChildren(); --i >= 0;) { const auto id = t.getChild (i)["id"].toString(); if (id == "formant" || id.startsWith ("harm")) t.removeChild (i, nullptr); }
    t.setProperty ("version", 1, nullptr); t.setProperty ("preset", "", nullptr); MemoryBlock m; AudioProcessor::copyXmlToBinary (*t.createXml(), m); p.setStateInformation (m.getData(), (int) m.getSize());
    CHECK (near (p.value (P::compRatio), 8)); CHECK (p.value (P::harmOn) == 0); CHECK (p.value (P::formant) == 0); CHECK_FALSE (p.steps.canUndo());
    // Every later start loads what the one before has saved: new controls keep their defaults.
    for (int start = 0; start < 3; ++start)
    {
        MemoryBlock saved; p.getStateInformation (saved); const auto xml = AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize()); REQUIRE (xml != nullptr);
        for (auto* e : xml->getChildIterator()) { CAPTURE (start, e->getStringAttribute ("id").toStdString()); CHECK (e->hasAttribute ("value")); }
        Processor next; next.setStateInformation (saved.getData(), (int) saved.getSize()); p.setStateInformation (saved.getData(), (int) saved.getSize());
        for (const auto& s : vf::paramSpecs()) { CAPTURE (start, s.key); const float want = s.id == P::compRatio ? 8.0f : s.def; CHECK (near (next.value (s.id), want)); CHECK (near (p.value (s.id), want)); }
    }
    // A number that is missing in the file means the default, not zero.
    auto gap = p.state.copyState(); for (auto c : gap) if (c["id"].toString() == "harm1Level") c.removeProperty ("value", nullptr);
    MemoryBlock g; AudioProcessor::copyXmlToBinary (*gap.createXml(), g); p.setStateInformation (g.getData(), (int) g.getSize()); CHECK (near (p.value (P::harm1Level), 50));
}

TEST_CASE ("Undo buttons and shortcuts work in the window", "[ui]")
{
    Processor p (false); Settings s ("Plugin"); MainView v (p, s, "Plugin"); p.setValue (P::compRatio, 6); turn();
    CHECK (v.keyPressed (KeyPress ('Z', ModifierKeys::ctrlModifier, 0))); CHECK (near (p.value (P::compRatio), 3)); CHECK (v.keyPressed (KeyPress (0x43d, ModifierKeys::ctrlModifier, 0))); CHECK (near (p.value (P::compRatio), 6)); CHECK_FALSE (v.keyPressed (KeyPress ('Z', ModifierKeys(), 0)));
    const auto button = [&] (const String& n) { for (auto* c : v.getChildren()) if (auto* b = dynamic_cast<Button*> (c)) if (b->getButtonText() == n || b->getName() == n) return b; return (Button*) nullptr; };
    REQUIRE (button ("undo") != nullptr); button ("undo")->onClick(); CHECK (near (p.value (P::compRatio), 3)); CHECK_FALSE (button ("undo")->isEnabled()); CHECK (button ("redo")->isEnabled());
    // Nothing in the window overlaps or sticks out.
    for (auto* a : v.getChildren()) { CAPTURE (a->getBounds().toString().toStdString()); if (! a->isVisible()) continue; CHECK (v.getLocalBounds().contains (a->getBounds())); for (auto* b : v.getChildren()) if (a != b && b->isVisible()) CHECK_FALSE (a->getBounds().intersects (b->getBounds())); }
}
