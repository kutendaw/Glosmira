// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "LiveWindow.h"
#include <BinaryData.h>
#include <AppData.h>

namespace vfapp
{
using namespace juce;
enum { bDriver, bInput, bChannel, bOutput, bRate, bBuffer, bSecond, bInputB, bChannelB };
static constexpr const char* rowKeys[] = { "live.driver", "live.input", "live.channel", "live.output", "live.rate", "live.buffer", "live.second", "live.inputB", "live.channelB" };
static constexpr int rowOrder[] = { bDriver, bInput, bChannel, bInputB, bChannelB, bOutput, bRate, bBuffer, bSecond };

String latencyText (const LiveAudio& a)
{
    const auto ms = [] (double v) { return String (roundToInt (v)) + " " + tr ("unit.ms"); }; const double other = a.sendLatencyMs(); if (a.isCableOnly()) return tr ("live.latencyOthers") + " " + ms (other);
    return tr ("live.latencyYou") + " " + ms (a.latencyMs()) + (other > 0 ? ", " + tr ("live.latencyOthers") + " " + ms (other) : String());
}

SettingsPanel::SettingsPanel (LiveAudio& a, Settings& s) : audio (a), settings (s)
{
    for (size_t i = 0; i < rows; ++i) { addAndMakeVisible (boxes[i]); addAndMakeVisible (labels[i]); labels[i].setFont (Look::font (15)); boxes[i].onChange = [this] { apply(); }; }
    note.setFont (Look::font (14)); note.setJustificationType (Justification::topLeft);
    for (Component* c : std::initializer_list<Component*> { &note, &note2, &asioLogo, &gain, &gainLabel, &hear, &tray, &minimised, &rescan, &panel, &reset, &close, &quit }) addAndMakeVisible (c); quit.onClick = [this] { if (onQuit) onQuit(); };
    asioLogo.setImage (ImageCache::getFromMemory (AppData::asio_compatible_png, AppData::asio_compatible_pngSize), RectanglePlacement::centred); asioLogo.setTitle ("ASIO Compatible"); asioLogo.setInterceptsMouseClicks (false, false);     // Steinberg asks for the logo wherever the driver is chosen
    tray.setToggleState (settings.get ("closeToTray", true), dontSendNotification); minimised.setToggleState (settings.get ("startMinimised", false), dontSendNotification);
    tray.onClick = [this] { settings.set ("closeToTray", tray.getToggleState()); settings.save(); }; minimised.onClick = [this] { settings.set ("startMinimised", minimised.getToggleState()); settings.save(); };
    gain.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); note.setMinimumHorizontalScale (1); note2.setMinimumHorizontalScale (1);
    note2.setFont (Look::font (14)); note2.setJustificationType (Justification::topLeft); gainLabel.setFont (Look::font (15));
    gain.setSliderStyle (Slider::LinearHorizontal); gain.setTextBoxStyle (Slider::TextBoxRight, false, 76, 22); gain.setRange (-24, 12, 0.5); gain.setDoubleClickReturnValue (true, 0);
    gain.textFromValueFunction = [] (double v) { return String (v, 1) + " " + tr ("unit.dB"); }; gain.setValue (settings.get ("sendGain", 0.0), dontSendNotification);
    gain.onValueChange = [this] { audio.setSendGain ((float) gain.getValue()); settings.set ("sendGain", gain.getValue()); };
    hear.onClick = [this] { audio.setMonitor (hear.getToggleState()); audio.sendChangeMessage(); settings.set ("monitor", hear.getToggleState()); settings.save(); };
    rescan.onClick = [this] { audio.rescan(); }; panel.onClick = [this] { audio.showControlPanel(); }; reset.onClick = [this] { if (onReset) onReset(); }; close.onClick = [this] { if (onClose) onClose(); };
    audio.addChangeListener (this); retranslate();
}
SettingsPanel::~SettingsPanel() { audio.removeChangeListener (this); }
void SettingsPanel::retranslate()
{
    gain.setColour (Slider::textBoxTextColourId, col::text); gain.setColour (Slider::thumbColourId, col::accent); gain.setColour (Slider::trackColourId, col::accent.withAlpha (0.5f)); gain.setColour (Slider::backgroundColourId, col::line); note2.setColour (Label::textColourId, col::dim);
    for (size_t i = 0; i < rows; ++i) { labels[i].setText (tr (rowKeys[i]), dontSendNotification); boxes[i].setTitle (tr (rowKeys[i])); }
    gainLabel.setText (tr ("live.sendGain"), dontSendNotification); gain.setTitle (tr ("live.sendGain")); gain.updateText(); hear.setButtonText (tr ("live.monitor"));
    tray.setButtonText (tr ("live.tray")); minimised.setButtonText (tr ("live.minimised")); rescan.setButtonText (tr ("live.rescan")); panel.setButtonText (tr ("live.panel")); reset.setButtonText (tr ("live.resetAll")); close.setButtonText (tr ("live.close")); quit.setButtonText (tr ("live.quit")); refresh();
}
void SettingsPanel::refresh()
{
    const ScopedValueSetter<bool> guard (updating, true); const auto& c = audio.config(); const auto drivers = LiveAudio::drivers(); for (auto& b : boxes) b.clear (dontSendNotification);
    for (int i = 0; i < drivers.size(); ++i) boxes[bDriver].addItem (tr ("live.driver." + drivers[i]), i + 1);
    boxes[bDriver].setSelectedId (drivers.indexOf (c.driver) + 1, dontSendNotification);
    const auto fill = [this] (ComboBox& b, const StringArray& names, const String& current)
    {
        b.addItem (names.isEmpty() ? tr ("live.noDevices") : tr ("live.default"), 1); for (int i = 0; i < names.size(); ++i) b.addItem (names[i], i + 2);
        if (current.isEmpty()) b.setSelectedId (1, dontSendNotification); else if (const int i = names.indexOf (current); i >= 0) b.setSelectedId (i + 2, dontSendNotification); else { b.addItem (current, 9999); b.setItemEnabled (9999, false); b.setSelectedId (9999, dontSendNotification); }
    };
    fill (boxes[bInput], audio.devices (true), c.input); fill (boxes[bOutput], audio.devices (false), c.output);
    const auto channels = [this] (ComboBox& b, int mic, int current) { auto ch = audio.inputChannels (mic); if (ch.isEmpty()) ch.add ("1"); while (ch.size() <= current) ch.add (String (ch.size() + 1)); for (int i = 0; i < ch.size(); ++i) b.addItem (String (i + 1) + (ch[i] != String (i + 1) ? " - " + ch[i] : String()), i + 1); b.setSelectedId (current + 1, dontSendNotification); };
    channels (boxes[bChannel], 0, c.channel); channels (boxes[bChannelB], 1, c.channelB); boxes[bChannelB].setEnabled (c.two); boxes[bInputB].setEnabled (audio.canUseTwo());
    {
        auto& b = boxes[bInputB]; b.addItem (tr ("live.secondOff"), 1);     // off, or a device; with the studio driver only another channel of the one device
        if (c.driver == "asio") { b.addItem (tr ("live.sameDevice"), 2); b.setSelectedId (c.two ? 2 : 1, dontSendNotification); }
        else
        {
            const auto names = audio.devices (true); b.addItem (tr ("live.default"), 2); for (int i = 0; i < names.size(); ++i) b.addItem (names[i], i + 3); const int i = names.indexOf (c.inputB);
            if (! c.two) b.setSelectedId (1, dontSendNotification); else if (c.inputB.isEmpty()) b.setSelectedId (2, dontSendNotification); else if (i >= 0) b.setSelectedId (i + 3, dontSendNotification); else { b.addItem (c.inputB, 9999); b.setItemEnabled (9999, false); b.setSelectedId (9999, dontSendNotification); }
        }
    }
    { auto& b = boxes[bSecond]; const auto names = audio.secondDevices(); b.addItem (tr ("live.secondOff"), 1); for (int i = 0; i < names.size(); ++i) b.addItem (names[i], i + 2);
      if (c.output2.isEmpty()) b.setSelectedId (1, dontSendNotification); else if (const int i = names.indexOf (c.output2); i >= 0) b.setSelectedId (i + 2, dontSendNotification); else { b.addItem (c.output2, 9999); b.setItemEnabled (9999, false); b.setSelectedId (9999, dontSendNotification); }
      bool cable = false; for (auto& n : names) cable = cable || n.containsIgnoreCase ("CABLE"); gain.setEnabled (c.output2.isNotEmpty()); hear.setEnabled (c.output2.isNotEmpty()); hear.setToggleState (audio.isMonitor(), dontSendNotification);
      note2.setText (tr (audio.streamHearsSecond() ? "live.note.streamHears" : cable ? "live.note.cable" : "live.note.noCable"), dontSendNotification); note2.setColour (Label::textColourId, audio.streamHearsSecond() ? col::sung : col::dim); }
    audio.queryChoices(); const bool run = audio.status() == LiveAudio::State::running; const double lr = audio.listRate();
    boxes[bRate].addItem (tr ("live.auto") + (run && c.rate <= 0 ? " (" + String (roundToInt (audio.activeRate())) + ")" : String()), 1); for (const double r : audio.rates()) boxes[bRate].addItem (String (roundToInt (r)) + " " + tr ("unit.Hz"), roundToInt (r));
    if (c.rate > 0 && ! audio.rates().contains (c.rate)) boxes[bRate].addItem (String (roundToInt (c.rate)) + " " + tr ("unit.Hz"), roundToInt (c.rate)); boxes[bRate].setSelectedId (c.rate > 0 ? roundToInt (c.rate) : 1, dontSendNotification);
    const auto ms = [lr] (int n) { return String (n) + (lr > 0 ? " (" + String (1000.0 * n / lr, 1) + " " + tr ("unit.ms") + ")" : String()); };
    boxes[bBuffer].addItem (tr ("live.auto") + (run && c.buffer <= 0 ? ": " + ms (audio.activeBuffer()) : String()), 1); for (const int n : audio.buffers()) if (n > 1) boxes[bBuffer].addItem (ms (n), n);
    if (c.buffer > 1 && ! audio.buffers().contains (c.buffer)) boxes[bBuffer].addItem (ms (c.buffer), c.buffer); boxes[bBuffer].setSelectedId (c.buffer > 1 ? c.buffer : 1, dontSendNotification);
    boxes[bInput].setEnabled (c.driver != "asio"); panel.setVisible (audio.hasControlPanel());
    note.setText (tr (c.driver == "fastmic" ? "live.note.fastmic" : c.driver == "exclusive" ? "live.note.exclusive" : c.driver == "asio" ? "live.note.asio" : "live.note.shared") + "\n" + tr ("live.feedback"), dontSendNotification); note.setColour (Label::textColourId, c.driver == "exclusive" ? col::sung : col::dim);
}
void SettingsPanel::apply()
{
    if (updating) return; auto c = audio.config(); const auto old = c; const auto name = [] (ComboBox& b, const String& keep) { return b.getSelectedId() == 9999 ? keep : b.getSelectedId() <= 1 ? String() : b.getText(); };
    c.driver = LiveAudio::drivers()[boxes[bDriver].getSelectedId() - 1];
    if (c.driver != old.driver) { if (! (LiveAudio::sharedOutput (c.driver) && LiveAudio::sharedOutput (old.driver))) { c.input = c.output = c.inputB = {}; c.channel = 0; c.channelB = c.driver == "asio" ? 1 : 0; c.rate = 0; } c.buffer = 0; }
    else { c.input = name (boxes[bInput], c.input); c.output = name (boxes[bOutput], c.output); c.output2 = name (boxes[bSecond], c.output2); c.channel = jmax (0, boxes[bChannel].getSelectedId() - 1); c.rate = boxes[bRate].getSelectedId() > 1 ? boxes[bRate].getSelectedId() : 0; c.buffer = boxes[bBuffer].getSelectedId() > 1 ? boxes[bBuffer].getSelectedId() : 0; if (c.input != old.input) c.channel = 0;
        {
            const int id = boxes[bInputB].getSelectedId(); c.two = id > 1; if (id > 2 && id != 9999) c.inputB = boxes[bInputB].getText(); else if (id == 2) c.inputB = {};
            c.channelB = jmax (0, boxes[bChannelB].getSelectedId() - 1);
            if (c.two && (! old.two || c.inputB != old.inputB)) c.channelB = c.driver == "asio" || (c.inputB == c.input && c.channel == 0) ? 1 : 0;      // not the same channel as the first microphone
        }
        if (c.rate != old.rate && c.buffer > 0) c.buffer = LiveAudio::sharedOutput (c.driver) && c.rate > 0 && audio.listRate() > 0 ? roundToInt (c.buffer * c.rate / audio.listRate()) : 0; }     // keep the time, not the number
    MessageManager::callAsync ([safe = SafePointer<SettingsPanel> (this), c] { if (safe == nullptr) return; safe->audio.setConfig (c); safe->audio.keepSending(); safe->settings.set ("audio", c.toVar()); safe->settings.save(); safe->refresh(); });
}
static Rectangle<int> box (const Component& c) { return c.getLocalBounds().withSizeKeepingCentre (680, 724); }
void SettingsPanel::mouseDown (const MouseEvent& e) { if (! box (*this).contains (e.getPosition()) && onClose) onClose(); }
void SettingsPanel::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.55f)); const auto r = box (*this).toFloat(); g.setColour (col::card); g.fillRoundedRectangle (r, 10); g.setColour (col::line); g.drawRoundedRectangle (r, 10, 1);
    g.setColour (col::text); g.setFont (Look::font (19, true)); g.drawText (tr ("live.settings"), box (*this).reduced (24, 16).removeFromTop (28), Justification::centredLeft);
}
void SettingsPanel::resized()
{
    auto r = box (*this).reduced (24, 16); r.removeFromTop (36); for (const int i : rowOrder) { auto row = r.removeFromTop (33); labels[(size_t) i].setBounds (row.removeFromLeft (200)); boxes[(size_t) i].setBounds (row.withSizeKeepingCentre (row.getWidth(), 28)); }
    { auto row = r.removeFromTop (34); gainLabel.setBounds (row.removeFromLeft (200)); gain.setBounds (row); } note2.setBounds (r.removeFromTop (58)); hear.setBounds (r.removeFromTop (28));
    r.removeFromTop (4); note.setBounds (r.removeFromTop (62)); asioLogo.setBounds (r.withTrimmedLeft (r.getWidth() - 107).withHeight (100)); r.removeFromRight (120); tray.setBounds (r.removeFromTop (28)); minimised.setBounds (r.removeFromTop (28));
    r = box (*this).reduced (24, 16); auto row = r.removeFromBottom (32); close.setBounds (row.removeFromRight (100)); reset.setBounds (row.removeFromLeft (230)); row.removeFromLeft (8); rescan.setBounds (row.removeFromLeft (150)); r.removeFromBottom (6); { auto low = r.removeFromBottom (28); panel.setBounds (low.removeFromLeft (230)); quit.setBounds (low.removeFromRight (200)); }
}

