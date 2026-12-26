// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Tests of everything around the engine. Data goes to a private temporary folder.
#include "LiveAudio.h"
#include "LiveWindow.h"
#include <BinaryData.h>
#include <catch_amalgamated.hpp>
#include <iostream>
using namespace vfapp; using namespace juce; using vf::P;
AudioProcessorEditor* Processor::createEditor() { return nullptr; }

static File tempData() { return File (SystemStats::getEnvironmentVariable ("GLOSMIRA_DATA_DIR", {})); }
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }

TEST_CASE ("Translations are complete", "[app]")
{
    const auto en = JSON::parse (String::fromUTF8 (BinaryData::en_json, BinaryData::en_jsonSize)), ru = JSON::parse (String::fromUTF8 (BinaryData::ru_json, BinaryData::ru_jsonSize));
    REQUIRE (en.isObject()); REQUIRE (ru.isObject());
    for (auto& p : en.getDynamicObject()->getProperties()) { CAPTURE (p.name.toString().toStdString()); CHECK (ru.hasProperty (p.name)); CHECK (ru[p.name].toString().isNotEmpty()); }
    CHECK (en.getDynamicObject()->getProperties().size() == ru.getDynamicObject()->getProperties().size());
    for (auto& s : vf::paramSpecs()) { const String k (s.key); if (k[0] == 'b' && CharacterFunctions::isDigit (k[1])) continue; CAPTURE (s.key); CHECK (en.hasProperty (Identifier ("p." + k))); CHECK (en.hasProperty (Identifier ("tip." + k))); }
    Strings::get().setLanguage ("ru"); CHECK (tr ("live.stop") == String::fromUTF8 ("\xd0\xa1\xd1\x82\xd0\xbe\xd0\xbf")); Strings::get().setLanguage ("en"); CHECK (tr ("live.stop") == "Stop");
}

TEST_CASE ("Settings survive corruption", "[app]")
{
    const auto f = tempData().getChildFile ("T.settings"); { Settings s ("T"); s.set ("a", 1); REQUIRE (s.save()); s.set ("a", 2); REQUIRE (s.save()); } CHECK ((int) Settings ("T").get ("a") == 2);
    f.replaceWithText ("{ \"a\": 3, broken"); { Settings s ("T"); CHECK (s.wasRecovered()); CHECK ((int) s.get ("a") == 1); } CHECK (f.withFileExtension (".settings.corrupt").existsAsFile());
    f.withFileExtension (".settings.bak").replaceWithText ("junk"); f.replaceWithText (""); CHECK ((int) Settings ("T").get ("a", 7) == 7);
}

TEST_CASE ("Presets: factory, custom, protection", "[app]")
{
    Processor p; Presets live ("Live"), plug ("Plugin"); for (auto& s : vf::paramSpecs()) CHECK (p.value (s.id) == Catch::Approx (s.def).margin (0.01)); CHECK (! live.isModified (p));
    REQUIRE (live.factory().size() == 40); CHECK (plug.factory().size() == 18);
    { Processor daw (false); CHECK_FALSE (daw.has (P::funOn)); live.loadFactory (daw, 20); CHECK (daw.value (P::funOn) == 0); plug.loadFactory (daw, 1); CHECK_FALSE (plug.isModified (daw)); }
    for (auto& f : live.factory()) CHECK (tr ("preset." + f.id) != "preset." + f.id);
    for (auto& f : live.factory()) for (auto& kv : f.params.getDynamicObject()->getProperties()) { bool known = false; for (auto& s : vf::paramSpecs()) if (kv.name.toString() == s.key) { known = true; CHECK ((float) kv.value >= s.min); CHECK ((float) kv.value <= s.max); } CAPTURE (kv.name.toString().toStdString()); CHECK (known); }
    p.setValue (P::pitchKey, 7); p.setValue (P::inputGain, 5); live.loadFactory (p, 1); CHECK (p.value (P::satOn) == 1); CHECK (p.value (P::pitchKey) == 7); CHECK (p.value (P::inputGain) == Catch::Approx (5).margin (0.01)); CHECK (! live.isModified (p));
    p.setValue (P::compRatio, 9); CHECK (live.isModified (p)); CHECK (live.save (p, "Mine")); CHECK (live.restoreFactory (p)); CHECK (p.value (P::compRatio) == Catch::Approx (4.5).margin (0.01));
    CHECK (live.loadCustom (p, "Mine")); CHECK (p.value (P::compRatio) == Catch::Approx (9).margin (0.01)); CHECK (! live.isModified (p));
    CHECK (live.rename ("Mine", String::fromUTF8 ("\xd0\x9c\xd0\xbe\xd0\xb9"))); CHECK (live.custom().size() == 1); CHECK (live.copyToOtherApp (live.custom()[0])); CHECK (plug.custom().size() == 1);
    const auto ex = tempData().getChildFile ("x.glospreset"); CHECK (live.exportTo (live.custom()[0], ex)); CHECK (live.importFrom (ex) == "x"); CHECK (live.importFrom (ex) == "x 2");
    for (auto bad : { "", "../x", "a/b", "CON", "x.", " a" }) CHECK (! live.save (p, bad));
    tempData().getChildFile ("bad.glospreset").replaceWithText ("{\"format\":\"GlosmiraPreset\",\"params\":{\"compRatio\":1e99,\"b1Q\":\"zz\"}}"); const auto n = live.importFrom (tempData().getChildFile ("bad.glospreset")); REQUIRE (n.isNotEmpty()); CHECK (live.loadCustom (p, n)); CHECK (p.value (P::compRatio) <= 20);
    Presets::loadNeutral (p); CHECK (! live.isModified (p)); CHECK (p.value (P::pitchOn) == 0);
}

