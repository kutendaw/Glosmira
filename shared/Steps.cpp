// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Steps.h"
#include "Processor.h"

namespace vfapp
{
using namespace juce; using vf::P;

Steps::~Steps() { cancelPendingUpdate(); if (attached) for (auto* p : proc.getParameters()) p->removeListener (this); }
void Steps::attach()
{
    for (auto* p : proc.getParameters())
    {
        int id = -1; for (const auto& s : vf::paramSpecs()) if (proc.has (s.id) && &proc.param (s.id) == p) id = (int) s.id;
        byIndex.push_back (id); p->addListener (this);
    }
    attached = true;
}

//------------------------------------------------------------------------------ recording
void Steps::parameterGestureChanged (int index, bool starting)
{
    if (applying || ! MessageManager::existsAndIsCurrentThread() || ! isPositiveAndBelow (index, (int) byIndex.size())) return;
    const int id = byIndex[(size_t) index]; if (id < 0 || id == (int) P::bypass) return;
    sync();
    if (! starting) { open = jmax (0, open - 1); if (open == 0) triggerAsyncUpdate(); return; }
    ++open; if (pending.changes.empty()) pending.nameBefore = proc.presetName;
    for (auto& c : pending.changes) if (c.p == id) return;
    const float v = proc.param ((P) id).getValue(); pending.changes.push_back ({ id, v, v });
}
/** Everything touched within one turn of the message loop, a preset for example, is one step. */
void Steps::commit()
{
    sync(); if (open > 0 || pending.changes.empty()) return;
    auto s = std::exchange (pending, {}); s.nameAfter = proc.presetName; s.time = Time::getMillisecondCounter();
    for (auto& c : s.changes) c.after = proc.param ((P) c.p).getValue();
    std::erase_if (s.changes, [] (const Change& c) { return c.before == c.after; });
    if (! s.changes.empty()) add (std::move (s));
}
void Steps::add (Step s)
{
    // Turns of the mouse wheel come one by one but are one movement for the user.
    if (! back.empty() && ahead.empty() && s.time - back.back().time < 700 && s.changes.size() == back.back().changes.size())
    {
        auto& last = back.back(); bool same = last.nameAfter == s.nameBefore && s.nameBefore == s.nameAfter;
        for (size_t i = 0; same && i < s.changes.size(); ++i) same = s.changes[i].p == last.changes[i].p && vf::spec ((P) s.changes[i].p).kind == vf::Kind::real;
        if (same) { for (size_t i = 0; i < s.changes.size(); ++i) last.changes[i].after = s.changes[i].after; last.time = s.time; return; }
    }
    ahead.clear(); back.push_back (std::move (s)); if (back.size() > maxSteps) back.erase (back.begin());
}
/** A project or session was loaded, possibly on another thread: the old steps no longer fit. */
void Steps::sync() { if (replaced.exchange (false)) { back.clear(); ahead.clear(); pending = {}; open = 0; } }

//------------------------------------------------------------------------------ steps
void Steps::write (int p, float v) { auto& q = proc.param ((P) p); if (q.getValue() == v) return; q.beginChangeGesture(); q.setValueNotifyingHost (v); q.endChangeGesture(); }
void Steps::apply (const Step& s, bool forward)
{
    const ScopedValueSetter<bool> quiet (applying, true); for (const auto& c : s.changes) write (c.p, forward ? c.after : c.before);
    proc.presetName = forward ? s.nameAfter : s.nameBefore;
}
bool Steps::canUndo() { sync(); return ! back.empty() || (open == 0 && ! pending.changes.empty()); }
bool Steps::canRedo() { sync(); return ! ahead.empty(); }
void Steps::undo()
{
    commit(); if (open > 0 || back.empty()) return;
    auto s = std::move (back.back()); back.pop_back(); apply (s, false); s.time -= 10000; ahead.push_back (std::move (s));
}
void Steps::redo()
{
    commit(); if (open > 0 || ahead.empty()) return;
    auto s = std::move (ahead.back()); ahead.pop_back(); apply (s, true); back.push_back (std::move (s));
}
void Steps::clear() { cancelPendingUpdate(); replaced = true; sync(); }
}
