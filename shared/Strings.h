// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Run-time switchable localisation. Texts live in resources/lang/*.json.
#pragma once
#include <juce_events/juce_events.h>

namespace vfapp
{
class Strings : public juce::ChangeBroadcaster
{
public:
    static Strings& get();
    void setLanguage (const juce::String& code);        // "en" or "ru"
    juce::String language() const { return code; }
    static juce::String systemLanguage();
    juce::String text (const juce::String& key) const;  // falls back to English, then to the key
    bool has (const juce::String& key) const { return current.isObject() && current.hasProperty (juce::Identifier (key)); }
private:
    Strings();
    static juce::var load (const juce::String& code);
    juce::var english, current; juce::String code { "en" };
};
inline juce::String tr (const juce::String& key) { return Strings::get().text (key); }
}