TEST_CASE ("Drift bridge: different clocks, no dropouts, bounded delay", "[app]")
{
    struct Case { double in, out, ppm; int inB, outB; };
    for (auto c : { Case { 48000, 48000, 150, 480, 480 }, Case { 48000, 48000, -150, 480, 480 }, Case { 48000, 44100, 100, 480, 441 }, Case { 44100, 48000, -100, 441, 480 }, Case { 48000, 48000, 60, 144, 1024 }, Case { 96000, 48000, 80, 960, 480 } })
    {
        DriftBridge b; b.prepare (c.in, c.out, c.inB, c.outB); Random rnd (1); const double sec = 240; double nextIn = 0, nextOut = 0.003, ph = 0; std::vector<float> x ((size_t) c.inB), y ((size_t) c.outB), tail; const double trueIn = c.in * (1 + c.ppm * 1e-6);
        for (int64 ni = 0, no = 0; nextOut < sec;)
        {
            if (nextIn <= nextOut) { for (auto& v : x) { v = 0.5f * (float) std::sin (ph); ph += 2 * vf::kPi * 440 / trueIn; } b.push (x.data(), c.inB, nextIn); ++ni; nextIn = (double) ni * c.inB / trueIn + rnd.nextDouble() * 0.0008; }
            else { b.pull (y.data(), c.outB, nextOut); if (nextOut > sec - 2) tail.insert (tail.end(), y.begin(), y.end()); ++no; nextOut = 0.003 + (double) no * c.outB / c.out + rnd.nextDouble() * 0.0008; }
        }
        // residual of a least-squares 440 Hz fit over short windows = noise + clicks
        double worst = 0; const size_t w = (size_t) (c.out * 0.05); for (size_t s = 0; s + w < tail.size(); s += w) { double ss = 0, cc = 0, sc = 0, xs = 0, xc = 0, e = 0; for (size_t i = 0; i < w; ++i) { const double a = 2 * vf::kPi * 440 * (double) i / c.out, si = std::sin (a), co = std::cos (a), v = tail[s + i]; ss += si * si; cc += co * co; sc += si * co; xs += v * si; xc += v * co; e += v * v; } const double d = ss * cc - sc * sc, A = (xs * cc - xc * sc) / d, B = (xc * ss - xs * sc) / d; worst = jmax (worst, (e - A * xs - B * xc) / e); }
        CAPTURE (c.in, c.out, c.ppm, c.inB, c.outB, b.bufferedMs(), 10 * std::log10 (worst)); CHECK (b.dropoutCount() == 0); CHECK (10 * std::log10 (worst) < -45); CHECK (b.bufferedMs() < 1000.0 * (c.inB / c.in + c.outB / c.out) + 8);
    }
}

