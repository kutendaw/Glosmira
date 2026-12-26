// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Plug-in adapter: editor window and plugin entry point.
#include "MainView.h"

namespace vfapp
{
class PluginEditor : public juce::AudioProcessorEditor
{
public:
    explicit PluginEditor (Processor& p) : AudioProcessorEditor (p), settings ("Plugin"), view (p, settings, "Plugin")
    {
        addAndMakeVisible (view); setResizable (true, true); setResizeLimits (MainView::pluginWidth * 6 / 10, MainView::height * 6 / 10, MainView::pluginWidth * 2, MainView::height * 2);
        getConstrainer()->setFixedAspectRatio ((double) MainView::pluginWidth / MainView::height);
        double fit = 1.0; if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) fit = juce::jmin (1.0, (d->userArea.getHeight() - 120.0) / MainView::height);     // leaves room for the host's own bars
        const double s = juce::jlimit (0.6, 2.0, (double) settings.get ("scale", fit)); setSize (juce::roundToInt (MainView::pluginWidth * s), juce::roundToInt (MainView::height * s));
    }
    ~PluginEditor() override { settings.set ("scale", (double) getWidth() / MainView::pluginWidth); settings.save(); }
    void resized() override { view.setTransform (juce::AffineTransform::scale ((float) getWidth() / MainView::pluginWidth)); view.setTopLeftPosition (0, 0); }
    void paint (juce::Graphics& g) override { g.fillAll (col::back); }
private:
    Settings settings; MainView view;
};
juce::AudioProcessorEditor* Processor::createEditor() { return new PluginEditor (*this); }
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new vfapp::Processor (false); }
