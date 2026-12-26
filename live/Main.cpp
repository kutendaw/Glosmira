// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Glosmira: application lifetime, tray icon, session persistence.
#include "LiveWindow.h"
#include <BinaryData.h>

namespace vfapp
{
using namespace juce;
AudioProcessorEditor* Processor::createEditor() { return nullptr; }     // Live embeds MainView directly

static Image trayImage (bool active)
{
    auto i = ImageCache::getFromMemory (BinaryData::icon_small_png, BinaryData::icon_small_pngSize).createCopy();
    if (! active) { i.desaturate(); i.multiplyAllAlphas (0.55f); } return i;
}

class App : public JUCEApplication, private ChangeListener, private Timer
{
public:
    const String getApplicationName() override { return "Glosmira"; }
    const String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return SystemStats::getEnvironmentVariable ("GLOSMIRA_DATA_DIR", {}).isNotEmpty(); }   // separate data = separate instance
    void anotherInstanceStarted (const String&) override { show(); }

    void initialise (const String& args) override
    {
        settings = std::make_unique<Settings> ("Live"); processor = std::make_unique<Processor>(); processorB = std::make_unique<Processor>(); restoreSession();
        audio = std::make_unique<LiveAudio> (*processor, processorB.get()); audio->setConfig (LiveAudio::Config::fromVar (settings->get ("audio"))); audio->addChangeListener (this); applySend();
        tray = std::make_unique<Tray> (*this); window = std::make_unique<LiveWindow> (*processor, *audio, *settings, [this] { closePressed(); });
        window->content().onReset = [this] { askReset(); }; window->content().onQuit = [] { quit(); };
        if (! args.contains ("--minimised") && ! (bool) settings->get ("startMinimised", false)) show();
        if ((bool) settings->get ("running", false)) audio->start(); audio->keepSending();
        if (settings->wasRecovered()) message ("live.recovered");
        changeListenerCallback (nullptr); startTimer (3000);
    }
    void shutdown() override
    {
        stopTimer(); if (audio != nullptr) { saveSession(); audio->removeChangeListener (this); } box.reset(); window.reset(); tray.reset(); audio.reset(); if (settings != nullptr) settings->save(); processor.reset(); processorB.reset(); settings.reset();
    }
    void systemRequestedQuit() override { quit(); }

private:
    struct Tray : SystemTrayIconComponent
    {
        explicit Tray (App& a) : app (a) {}
        // Windows reports the button only when it goes down, so it is remembered until the release.
        void mouseDown (const MouseEvent& e) override { right = e.mods.isPopupMenu(); }
        void mouseUp (const MouseEvent&) override
        {
            if (! std::exchange (right, false)) { app.show(); return; }
            auto& a = *app.audio; const bool two = a.config().output2.isNotEmpty(); PopupMenu m; if (a.status() == LiveAudio::State::running) { m.addItem (9, tr ("live.latency") + ": " + latencyText (a), false); m.addSeparator(); }
            m.addItem (1, tr ("tray.open")); m.addItem (2, tr (two ? "live.monitor" : a.wanted() ? "live.stop" : "live.start"), true, two && a.isMonitor()); if (two) m.addItem (4, tr ("live.sendMute"), true, a.isSendMuted()); m.addSeparator(); m.addItem (3, tr ("tray.quit"));
            m.showMenuAsync (PopupMenu::Options().withMousePosition(), [this] (int r) { if (r == 1) app.show(); else if (r == 2) app.audio->toggleMain(); else if (r == 4) { const bool b = ! app.audio->isSendMuted(); app.audio->setSendMuted (b); app.settings->set ("sendMuted", b); } else if (r == 3) quit(); });
        }
        App& app; bool right = false;
    };
    void applySend() { audio->setDenoise ((int) settings->get ("denoise", 0)); audio->setDenoise ((int) settings->get ("denoise2", 0), 1); loadStrips (*audio, *settings); audio->setSendGain ((float) (double) settings->get ("sendGain", 0.0)); audio->setSendMuted (settings->get ("sendMuted", false)); audio->setMonitor (settings->get ("monitor", true)); }
    void show() { if (window != nullptr) { window->setVisible (true); window->setMinimised (false); window->toFront (true); } }
    void closePressed()
    {
        if (! (bool) settings->get ("closeToTray", true)) { quit(); return; }
        window->setVisible (false); if (! (bool) settings->get ("trayHintShown", false)) { tray->showInfoBubble ("Glosmira", tr ("tray.hint")); settings->set ("trayHintShown", true); }
    }
    void restoreSession()
    {
        for (auto* p : { processor.get(), processorB.get() })
        {
            MemoryBlock m; if (m.fromBase64Encoding (settings->get (p == processor.get() ? "state" : "state2").toString()) && m.getSize() > 0) p->setStateInformation (m.getData(), (int) m.getSize());
            else { p->setValue (vf::P::latencyMode, 1); p->steps.clear(); }       // first run: monitoring latency matters most
        }
    }
    void saveSession()
    {
        MemoryBlock m; processor->getStateInformation (m); settings->set ("state", m.toBase64Encoding()); if (audio->isTwo()) { MemoryBlock b; processorB->getStateInformation (b); settings->set ("state2", b.toBase64Encoding()); } settings->set ("audio", audio->config().toVar()); settings->set ("running", audio->wanted()); settings->set ("monitor", audio->isMonitor()); settings->save();
    }
    void timerCallback() override { saveSession(); updateTip(); }                       // writes only when something changed
    void changeListenerCallback (ChangeBroadcaster*) override
    {
        const bool on = audio->status() == LiveAudio::State::running; if (tray != nullptr) { const auto i = trayImage (on); tray->setIconImage (i, i); updateTip(); }
    }
    void updateTip()
    {
        const bool on = audio->status() == LiveAudio::State::running; const String t = "Glosmira - " + tr (on ? "live.running" : "live.stopped") + (on ? "\n" + tr ("live.latency") + ": " + latencyText (*audio) : String());
        if (tray != nullptr && t != tip) { tip = t; tray->setIconTooltip (t); }
    }
    String tip;
    void message (const String& key) { box = std::make_unique<ScopedMessageBox> (AlertWindow::showScopedAsync (MessageBoxOptions().withIconType (MessageBoxIconType::InfoIcon).withTitle ("Glosmira").withMessage (tr (key)).withButton (tr ("button.ok"), 1), nullptr)); }
    void askReset()
    {
        box = std::make_unique<ScopedMessageBox> (AlertWindow::showScopedAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon).withTitle ("Glosmira").withMessage (tr ("live.confirmReset")).withButton (tr ("button.reset"), 1).withButton (tr ("button.cancel"), 0), [this] (int r)
        {
            if (r != 1) return; const auto lang = Strings::get().language(); audio->stop(); settings->resetToDefaults(); settings->set ("language", lang);
            for (auto* p : { processor.get(), processorB.get() }) { for (const auto& s : vf::paramSpecs()) p->setValue (s.id, s.def); p->setValue (vf::P::latencyMode, 1); p->presetName = {}; p->steps.clear(); } audio->setConfig ({}); applySend(); window->content().openSettings (false); saveSession();
        }));
    }
    std::unique_ptr<Settings> settings; std::unique_ptr<Processor> processor, processorB; std::unique_ptr<LiveAudio> audio; std::unique_ptr<Tray> tray; std::unique_ptr<LiveWindow> window; std::unique_ptr<ScopedMessageBox> box;
};
}
START_JUCE_APPLICATION (vfapp::App)