TEST_CASE ("Built plug-in in a host: audio, automation, latency, state", "[vst3]")
{
    VST3PluginFormat fmt; OwnedArray<PluginDescription> found; fmt.findAllTypesForFile (found, VF_VST3_PATH); REQUIRE (found.size() == 1); String err;
    const auto make = [&] { auto i = fmt.createInstanceFromDescription (*found[0], 48000, 256, err); REQUIRE (i != nullptr); i->enableAllBuses(); i->prepareToPlay (48000, 256); return i; }; auto a = make();
    CHECK (a->getLatencySamples() == 1440 + 72); const auto par = [] (AudioPluginInstance& i, const String& n) { for (auto* q : i.getParameters()) if (q->getName (64) == n) return q; return (AudioProcessorParameter*) nullptr; };
    REQUIRE (par (*a, "Correction Amount") != nullptr); for (auto* q : a->getParameters()) CHECK_FALSE (q->getName (64).startsWith ("Fun")); CHECK (par (*a, "Correction Amount")->isAutomatable());
    AudioBuffer<float> b (2, 256); MidiBuffer m; double ph = 0; const auto level = [&] (AudioPluginInstance& i, int blocks, bool sweep) { double e = 0; for (int k = 0; k < blocks; ++k) { for (int s = 0; s < 256; ++s) { ph += 2 * vf::kPi * 300 / 48000; b.setSample (0, s, 0.1f * (float) std::sin (ph)); b.setSample (1, s, b.getSample (0, s)); } if (sweep) for (auto* q : i.getParameters()) if (q->isAutomatable() && q->getName (64) != "Bypass") q->setValue (0.5f + 0.5f * (float) std::sin (k * 0.1 + q->getParameterIndex())); i.processBlock (b, m); e = b.getRMSLevel (0, 0, 256); REQUIRE (std::isfinite (e)); } return e; };
    const double base = level (*a, 40, false); par (*a, "Output Gain")->setValue (0.75f); CHECK (level (*a, 40, false) / base == Catch::Approx (vf::dbToGain (12)).epsilon (0.02)); level (*a, 400, true);
    MemoryBlock st; a->getStateInformation (st); auto c = make(); c->setStateInformation (st.getData(), (int) st.getSize()); for (int i = 0; i < a->getParameters().size(); ++i) { CAPTURE (a->getParameters()[i]->getName (64).toStdString()); CHECK (c->getParameters()[i]->getCurrentValueAsText() == a->getParameters()[i]->getCurrentValueAsText()); }
    c->setStateInformation ("garbage", 7); level (*c, 4, false);
}

TEST_CASE ("Interface renders in both languages", "[ui]")
{
    Processor p; Settings s ("Live"); LiveAudio au (p); Presets ("Live").loadFactory (p, 1); p.prepareToPlay (48000, 512); p.setValue (P::b2Auto, 1); p.setValue (P::b2Gain, -9); p.setValue (P::b2Thr, -34); p.setValue (P::b2Freq, 250); p.setValue (P::pitchKey, 9); p.setValue (P::pitchScale, 1); p.setValue (P::harmOn, 1); p.setValue (P::harm2, 5);
    std::vector<float> l (48000 * 3), r; double ph = 0; for (size_t i = 0; i < l.size(); ++i) { const double t = (double) i / 48000; ph += 2 * vf::kPi * 440 * std::pow (2.0, (57.3 + (t > 1.5 ? 3 : 0) + 0.3 * std::sin (34 * t) - 69) / 12) / 48000; l[i] = 0.12f * (float) (std::sin (ph) + 0.6 * std::sin (2 * ph) + 0.4 * std::sin (3 * ph)); } r = l;
    for (auto lang : { "en", "ru" })
    {
        s.set ("language", lang); Strings::get().setLanguage (lang); LiveContent c (p, au, s); c.setVisible (true); for (size_t i = 0; i + 1200 <= l.size(); i += 1200) { auto x = l, y = r; p.processStereo (x.data() + i, y.data() + i, 1200, 0); pump (20); }
        const auto shot = [&] (const String& n) { const auto f = File (VF_SHOT_DIR).getChildFile (n + ".png"); f.getParentDirectory().createDirectory(); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f), o); CHECK (f.getSize() > 20000); };
        shot ("main_" + String (lang)); c.openSettings (true); shot ("settings_" + String (lang));
    }
    { Processor daw (false); Settings ps ("Plugin"); ps.set ("language", "ru"); MainView v (daw, ps, "Plugin"); CHECK (v.getWidth() == MainView::pluginWidth); const auto f = File (VF_SHOT_DIR).getChildFile ("plugin_ru.png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds()), o); }
    Strings::get().setLanguage ("en");
}

TEST_CASE ("The i button shows version, licence and warranty", "[ui]")
{
    for (const String lang : { "en", "ru" })
    {
        Processor daw (false); Settings ps ("Plugin"); ps.set ("language", lang); MainView v (daw, ps, "Plugin"); Strings::get().setLanguage (lang); v.addToDesktop (0); v.setVisible (true); pump (50);
        for (auto* c : v.getChildren()) if (auto* b = dynamic_cast<TextButton*> (c)) if (b->getButtonText() == "i") b->onClick();
        pump (100); AlertWindow* w = nullptr;
        const std::function<void (Component&)> look = [&] (Component& c) { if (auto* x = dynamic_cast<AlertWindow*> (&c)) w = x; for (auto* k : c.getChildren()) look (*k); };
        for (int i = 0; i < Desktop::getInstance().getNumComponents(); ++i) look (*Desktop::getInstance().getComponent (i));
        REQUIRE (w != nullptr); CHECK (w->getName().startsWith ("Glosmira 1")); CHECK (tr ("about.text").contains ("AGPL")); CHECK (tr ("about.text").contains ("Steinberg Media Technologies GmbH"));
        const auto f = File (VF_SHOT_DIR).getChildFile ("about_" + lang + ".png"); f.deleteFile(); { FileOutputStream o (f); PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), o); } CHECK (f.getSize() > 5000);
        w->exitModalState (0); pump (100);
    }
    Strings::get().setLanguage ("en");
}