//============================================================================== mixer bar
void loadStrips (LiveAudio& a, const Settings& s)
{
    for (int i = 0; i < LiveAudio::maxMics; ++i) { const auto v = s.get (i == 0 ? "strip1" : "strip2"); LiveAudio::Strip t; if (v.isObject()) { t.db = jlimit (-40.0f, 12.0f, (float) v["db"]); t.pan = jlimit (-1.0f, 1.0f, (float) v["pan"]); t.mute = v["mute"]; t.solo = v["solo"]; } a.setStrip (i, t); }
}
void saveStrips (const LiveAudio& a, Settings& s)
{
    for (int i = 0; i < LiveAudio::maxMics; ++i) { const auto t = a.strip (i); auto* o = new DynamicObject(); const var v (o); o->setProperty ("db", t.db); o->setProperty ("pan", t.pan); o->setProperty ("mute", t.mute); o->setProperty ("solo", t.solo); s.set (i == 0 ? "strip1" : "strip2", v); }
}
MicStrip::MicStrip (LiveAudio& a, Settings& s, int m) : audio (a), settings (s), mic (m)
{
    for (Component* c : std::initializer_list<Component*> { &select, &noise, &mute, &solo, &volume, &pan }) addAndMakeVisible (c);
    select.onClick = [this] { if (onSelect) onSelect(); }; noise.onClick = [this] { if (onNoise) onNoise(); }; for (auto* b : { &mute, &solo }) { b->setClickingTogglesState (true); b->onClick = [this] { apply(); }; }
    for (auto* k : { &volume, &pan }) { k->setSliderStyle (Slider::LinearHorizontal); k->setTextBoxStyle (Slider::TextBoxRight, false, 62, 19); k->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); k->onValueChange = [this] { apply(); }; k->setDoubleClickReturnValue (true, 0); }
    volume.setRange (-40, 12, 0.5); volume.textFromValueFunction = [] (double v) { return String (v, 1) + " " + tr ("unit.dB"); };
    pan.setRange (-100, 100, 1); pan.textFromValueFunction = [] (double v) { const int n = roundToInt (v); return n == 0 ? tr ("mix.centre") : tr (n < 0 ? "mix.left" : "mix.right") + " " + String (std::abs (n)); };
    refresh(); retranslate(); startTimerHz (25);
}
void MicStrip::refresh()
{
    const auto t = audio.strip (mic); volume.setValue (t.db, dontSendNotification); pan.setValue (t.pan * 100, dontSendNotification); mute.setToggleState (t.mute, dontSendNotification); solo.setToggleState (t.solo, dontSendNotification);
    const int level = audio.denoise (mic); noise.setButtonText (tr ("denoise") + ": " + tr ("denoise.short." + String (level))); noise.setColour (TextButton::buttonColourId, level > 0 ? col::accent.darker (0.7f) : col::line);
}
void MicStrip::retranslate()
{
    mute.setColour (TextButton::buttonOnColourId, col::warn); solo.setColour (TextButton::buttonOnColourId, col::sung); for (auto* k : { &volume, &pan }) { k->setColour (Slider::textBoxTextColourId, col::text); k->setColour (Slider::thumbColourId, col::accent); k->setColour (Slider::trackColourId, col::accent.withAlpha (0.5f)); k->setColour (Slider::backgroundColourId, col::line); k->updateText(); }
    const auto name = tr ("live.input") + " " + String (mic + 1); select.setButtonText (name); volume.setTitle (name + ": " + tr ("mix.volume")); pan.setTitle (name + ": " + tr ("mix.pan")); mute.setTitle (name + ": Mute"); solo.setTitle (name + ": Solo");
    select.setTooltip (tr ("mix.selectTip")); volume.setTooltip (tr ("mix.volume")); pan.setTooltip (tr ("mix.pan")); mute.setTooltip (tr ("mix.muteTip")); solo.setTooltip (tr ("mix.soloTip")); noise.setTooltip (tr ("tip.denoise")); refresh(); repaint();
}
void MicStrip::apply() { audio.setStrip (mic, { (float) volume.getValue(), (float) pan.getValue() / 100, mute.getToggleState(), solo.getToggleState() }); saveStrips (audio, settings); }
void MicStrip::timerCallback()
{
    const auto fall = [] (float& shown, float peak) { const float d = jlimit (-80.0f, 6.0f, vf::gainToDb (peak)); shown = d > shown ? d : jmax (d, shown - 1.6f); }; const float a = in, b = out;
    fall (in, audio.takeInPeak (mic)); fall (out, audio.takeOutPeak (mic)); if (a != in || b != out) repaint (118, 0, 86, getHeight());
}
void MicStrip::paint (Graphics& g)
{
    g.setColour (col::card); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6); g.setFont (Look::font (10)); int y = 10;
    for (const auto& [key, v] : { std::pair { "mix.in", in }, std::pair { "mix.out", out } })
    {
        g.setColour (col::dim); g.drawText (tr (key), 118, y - 2, 28, 12, Justification::centredLeft); const Rectangle<float> r (146.0f, (float) y, 54, 8); g.setColour (col::well); g.fillRoundedRectangle (r, 2);
        const float w = jlimit (0.0f, 1.0f, (v + 60) / 60) * r.getWidth(); if (w > 1) { g.setColour (v > -1 ? col::warn : v > -8 ? col::sung : col::accent); g.fillRoundedRectangle (r.withWidth (w), 2); } y += 17;
    }
}
void MicStrip::resized()
{
    auto r = getLocalBounds().reduced (6, 9); select.setBounds (r.removeFromLeft (106)); r.removeFromLeft (92); noise.setBounds (r.removeFromRight (132)); r.removeFromRight (6); solo.setBounds (r.removeFromRight (30)); r.removeFromRight (3); mute.setBounds (r.removeFromRight (30)); r.removeFromRight (4);
    r = r.expanded (0, 7); volume.setBounds (r.removeFromTop (r.getHeight() / 2)); pan.setBounds (r);
}

