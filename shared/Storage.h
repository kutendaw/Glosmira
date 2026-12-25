// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Settings and preset files: atomic writes, one backup generation, corruption-tolerant loading.
#pragma once
#include <juce_core/juce_core.h>

namespace vfapp
{
/** Replaces `file` atomically; keeps the previous version as <name>.bak. */
bool writeJsonSafely (const juce::File& file, const juce::var& data);
/** Reads JSON; a damaged file is set aside as <name>.corrupt and the backup is used instead. */
juce::var readJsonSafely (const juce::File& file, bool* recovered = nullptr);
juce::File dataFolder();

/** Small key/value store. "Plugin" and "Live" use separate files, so their states are independent. */
class Settings
{
public:
    explicit Settings (const juce::String& appName);
    juce::var get (const juce::Identifier& key, const juce::var& fallback = {}) const;
    void set (const juce::Identifier& key, const juce::var& value);
    void resetToDefaults();
    bool save();
    bool wasRecovered() const noexcept { return recovered; }
private:
    juce::File file; juce::DynamicObject::Ptr data; bool dirty = false, recovered = false;
};
}
