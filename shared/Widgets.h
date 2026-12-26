// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Look and basic controls. Every control is bound to a real engine parameter.
#pragma once
#include "Processor.h"
#include "Strings.h"
#include <juce_gui_extra/juce_gui_extra.h>

namespace vfapp
{
namespace col
{
inline juce::Colour back { 0xff14161c }, card { 0xff1e2129 }, line { 0xff2e323d }, text { 0xffe8eaf0 }, dim { 0xff949bab },
                          accent { 0xff4fc3b0 }, sung { 0xffe8a65a }, warn { 0xffe85d5d }, well { 0xff12141a }, face { 0xff343946 }, tip { 0xff2b2f3a };
}
/** Colour theme of the whole interface: rewrites the palette above, then tells every open view. */
class Theme : public juce::ChangeBroadcaster
{
public:
    static Theme& get();
    static juce::StringArray all();                         // "mint" is the default
    static juce::Colour sample (const juce::String& id);
    void set (const juce::String& id); juce::String current() const { return id; }
private:
    Theme() = default; juce::String id { "mint" };
};
class Look : public juce::LookAndFeel_V4
{
public:
    Look(); void refresh();
    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (14); }
    juce::Font getPopupMenuFont() override { return font (15); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (14); }
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    static juce::Font font (float h, bool bold = false) { return juce::Font (juce::FontOptions ("Segoe UI", h, bold ? juce::Font::bold : juce::Font::plain)); }
};

/** Anything showing text implements this; the root view calls it when the language changes. */
struct Localised { virtual ~Localised() = default; virtual void retranslate() = 0; };
void retranslateTree (juce::Component&);

class Knob : public juce::Component, public Localised, public juce::SettableTooltipClient
{
public:
    Knob (Processor&, vf::P, juce::String textKey = {});
    void bind (vf::P);                                  // re-targets the control (EQ band knobs)
    void resized() override; void retranslate() override;
    juce::Slider slider;
private:
    Processor& proc; vf::P id; juce::String key; juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};
class Switch : public juce::ToggleButton, public Localised
{
public:
    Switch (Processor&, vf::P, juce::String textKey = {}, bool showText = true);
    void bind (vf::P); void retranslate() override;
private:
    Processor& proc; vf::P id; juce::String key; bool showText;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};
class Choice : public juce::Component, public Localised
{
public:
    Choice (Processor&, vf::P);
    void resized() override; void retranslate() override;
    juce::ComboBox box;
private:
    vf::P id; juce::Label label; juce::StringArray items;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
};
/** Round arrow, back or forward. */
class ArrowButton : public juce::Button
{
public:
    explicit ArrowButton (bool isForward) : Button (isForward ? "redo" : "undo"), forward (isForward) {}
    void paintButton (juce::Graphics&, bool, bool) override;
private:
    const bool forward;
};
/** Rounded panel with a title, an optional on/off switch (`P::count` = none) and an optional gain-reduction strip. */
class Card : public juce::Component, public Localised, private juce::Timer
{
public:
    Card (Processor&, juce::String titleKey, vf::P onParam, std::atomic<float>* reduction = nullptr);
    void paint (juce::Graphics&) override; void resized() override; void retranslate() override { repaint(); }
    juce::Rectangle<int> content() const { return getLocalBounds().reduced (10).withTrimmedTop (30); }
    void addGrid (std::vector<juce::Component*>, int columns);
    /** Low, wide card: title, switch and a hint on the left, controls in one row. */
    void addRow (std::vector<juce::Component*>, int titleWidth);
    void setHint (const juce::String& s) { if (hint != s) { hint = s; repaint(); } }
private:
    void timerCallback() override;
    juce::String title; Switch on; std::atomic<float>* gr; float shown = 0;
    std::vector<juce::Component*> grid; int cols = 2, side = 0; juce::String hint; const bool hasSwitch;
};
}