TEST_CASE ("Noise suppression: levels, delay, block sizes", "[denoise]")
{
    // A vowel-like tone in noise, then noise alone.
    const auto make = [] (double fs, bool voiceOn) { Random r (7); std::vector<float> x ((size_t) (fs * 6)); double ph = 0; float lp = 0;
        for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / fs; ph += 2 * vf::kPi * (150 + 12 * std::sin (5 * t)) / fs; double v = 0; for (int h = 1; h < 20; ++h) v += std::sin (h * ph) / h; lp += 0.5f * (r.nextFloat() - 0.5f - lp); x[i] = 0.02f * lp + (voiceOn && t > 1 && t < 4 ? 0.08f * (float) (v * (0.6 + 0.4 * std::sin (18 * t))) : 0.0f); } return x; };
    const auto rms = [] (const std::vector<float>& x, double fs, double a, double b) { double s = 0; for (auto i = (size_t) (a * fs); i < (size_t) (b * fs); ++i) s += x[i] * x[i]; return vf::gainToDb ((float) std::sqrt (s / ((b - a) * fs))); };
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (int block : { 64, 441, 480, 1920 })
    {
        CAPTURE (fs, block); float before = 0; const auto src = make (fs, true);
        for (int level = 0; level < Denoiser::levels; ++level)
        {
            if (level != 0 && level != 4 && (block != 480 || fs != 48000)) continue;
            CAPTURE (level); Denoiser d; d.prepare (fs, block); d.setLevel (level); auto x = src; for (size_t i = 0; i < x.size(); i += (size_t) block) d.process (x.data() + i, (int) jmin ((size_t) block, x.size() - i));
            bool finite = true; for (float v : x) finite = finite && std::isfinite (v); CHECK (finite); const float left = rms (x, fs, 5, 5.9) - rms (src, fs, 5, 5.9);
            if (level == 0) { CHECK (x == src); CHECK (d.latencyMs() == 0); } else { CHECK (left < before - 3); CHECK (d.latencyMs() >= 20); CHECK (d.latencyMs() < 32); CHECK (std::abs (rms (x, fs, 1.5, 3.8) - rms (src, fs, 1.5, 3.8)) < 3); }
            before = left;
        }
    }
    {   // key strokes in silence: short bursts of filtered noise, loud as speech
        Random r (3); std::vector<float> k (48000 * 8); for (size_t at = 24000; at + 9000 < k.size(); at += (size_t) (6000 + r.nextInt (5000))) { float lp = 0; for (size_t i = 0; i < 2400; ++i) { lp += 0.25f * (r.nextFloat() - 0.5f - lp); k[at + i] = 1.2f * lp * std::exp (-(float) i / 500.0f); } }
        Denoiser m; m.prepare (48000, 480); m.setLevel (4); auto y = k; for (size_t i = 0; i < y.size(); i += 480) m.process (y.data() + i, 480); CHECK (rms (y, 48000, 1, 7.9) < rms (k, 48000, 1, 7.9) - 30);
    }
    Denoiser d; d.prepare (48000, 480); auto x = make (48000, true); float jump = 0, last = 0;            // switching while running
    for (size_t i = 0; i + 480 <= x.size(); i += 480) { d.setLevel ((int) (i / 48000) % 5); d.process (x.data() + i, 480); for (size_t k = i; k < i + 480; ++k) { jump = jmax (jump, std::abs (x[k] - last)); last = x[k]; } } CHECK (jump < 0.25f);
}

