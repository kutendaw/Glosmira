// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "LiveAudio.h"
#include "MainView.h"

namespace vfapp
{
juce::String latencyText (const LiveAudio&);             // "you 61 ms, chat 85 ms"
void loadStrips (LiveAudio&, const Settings&); void saveStrips (const LiveAudio&, Settings&);      // volume, panorama, mute, solo of each microphone
class SettingsPanel : public juce::Component, public Localised, private juce::ChangeListener
{
public:
    SettingsPanel (LiveAudio&, Settings&); ~SettingsPanel() override;
    std::function<void()> onClose, onReset, onQuit;
    void paint (juce::Graphics&) override; void resized() override; void retranslate() override; void mouseDown (const juce::MouseEvent&) override;
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void refresh(); void apply();
    LiveAudio& audio; Settings& settings; static constexpr size_t rows = 9; std::array<juce::ComboBox, rows> boxes; std::array<juce::Label, rows> labels; juce::Label note, note2, gainLabel; juce::Slider gain; juce::ImageComponent asioLogo;
    juce::ToggleButton tray, minimised, hear; juce::TextButton rescan, panel, reset, close, quit; bool updating = false;
};
/** One microphone in the mixer bar: signal before and after processing, volume, panorama, mute, solo, noise suppression. */
class MicStrip : public juce::Component, public Localised, private juce::Timer
{
public:
    MicStrip (LiveAudio&, Settings&, int mic); void paint (juce::Graphics&) override; void resized() override; void retranslate() override; void refresh();
    std::function<void()> onSelect, onNoise; juce::TextButton select, noise, mute { "M" }, solo { "S" }; juce::Slider volume, pan;
private:
    void timerCallback() override; void apply(); LiveAudio& audio; Settings& settings; const int mic; float in = -80, out = -80;
};
class LiveContent : public juce::Component, public Localised, private juce::ChangeListener, private juce::Timer
{
public:
    LiveContent (Processor&, LiveAudio&, Settings&); ~LiveContent() override;
    void paint (juce::Graphics&) override; void resized() override; void retranslate() override;
    std::function<void()> onReset, onQuit; void openSettings (bool);
    static constexpr int barHeight = 44, mixHeight = 58;
    int logicalHeight() const;                              // of the whole content at the width of one full panel
    void select (int mic); void showBoth (bool); bool isBoth() const { return both && audio.isTwo(); }
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override; void timerCallback() override { update(); }
    void update(); void noiseMenu (int mic, juce::Component&); void arrange(); void fitWindow();
    Look look; LiveAudio& audio; MainView view; std::unique_ptr<MainView> viewB; std::array<std::unique_ptr<MicStrip>, 2> strips; juce::TextButton bothButton; bool both = false; int selected = 0; juce::TextButton startButton, settingsButton, sendButton, noiseButton; juce::Label status; Settings& settings; SettingsPanel panel;
};
class LiveWindow : public juce::DocumentWindow
{
public:
    LiveWindow (Processor&, LiveAudio&, Settings&, std::function<void()> onCloseButton); ~LiveWindow() override;
    void closeButtonPressed() override { onClose(); } LiveContent& content() { return *static_cast<LiveContent*> (getContentComponent()); }
private:
    Settings& settings; std::function<void()> onClose;
};
}
