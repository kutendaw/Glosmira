// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Factory presets (read-only, from resources) and custom presets (one JSON file each).
#pragma once
#include "Processor.h"

namespace vfapp
{
class Presets
{
public:
    explicit Presets (const juce::String& appName);          // "Plugin" or "Live"
    struct Factory { juce::String id; juce::var params; bool fun = false; };

    const std::vector<Factory>& factory() const { return factoryList; }
    juce::StringArray custom() const;

    /** Applies a preset. Parameters a preset leaves out return to neutral, except the song's
        key and scale and the session controls (bypass, input gain, latency), which are kept. */
    void loadFactory (Processor&, int index) const;
    bool loadCustom (Processor&, const juce::String& name) const;
    static void loadNeutral (Processor&);

    bool save (const Processor&, const juce::String& name) const;      // refuses invalid names
    bool rename (const juce::String& from, const juce::String& to) const;
    bool remove (const juce::String& name) const;
    bool exportTo (const juce::String& name, const juce::File&) const;
    juce::String importFrom (const juce::File&) const;                 // returns the new name or empty
    bool copyToOtherApp (const juce::String& name) const;

    /** Reloads the original values of the factory preset the processor is based on. */
    bool restoreFactory (Processor&) const;
    /** True when the current values differ from the named preset. */
    bool isModified (const Processor&) const;
    juce::String displayName (const Processor&) const;

    static bool validName (const juce::String&);
    static bool isSessionParameter (vf::P);
private:
    juce::File fileFor (const juce::String& name) const { return folder.getChildFile (name + ".glospreset"); }
    static void apply (Processor&, const juce::var& params);
    static juce::var capture (const Processor&);
    juce::var paramsOf (const juce::String& presetId) const;
    juce::File folder, otherFolder; std::vector<Factory> factoryList;
};
}