//==============================================================================
LiveContent::LiveContent (Processor& p, LiveAudio& a, Settings& s) : audio (a), settings (s), view (p, s, "Live"), panel (a, s)
{
    look.refresh(); setLookAndFeel (&look); Theme::get().addChangeListener (this); Strings::get().addChangeListener (this); noiseButton.onClick = [this] { noiseMenu (0, noiseButton); }; for (Component* c : std::initializer_list<Component*> { &view, &startButton, &settingsButton, &noiseButton, &status }) addAndMakeVisible (c); addChildComponent (sendButton);
    if (audio.canUseTwo()) for (int i = 0; i < 2; ++i) { auto& m = strips[(size_t) i]; m = std::make_unique<MicStrip> (audio, settings, i); m->onSelect = [this, i] { select (i); }; m->onNoise = [this, i] { noiseMenu (i, strips[(size_t) i]->noise); }; addChildComponent (*m); }
    addChildComponent (bothButton); bothButton.onClick = [this] { showBoth (! both); }; both = settings.get ("bothPanels", false); addChildComponent (panel);
    sendButton.onClick = [this] { audio.setSendMuted (! audio.isSendMuted()); settings.set ("sendMuted", audio.isSendMuted()); settings.save(); update(); };
    startButton.onClick = [this] { audio.toggleMain(); }; settingsButton.onClick = [this] { openSettings (! panel.isVisible()); }; panel.onClose = [this] { openSettings (false); }; panel.onReset = [this] { if (onReset) onReset(); }; panel.onQuit = [this] { if (onQuit) onQuit(); };
    status.setFont (Look::font (14)); status.setMinimumHorizontalScale (0.8f); audio.addChangeListener (this); retranslate(); arrange(); setSize (MainView::width, logicalHeight()); startTimer (500);
}
LiveContent::~LiveContent() { Theme::get().removeChangeListener (this); Strings::get().removeChangeListener (this); audio.removeChangeListener (this); setLookAndFeel (nullptr); }
void LiveContent::changeListenerCallback (ChangeBroadcaster* b)
{
    if (b == &audio) { if (strips[0] != nullptr && strips[0]->isVisible() != audio.isTwo()) { arrange(); fitWindow(); } update(); return; }
    look.refresh(); sendLookAndFeelChange(); retranslate(); panel.retranslate(); for (auto& m : strips) if (m != nullptr) m->retranslate(); if (auto* w = findParentComponentOfClass<ResizableWindow>()) w->setBackgroundColour (col::back); repaint();
}
int LiveContent::logicalHeight() const { return barHeight + (audio.isTwo() ? mixHeight : 0) + (isBoth() ? MainView::height / 2 : MainView::height); }
void LiveContent::select (int mic) { selected = mic; both = false; settings.set ("bothPanels", false); arrange(); fitWindow(); }
void LiveContent::showBoth (bool b) { both = b; settings.set ("bothPanels", b); arrange(); fitWindow(); }
// The second panel exists only while there is a second microphone.
void LiveContent::arrange()
{
    const bool two = audio.isTwo(); if (two && viewB == nullptr) { viewB = std::make_unique<MainView> (*audio.processor (1), settings, "Live"); addAndMakeVisible (*viewB); panel.toFront (false); } if (! two) { viewB.reset(); selected = 0; }
    view.setVisible (isBoth() || selected == 0); if (viewB != nullptr) viewB->setVisible (isBoth() || selected == 1);
    for (int i = 0; i < 2; ++i) if (auto& m = strips[(size_t) i]) { m->setVisible (two); m->select.setToggleState (isBoth() || selected == i, dontSendNotification); }
    bothButton.setVisible (two); bothButton.setToggleState (isBoth(), dontSendNotification); noiseButton.setVisible (! two); update(); resized(); repaint();
}
void LiveContent::fitWindow()
{
    auto* w = findParentComponentOfClass<ResizableWindow>(); if (w == nullptr || w->isFullScreen()) return;
    const auto* d = Desktop::getInstance().getDisplays().getDisplayForRect (w->getScreenBounds()); if (d == nullptr) return; const auto area = d->userArea; const double ratio = (double) logicalHeight() / MainView::width;
    const double wanted = isBoth() ? area.getWidth() - 20 : jmin (getWidth(), MainView::width); const int width = (int) jmin (wanted, (area.getHeight() - 50) / ratio); w->setContentComponentSize (width, roundToInt (width * ratio)); w->setBounds (w->getBounds().constrainedWithin (area));
}
void LiveContent::noiseMenu (int mic, Component& at)
{
    PopupMenu m; m.setLookAndFeel (&look); for (int i = 0; i < LiveAudio::noiseLevels; ++i) m.addItem (i + 1, tr ("denoise." + String (i)), true, audio.denoise (mic) == i);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (at), [safe = SafePointer<LiveContent> (this), mic] (int r)
    { if (safe == nullptr || r == 0) return; safe->audio.setDenoise (r - 1, mic); safe->settings.set (mic == 0 ? "denoise" : "denoise2", r - 1); safe->settings.save(); safe->update(); });
}
void LiveContent::openSettings (bool b) { panel.setVisible (b); if (b) { panel.retranslate(); panel.toFront (true); } }
void LiveContent::retranslate() { settingsButton.setButtonText (tr ("live.settings")); bothButton.setButtonText (tr ("mix.both")); bothButton.setTooltip (tr ("mix.bothTip")); update(); }
void LiveContent::update()
{
    using S = LiveAudio::State; const bool two = audio.config().output2.isNotEmpty(), lit = two ? audio.isMonitor() : audio.wanted(); startButton.setButtonText (tr (two ? (lit ? "live.hearOn" : "live.hearOff") : lit ? "live.stop" : "live.start")); startButton.setTooltip (tr (two ? "live.hearTip" : "live.startTip")); startButton.setToggleState (lit, dontSendNotification); String t; Colour c = col::dim;
    switch (audio.status())
    {
        case S::stopped: t = tr ("live.stopped") + ". " + tr ("live.feedback"); break;
        case S::running: t = tr ("live.running") + "   |   " + tr ("live.latency") + ": " + latencyText (audio) + "   |   " + String (roundToInt (audio.activeRate())) + " " + tr ("unit.Hz") + "   |   " + tr ("live.dropouts") + ": " + String (audio.dropouts()); c = col::accent; break;
        case S::waitingInput: t = tr ("live.waitIn"); c = col::sung; break;
        case S::waitingOutput: t = tr ("live.waitOut"); c = col::sung; break;
        case S::error: t = tr ("live.openError") + ": " + audio.errorText() + ". " + tr ("live.micHint"); c = col::warn; break;
    }
    const auto second = audio.secondStatus(); const bool has = audio.config().output2.isNotEmpty(), off = audio.isSendMuted(); if (second == LiveAudio::Second::unavailable) { t = tr ("live.secondMissing") + ": " + audio.config().output2; c = col::sung; }
    else if (audio.isTwo() && audio.status() == S::running)
    {
        for (int i = 0; i < 2; ++i) if (audio.micMissing (i)) { t = tr ("live.input") + " " + String (i + 1) + ": " + tr ("mix.missing"); c = col::sung; }
        if (audio.sameSource()) { t = tr ("mix.same"); c = col::sung; }
    }
    if (audio.streamHearsSecond() && c == col::accent) { t = tr ("live.streamHears"); c = col::sung; }
    for (auto& m : strips) if (m != nullptr) m->refresh();
    if (audio.isCableOnly()) { t = tr (off ? "live.cableOnlyMuted" : "live.cableOnly") + "   " + latencyText (audio); c = col::sung; }
    sendButton.setVisible (has); sendButton.setButtonText (tr (off ? "live.sendOff" : "live.sendOn")); sendButton.setTooltip (tr ("live.sendTip")); sendButton.setColour (TextButton::buttonColourId, off ? col::warn.darker (0.4f) : second == LiveAudio::Second::running ? col::accent.darker (0.7f) : col::line);
    const int level = audio.denoise(); noiseButton.setButtonText (tr ("denoise") + ": " + tr ("denoise.short." + String (level))); noiseButton.setTooltip (tr ("tip.denoise")); noiseButton.setColour (TextButton::buttonColourId, level > 0 ? col::accent.darker (0.7f) : col::line);
    noiseButton.setBounds (has ? 834 : 992, 7, 190, 28); status.setBounds (150, 7, (audio.isTwo() ? (has ? 1032 : 1190) : noiseButton.getX()) - 158, 28); status.setTooltip (t);
    if (status.getText() != t) status.setText (t, dontSendNotification); status.setColour (Label::textColourId, c);
}
void LiveContent::paint (Graphics& g) { g.fillAll (col::back); g.setColour (col::card); g.fillRect (0, 0, getWidth(), roundToInt (barHeight * startButton.getTransform().getScaleFactor()) - 2); }
void LiveContent::resized()
{
    const float s = jmin ((float) getWidth() / MainView::width, (float) getHeight() / logicalHeight()); const auto t = AffineTransform::scale (s); for (Component* c : std::initializer_list<Component*> { &startButton, &settingsButton, &sendButton, &noiseButton, &status, &bothButton, strips[0].get(), strips[1].get() }) if (c != nullptr) c->setTransform (t);
    startButton.setBounds (10, 7, 132, 28); settingsButton.setBounds (1190, 7, 140, 28); sendButton.setBounds (1032, 7, 150, 28); 
    const bool two = audio.isTwo(), pair = isBoth(); const int top = barHeight + (two ? mixHeight : 0); if (two) { strips[0]->setBounds (10, barHeight + 6, 596, 46); strips[1]->setBounds (612, barHeight + 6, 596, 46); bothButton.setBounds (1214, barHeight + 15, 116, 28); }
    for (auto* v : { &view, viewB.get() }) if (v != nullptr) { v->setTransform (AffineTransform::scale (pair ? s / 2 : s)); v->setBounds (pair && v != &view ? MainView::width : 0, pair ? top * 2 : top, MainView::width, MainView::height); }
    const float ps = jmin ((float) getWidth() / MainView::width, (float) getHeight() / (MainView::height + barHeight)); panel.setTransform (AffineTransform::scale (ps)); panel.setBounds (0, 0, roundToInt (getWidth() / ps), roundToInt (getHeight() / ps));
}

LiveWindow::LiveWindow (Processor& p, LiveAudio& a, Settings& s, std::function<void()> oc) : DocumentWindow ("Glosmira", col::back, minimiseButton | closeButton), settings (s), onClose (std::move (oc))
{
    setUsingNativeTitleBar (true); const auto icon = ImageCache::getFromMemory (BinaryData::icon_png, BinaryData::icon_pngSize); setIcon (icon); if (auto* p2 = getPeer()) p2->setIcon (icon); setContentOwned (new LiveContent (p, a, s), true); setResizable (true, false); setResizeLimits (720, 500, 4000, 3000);
    const auto area = Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea; const double ratio = (double) content().logicalHeight() / MainView::width;
    const int w = jlimit (708, jmax (708, area.getWidth()), jmin ((int) settings.get ("windowWidth2", MainView::width), (int) ((area.getHeight() - 40) / ratio))); setContentComponentSize (w, roundToInt (w * ratio)); centreWithSize (getWidth(), getHeight());
}
LiveWindow::~LiveWindow() { if (! content().isBoth()) settings.set ("windowWidth2", getContentComponent()->getWidth()); }
}
