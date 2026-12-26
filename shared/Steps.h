// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Undo and redo. Only what the user changes is remembered: host automation moves parameters
// without a gesture and never becomes a step.
#pragma once
#include "engine/Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

namespace vfapp
{
class Processor;
class Steps : private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater
{
public:
    explicit Steps (Processor& p) : proc (p) {}
    ~Steps() override;
    void attach();                                      // once, when the parameters exist

    // Message thread.
    bool canUndo(), canRedo(); void undo(), redo();
    void abandon() { open = 0; commit(); }              // the window closed, perhaps with a control still held
    void clear();
    void forget() noexcept { replaced = true; }         // any thread: other settings were loaded
private:
    struct Change { int p; float before, after; };      // normalised values
    struct Step { std::vector<Change> changes; juce::String nameBefore, nameAfter; juce::uint32 time = 0; };
    void parameterValueChanged (int, float) override {} void parameterGestureChanged (int, bool) override;
    void handleAsyncUpdate() override { commit(); }
    void commit(); void sync(); void apply (const Step&, bool forward); void write (int p, float normalised); void add (Step);
    static constexpr size_t maxSteps = 100;

    Processor& proc; std::vector<int> byIndex; std::vector<Step> back, ahead; Step pending; int open = 0; bool applying = false, attached = false;
    std::atomic<bool> replaced { false };
};
}