TEST_CASE ("Colour themes", "[ui]")
{
    Processor p; Settings s ("Live"); LiveAudio au (p); s.set ("language", "ru"); s.set ("theme", "lilac"); { LiveContent c (p, au, s); c.setVisible (true); CHECK (Theme::get().current() == "lilac"); au.setDenoise (2);
    for (auto& id : Theme::all()) { Theme::get().set (id); pump (30); CHECK (s.get ("theme").toString() == id); CHECK (c.findColour (TextButton::buttonOnColourId) == Theme::sample (id)); const auto f = File (VF_SHOT_DIR).getChildFile ("theme_" + id + ".png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f), o);
        CHECK (col::text.getPerceivedBrightness() - col::card.getPerceivedBrightness() > 0.5f); CHECK (col::dim.getPerceivedBrightness() - col::card.getPerceivedBrightness() > 0.3f); }
    au.setDenoise (0); } Theme::get().set ("mint"); s.set ("theme", "mint"); s.save(); Strings::get().setLanguage ("en");
}

TEST_CASE ("Real devices, output muted", "[hardware]")
{
    Processor p; p.setValue (P::latencyMode, 1); p.setValue (P::pitchOn, 1); LiveAudio a (p); a.setMuted (true);
    for (String d : { "shared", "lowlatency", "exclusive", "shared" })
    {
        LiveAudio::Config c; c.driver = d; a.setConfig (c); std::cout << "\n[" << d << "] inputs: " << a.devices (true).joinIntoString (", ") << " | outputs: " << a.devices (false).joinIntoString (", ") << "\n"; if (a.devices (true).isEmpty()) { WARN ("no microphone"); return; }
        a.start(); pump (d == "exclusive" ? 2500 : 6000); std::cout << "  state " << (int) a.status() << " " << a.errorText() << " rate " << a.activeRate() << " buffer " << a.activeBuffer() << " latency " << a.latencyMs() << " ms, dropouts " << a.dropouts() << ", mic peak " << vf::gainToDb (p.engine.telemetry.inPeak.exchange (0)) << " dB\n";
        if (d != "exclusive") { CHECK (a.status() == LiveAudio::State::running); CHECK (a.dropouts() <= 1); } a.stop();
    }
    LiveAudio::Config gone; gone.input = "Unplugged microphone"; a.setConfig (gone); a.start(); pump (600); CHECK (a.status() == LiveAudio::State::waitingInput); a.setConfig ({}); pump (1500); CHECK (a.status() == LiveAudio::State::running); a.stop();
}

TEST_CASE ("Soak: minutes on real devices, output muted", "[.soak]")
{
    Processor p; Presets ("Live").loadFactory (p, 1); LiveAudio a (p); a.setMuted (true); a.start(); const int minutes = SystemStats::getEnvironmentVariable ("VF_SOAK_MINUTES", "5").getIntValue(); REQUIRE (a.status() == LiveAudio::State::running);
    for (int m = 0; m < minutes; ++m) { for (int i = 0; i < 60; ++i) { pump (1000); Presets ("Live").loadFactory (p, i % 5); } std::cout << "minute " << m + 1 << ": dropouts " << a.dropouts() << ", latency " << a.latencyMs() << " ms" << std::endl; }
    CHECK (a.status() == LiveAudio::State::running); CHECK (a.dropouts() == 0);
}

TEST_CASE ("Second output, everything silent", "[second]")
{
    Processor p; LiveAudio a (p); a.setMuted (true); LiveAudio::Config c; a.setConfig (c); a.start(); pump (800); REQUIRE (a.status() == LiveAudio::State::running); CHECK (a.secondStatus() == LiveAudio::Second::off);
    c.output2 = "Unplugged cable"; a.setConfig (c); pump (3000); CHECK (a.status() == LiveAudio::State::running); CHECK (a.secondStatus() == LiveAudio::Second::unavailable);
    const auto names = a.secondDevices(); int working = 0;
    for (auto& n : names) { c.output2 = n; a.setConfig (c); pump (4000); std::cout << n << ": second " << (int) a.secondStatus() << ", main dropouts " << a.dropouts() << ", sent peak " << vf::gainToDb (a.takeSendPeak()) << " dB\n"; working += a.secondStatus() == LiveAudio::Second::running; CHECK (a.status() == LiveAudio::State::running); CHECK (a.dropouts() == 0); }
    CHECK (working >= names.size() - 1);        // the main output itself is refused
    a.takeSendPeak(); pump (500); const float live = a.takeSendPeak(); a.setSendMuted (true); pump (200); a.takeSendPeak(); pump (500); CHECK (a.takeSendPeak() == 0.0f); a.setSendMuted (false); pump (500); std::cout << "mic peak before mute " << live << "\n"; if (live > 0) CHECK (a.takeSendPeak() > 0);
}

TEST_CASE ("A chosen second output runs without Start", "[second]")
{
    Processor p; LiveAudio a (p); a.setMuted (true); a.keepSending(); CHECK_FALSE (a.wanted());
    LiveAudio::Config c; String used; for (auto& n : a.secondDevices())
    {
        c.output2 = n; a.setConfig (c); a.keepSending(); pump (2500); CHECK (a.status() == LiveAudio::State::running); if (a.secondStatus() == LiveAudio::Second::running) { used = n; break; }
    }
    REQUIRE (used.isNotEmpty()); CHECK_FALSE (a.isMonitor()); a.takeSendPeak(); pump (500); const float quiet = a.takeSendPeak(); std::cout << used << ": sent while not hearing myself " << quiet << "\n"; CHECK (quiet > 0);
    a.toggleMain(); CHECK (a.isMonitor()); a.toggleMain(); CHECK_FALSE (a.isMonitor()); pump (300); CHECK (a.wanted()); CHECK (a.secondStatus() == LiveAudio::Second::running);
    a.setSendMuted (true); pump (300); a.takeSendPeak(); pump (300); CHECK (a.takeSendPeak() == 0.0f); CHECK (a.wanted());
    c.output2 = {}; a.setConfig (c); a.keepSending(); CHECK_FALSE (a.wanted()); CHECK (a.isMonitor()); a.toggleMain(); CHECK (a.wanted()); a.toggleMain(); CHECK_FALSE (a.wanted());
}

TEST_CASE ("Losing the main output keeps the voice going to the second one", "[second]")
{
    Processor p; LiveAudio a (p); a.setMuted (true); String cable; for (auto& n : a.secondDevices()) if (cable.isEmpty() || n.containsIgnoreCase ("CABLE Input")) cable = n;
    String main; for (auto& n : a.devices (false)) if (n != cable && ! n.containsIgnoreCase ("CABLE") && ! n.containsIgnoreCase ("2nd output")) main = n; REQUIRE (main.isNotEmpty());
    LiveAudio::Config c; c.output = main; c.output2 = cable; a.setConfig (c); a.keepSending(); pump (2500); REQUIRE (a.status() == LiveAudio::State::running); CHECK_FALSE (a.isCableOnly()); CHECK (a.secondStatus() == LiveAudio::Second::running);
    const auto sends = [&a] { a.takeSendPeak(); pump (800); return a.takeSendPeak(); };
    a.pretendUnplugged (main); double gap = Time::getMillisecondCounterHiRes(); while (! a.isCableOnly() && Time::getMillisecondCounterHiRes() - gap < 5000) pump (20); gap = Time::getMillisecondCounterHiRes() - gap;
    CHECK (a.isCableOnly()); CHECK (a.status() == LiveAudio::State::running); CHECK (a.secondStatus() == LiveAudio::Second::running); const float s1 = sends(); CHECK (s1 > 0);
    pump (3000); CHECK (a.isCableOnly()); CHECK (a.dropouts() == 0); a.setSendMuted (true); pump (300); CHECK (sends() == 0.0f); a.setSendMuted (false); pump (300);
    a.pretendUnplugged ({}); pump (4500); CHECK_FALSE (a.isCableOnly()); CHECK (a.status() == LiveAudio::State::running); CHECK (a.secondStatus() == LiveAudio::Second::running); const float s2 = sends(); CHECK (s2 > 0); CHECK (a.dropouts() == 0);
    std::cout << main << " unplugged: switched after " << gap << " ms, sent " << s1 << ", after return " << s2 << "\n";
    c.output = "Never existed"; a.setConfig (c); pump (1500); CHECK (a.isCableOnly()); c.output2 = {}; a.setConfig (c); pump (500); CHECK (a.status() == LiveAudio::State::waitingOutput);
}

TEST_CASE ("Every rate and buffer on offer really runs", "[choices]")
{
    Processor p; p.setValue (P::latencyMode, 1); LiveAudio a (p); a.setMuted (true); a.queryChoices(); CHECK (a.rates().size() >= 6); CHECK (a.buffers().size() >= 3); const auto rates = a.rates();
    const auto tryIt = [&a] (double r, int b) { LiveAudio::Config c; c.rate = r; c.buffer = b; a.setConfig (c); a.start(); pump (2200);
        std::cout << r << " Hz, asked " << b << ", got " << a.activeRate() << "/" << a.activeBuffer() << " = " << 1000.0 * a.activeBuffer() / a.activeRate() << " ms, latency " << a.latencyMs() << ", dropouts " << a.dropouts() << std::endl;
        CAPTURE (r, b); CHECK (a.status() == LiveAudio::State::running); CHECK (a.activeRate() == r); if (b > 0) CHECK (a.activeBuffer() == b); CHECK (a.dropouts() == 0); };
    for (double r : rates) tryIt (r, 0);
    for (double r : { 48000.0, 192000.0 }) { tryIt (r, 0); const auto sizes = a.buffers(); for (int b : sizes) tryIt (r, b); }
}

TEST_CASE ("Print what each device offers, without opening it", "[.limits]")
{
    for (auto m : { WASAPIDeviceMode::shared, WASAPIDeviceMode::sharedLowLatency, WASAPIDeviceMode::exclusive })
    {
        std::unique_ptr<AudioIODeviceType> t (AudioIODeviceType::createAudioIODeviceType_WASAPI (m)); t->scanForDevices(); std::cout << "\n== " << t->getTypeName() << "\n";
        for (bool in : { true, false }) for (auto& n : t->getDeviceNames (in)) if (std::unique_ptr<AudioIODevice> d (in ? t->createDevice ({}, n) : t->createDevice (n, {})); d != nullptr)
        {
            std::cout << (in ? "in  " : "out ") << n << " | rates"; for (auto r : d->getAvailableSampleRates()) std::cout << " " << r; std::cout << " | default " << d->getDefaultBufferSize() << " | sizes"; int k = 0; for (auto b : d->getAvailableBufferSizes()) if (k++ < 8) std::cout << " " << b; std::cout << std::endl;
        }
    }
    if (std::unique_ptr<AudioIODeviceType> t (AudioIODeviceType::createAudioIODeviceType_ASIO()); t != nullptr) { t->scanForDevices(); std::cout << "\n== ASIO drivers: " << t->getDeviceNames().joinIntoString (", ") << std::endl; }
}

TEST_CASE ("Fast microphone: exclusive input, shared output", "[fastmic]")
{
    Processor p; p.setValue (P::latencyMode, 1); LiveAudio a (p); a.setMuted (true); double normal = 0;
    const auto tryIt = [&a] (const String& d, double ms, int time) { LiveAudio::Config c; c.driver = d; if (ms > 0) c.buffer = roundToInt (a.activeRate() * ms / 1000); a.setConfig (c); a.start(); pump (time);
        std::cout << d << " asked " << ms << " ms: state " << (int) a.status() << " " << a.errorText() << ", buffer " << 1000.0 * a.activeBuffer() / jmax (1.0, a.activeRate()) << " ms, latency " << a.latencyMs() << ", dropouts " << a.dropouts() << std::endl; CAPTURE (d, ms); CHECK (a.status() == LiveAudio::State::running); CHECK (a.dropouts() == 0); return a.latencyMs(); };
    normal = tryIt ("shared", 0, 4000); const double fast = tryIt ("fastmic", 0, 20000); CHECK (fast < normal - 3); CHECK (1000.0 * a.activeBuffer() / a.activeRate() < 4.5);
    for (double ms : { 4.0, 5.0, 7.0 }) tryIt ("fastmic", ms, 4000);
    String cable; for (auto& n : a.secondDevices()) if (n.containsIgnoreCase ("CABLE Input")) cable = n;
    if (cable.isNotEmpty())
    {
        LiveAudio::Config c; c.driver = "fastmic"; c.output2 = cable; a.setConfig (c); pump (5000); std::cout << "with cable: you " << a.latencyMs() << ", others " << a.sendLatencyMs() << ", dropouts " << a.dropouts() << std::endl; CHECK (a.secondStatus() == LiveAudio::Second::running); CHECK (a.dropouts() == 0); a.takeSendPeak(); pump (500); CHECK (a.takeSendPeak() > 0);
        c.output = "Unplugged headphones"; a.setConfig (c); pump (3000); CHECK (a.isCableOnly()); CHECK (a.dropouts() == 0); a.takeSendPeak(); pump (500); CHECK (a.takeSendPeak() > 0);
    }
    { LiveAudio::Config c; a.setConfig (c); } p.setValue (P::latencyMode, 2); const double plain = tryIt ("shared", 0, 3000), least = tryIt ("fastmic", 0, 3000); std::cout << "no correction: shared " << plain << ", fast microphone " << least << std::endl; CHECK (plain < normal - 10); CHECK (least < plain - 3); p.setValue (P::latencyMode, 1);
    CHECK (std::abs (tryIt ("shared", 0, 4000) - normal) < 6);
}

int main (int argc, char* argv[])
{
    const auto dir = File::createTempFile ("vftest"); dir.createDirectory(); File (VF_SHOT_DIR).createDirectory(); _putenv_s ("GLOSMIRA_DATA_DIR", dir.getFullPathName().toRawUTF8());
    int r; { ScopedJuceInitialiser_GUI gui; r = Catch::Session().run (argc, argv); } dir.deleteRecursively(); return r;
}

// Uses the virtual cable as the microphone, so it also works while another program holds the real one.
TEST_CASE ("Noise suppression on running devices, output muted", "[denoisecable]")
{
    Processor p; p.setValue (P::latencyMode, 1); LiveAudio a (p); a.setMuted (true); LiveAudio::Config c; for (auto& n : a.devices (true)) if (n.contains ("CABLE Output")) c.input = n;
    if (c.input.isEmpty()) { WARN ("no virtual cable"); return; }
    for (double rate : { 48000.0, 44100.0, 192000.0 })
    {
        c.rate = rate; a.setDenoise (0); a.setConfig (c); a.start(); pump (2500); REQUIRE (a.status() == LiveAudio::State::running); const double plain = a.latencyMs(); const int before = a.dropouts();
        for (int l : { 1, 2, 3, 4 }) { a.setDenoise (l); pump (1200); } const double extra = a.latencyMs() - plain; a.setDenoise (5); CHECK (a.denoise() == 4);      // a level saved by an older version
        std::cout << rate << " Hz, buffer " << a.activeBuffer() << ": " << plain << " ms, noise suppression adds " << extra << " ms, new dropouts " << a.dropouts() - before << std::endl; CHECK (a.dropouts() == before); CHECK (extra > 12); CHECK (extra < 40); a.stop();
    }
}

// Loads every custom preset of the folder named in VF_PRESETS.
TEST_CASE ("Outside preset files load", "[.presetfiles]")
{
    const File dir (SystemStats::getEnvironmentVariable ("VF_PRESETS", {})); REQUIRE (dir.isDirectory());
    for (auto& f : dir.findChildFiles (File::findFiles, false, "*.glospreset"))
    {
        Processor p; Presets l ("Live"); const auto n = l.importFrom (f); REQUIRE (n.isNotEmpty()); REQUIRE (l.loadCustom (p, n)); const auto v = JSON::parse (f)["params"];
        for (auto& s : vf::paramSpecs()) if (v.hasProperty (s.key)) { CAPTURE (s.key); CHECK (std::abs (p.value (s.id) - (float) v[Identifier (s.key)]) < 0.01f * jmax (1.0f, std::abs (p.value (s.id)))); } std::cout << n << " loaded\n";
    }
}
