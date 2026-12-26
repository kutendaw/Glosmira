// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// The complete processing panel, shared by the plugin editor and Glosmira.
#pragma once
#include "Presets.h"
#include "Storage.h"
#include "Widgets.h"

namespace vfapp
{
class PitchView : public juce::Component, public Localised, private juce::Timer
{
public:
    explicit PitchView (Processor&);
    void paint (juce::Graphics&) override; void retranslate() override { repaint(); }
private:
    void timerCallback() override;
    static constexpr int points = 240;
    struct Pt { float sung = -1, out = -1, back1 = -1, back2 = -1; }; std::array<Pt, points> hist {}; int head = 0;
    float centre = 60; int silent = 1000, message = 0; Processor& proc;
};
class EqGraph : public juce::Component, private juce::Timer
{
public:
    explicit EqGraph (Processor&);
    std::function<void (int)> onSelect; int selected = 1;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    void timerCallback() override; vf::EqSettings settings() const; juce::Point<float> point (int band) const; bool analyse();
    static constexpr int fftSize = 4096; std::array<float, 200> level {}; std::array<float, 5> live {}; bool moving = false; uint32_t lastPos = 0;      // spectrum in dB, gains in use
    float xOf (double f) const; double fOf (float x) const; float yOf (double db) const; int hit (juce::Point<float>) const;
    Processor& proc; vf::EqSettings last; bool lastOn = false, dragging = false;
};
class Meters : public juce::Component, public Localised, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit Meters (Processor&);
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void retranslate() override;
private:
    void timerCallback() override; Processor& proc; std::array<float, 3> level { -80, -80, -80 }, hold { -80, -80, -80 };
};

class MainView : public juce::Component, public Localised, private juce::ChangeListener, private juce::Timer
{
public:
    static constexpr int width = 1340, pluginWidth = 1180, height = 826;
    MainView (Processor&, Settings&, const juce::String& appName);
    ~MainView() override;
    void paint (juce::Graphics&) override; void resized() override; void retranslate() override; bool keyPressed (const juce::KeyPress&) override;
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override; void timerCallback() override;
    void presetMenu(); void colourMenu(); void askName (const juce::String& titleKey, const juce::String& initial, std::function<void (juce::String)>);
    void confirm (const juce::String& textKey, const juce::String& okKey, std::function<void()>); void notify (const juce::String& textKey);
    void saveAs(); void store (const juce::String&); void showDialog (std::unique_ptr<juce::AlertWindow>, std::function<void (int)>);
    void selectBand (int);

    Look look; Processor& proc; Settings& settings; juce::String app; Presets presets;
    juce::TextButton presetButton, saveButton, about, language, colour; ArrowButton undo { false }, redo { true }; Switch bypass;
    Card pitch, eq, deess, comp, sat, doubler, delay, reverb, timbre, harmony; std::unique_ptr<Card> fun;     // fun: only in Glosmira
    const int extra;
    PitchView pitchView; Choice key, scale, latency; Knob amount, speed, humanize, vibrato, transition, size;
    EqGraph graph; Switch hpfOn, lpfOn, bandOn, bandAuto; Knob hpf, lpf, bandF, bandG, bandQ, bandThr; std::array<juce::TextButton, 5> bandButtons;
    juce::OwnedArray<juce::Component> owned;
    Meters meters; Knob inGain, outGain, wet, ceiling; Switch limiter;
    std::unique_ptr<juce::AlertWindow> dialog; std::unique_ptr<juce::FileChooser> chooser; juce::TooltipWindow tips { this, 600 };
};
}
