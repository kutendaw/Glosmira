// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Two microphones, on made-up devices: every channel carries its own tone, so mixing them up would show.
#include "LiveAudio.h"
#include "LiveWindow.h"
#include <catch_amalgamated.hpp>
#include <iostream>
#include <mutex>
#include <thread>
#include <process.h>
using namespace vfapp; using namespace juce; using vf::P;
void preciseSleep (double ms);      // PreciseSleep.cpp
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static constexpr double tones[] = { 300, 700, 1500, 3100 };
static std::vector<float> heardL, heardR; static std::mutex heardLock; static std::atomic<float> toneLevel { 0.1f };
static std::atomic<bool> gone[2] {}; static std::atomic<int> opened { 0 }; static std::atomic<double> worstLate { 0 };   // ms, how late a fake device ever called back

struct FakeDevice : AudioIODevice, private Thread
{
    FakeDevice (const String& n, int inputs, int first, bool out) : AudioIODevice (n, "Fake"), Thread ("fake"), ins (inputs), firstTone (first), hasOut (out) { ++opened; }
    ~FakeDevice() override { close(); --opened; }
    StringArray getOutputChannelNames() override { return hasOut ? StringArray { "L", "R" } : StringArray(); }
    StringArray getInputChannelNames() override { StringArray r; for (int i = 0; i < ins; ++i) r.add ("In " + String (i + 1)); return r; }
    Array<double> getAvailableSampleRates() override { return { 48000.0 }; } Array<int> getAvailableBufferSizes() override { return { 128, 256, 480 }; } int getDefaultBufferSize() override { return 256; }
    String open (const BigInteger& i, const BigInteger& o, double, int b) override { active = i; activeOut = o; if (b > 0) block = b; if (! hasOut && gone[firstTone]) return "gone"; isUp = true; return {}; }
    void close() override { stop(); isUp = false; } bool isOpen() override { return isUp; }
    void start (AudioIODeviceCallback* c) override { cb = c; c->audioDeviceAboutToStart (this); startThread (Priority::highest); }
    void stop() override { stopThread (2000); cb = nullptr; }
    bool isPlaying() override { return isThreadRunning(); } String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return block; } double getCurrentSampleRate() override { return 48000; } int getCurrentBitDepth() override { return 24; }
    BigInteger getActiveOutputChannels() const override { return activeOut; } BigInteger getActiveInputChannels() const override { return active; } int getOutputLatencyInSamples() override { return block; } int getInputLatencyInSamples() override { return block; }
    void run() override
    {
        const auto t0 = Time::getMillisecondCounterHiRes(); int64 at = 0;
        while (! threadShouldExit())
        {
            if (! hasOut && gone[firstTone]) return;            // unplugged: the callbacks simply end
            if (const double late = Time::getMillisecondCounterHiRes() - t0 - at / 48.0; late > worstLate) worstLate = late;
            std::vector<std::vector<float>> x, y (2, std::vector<float> ((size_t) block)); std::vector<const float*> px; std::vector<float*> py { y[0].data(), y[1].data() };
            for (int c = 0; c < ins; ++c) if (active[c]) { auto& v = x.emplace_back ((size_t) block); for (int i = 0; i < block; ++i) v[(size_t) i] = toneLevel * (float) std::sin (2 * vf::kPi * std::fmod (tones[firstTone + c] * (double) (at + i) / 48000, 1.0)); }
            for (auto& v : x) px.push_back (v.data()); cb->audioDeviceIOCallbackWithContext (px.data(), (int) px.size(), py.data(), hasOut ? 2 : 0, block, {});
            if (hasOut) { const std::scoped_lock l (heardLock); heardL.insert (heardL.end(), y[0].begin(), y[0].end()); heardR.insert (heardR.end(), y[1].begin(), y[1].end()); }
            at += block; const double wait = t0 + at / 48.0 - Time::getMillisecondCounterHiRes(); if (wait > 0) preciseSleep (wait);
        }
    }
    int ins, firstTone, block = 256; bool hasOut, isUp = false; BigInteger active, activeOut; AudioIODeviceCallback* cb = nullptr;
};
// A cable: 0 works, 1 refuses to open, 2 opens but never plays.
static std::atomic<int> cableMode { 0 };
struct FakeCable : FakeDevice { using FakeDevice::FakeDevice; String open (const BigInteger& i, const BigInteger& o, double r, int b) override { return cableMode == 1 ? String ("busy") : FakeDevice::open (i, o, r, b); } void start (AudioIODeviceCallback* c) override { if (cableMode != 2) FakeDevice::start (c); } };
struct FakeCableType : AudioIODeviceType
{
    explicit FakeCableType (bool o) : AudioIODeviceType ("Fake"), own (o) {} bool own; void scanForDevices() override {} int getDefaultDeviceIndex (bool) const override { return 0; } int getIndexOfDevice (AudioIODevice*, bool) const override { return 0; } bool hasSeparateInputsAndOutputs() const override { return true; }
    StringArray getDeviceNames (bool in) const override { return in ? StringArray() : StringArray { "CABLE Fake" }; } AudioIODevice* createDevice (const String& o, const String&) override { return own ? new FakeCable (o, 0, 0, true) : new FakeDevice (o, 0, 0, true); }
};
struct FakeType : AudioIODeviceType
{
    explicit FakeType (bool a) : AudioIODeviceType ("Fake"), asio (a) {} bool asio;
    void scanForDevices() override {} int getDefaultDeviceIndex (bool) const override { return 0; } int getIndexOfDevice (AudioIODevice*, bool) const override { return 0; } bool hasSeparateInputsAndOutputs() const override { return ! asio; }
    StringArray getDeviceNames (bool in) const override { if (asio) return { "Card" }; if (! in) return { "Phones" }; StringArray r; if (! gone[0]) r.add ("Mic A"); if (! gone[1]) r.add ("Mic B"); return r; }
    AudioIODevice* createDevice (const String& o, const String& i) override { if (asio) return new FakeDevice ("Card", 4, 0, true); return o.isNotEmpty() ? new FakeDevice (o, 0, 0, true) : new FakeDevice (i, 2, i == "Mic B" ? 1 : 0, false); }
};
// Average over 50 ms windows: the bridge between two clocks bends the pitch by a few cents, one long window would miss the tone.
static float level (const std::vector<float>& x, double f)
{
    const size_t w = 2400; double sum = 0; int count = 0;
    for (size_t at = 0; at + w <= x.size(); at += w, ++count) { double re = 0, im = 0; for (size_t i = 0; i < w; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * vf::kPi * (double) i / (double) w), a = 2 * vf::kPi * f * (double) i / 48000; re += h * x[at + i] * std::cos (a); im += h * x[at + i] * std::sin (a); } sum += 16 * (re * re + im * im) / (double) (w * w); }
    return count == 0 ? -140.0f : vf::gainToDb ((float) std::sqrt (sum / count));
}
static void listen (int ms = 500) { pump (250); { const std::scoped_lock l (heardLock); heardL.clear(); heardR.clear(); } pump (ms); }
static std::array<float, 4> hear (bool right = false) { const std::scoped_lock l (heardLock); std::array<float, 4> r; for (size_t i = 0; i < 4; ++i) r[i] = level (right ? heardR : heardL, tones[i]); return r; }
static void plain (Processor& p) { p.setValue (P::latencyMode, 2); p.setValue (P::pitchOn, 0); }
static float worstStep() { const std::scoped_lock l (heardLock); float w = 0; for (size_t i = 1; i < heardL.size(); ++i) w = jmax (w, std::abs (heardL[i] - heardL[i - 1])); return w; }

TEST_CASE ("Two channels of one duplex device: separate chains, one mix", "[dual]")
{
    Processor p, q; plain (p); plain (q); LiveAudio a (p, &q); a.useType ("asio", std::make_unique<FakeType> (true)); LiveAudio::Config c; c.driver = "asio"; c.input = c.output = "Card"; c.channel = 1; c.two = true; c.channelB = 3;
    a.setConfig (c); a.start(); REQUIRE (a.status() == LiveAudio::State::running); REQUIRE (a.isTwo()); listen(); auto l = hear(), r = hear (true);
    std::cout << "Channels 2 and 4: " << l[0] << " " << l[1] << " " << l[2] << " " << l[3] << " dB, latency " << a.latencyMs() << " ms\n";
    CHECK (std::abs (l[1] + 20) < 0.3f); CHECK (std::abs (l[3] + 20) < 0.3f); CHECK (l[0] < -80); CHECK (l[2] < -80); CHECK (std::abs (r[1] - l[1]) < 0.05f); CHECK (a.takeInPeak (0) > 0.09f); CHECK (a.takeInPeak (1) > 0.09f);
    q.setValue (P::outputGain, -12); listen(); l = hear(); CHECK (std::abs (l[1] + 20) < 0.3f); CHECK (std::abs (l[3] + 32) < 0.3f); q.setValue (P::outputGain, 0);          // effects of one leave the other alone
    a.setStrip (0, { -6, -1, false, false }); a.setStrip (1, { 0, 1, false, false }); listen(); l = hear(); r = hear (true); CHECK (std::abs (l[1] + 26) < 0.3f); CHECK (l[3] < -80); CHECK (r[1] < -80); CHECK (std::abs (r[3] + 20) < 0.3f);
    a.setStrip (0, { 0, 0, true, false }); a.setStrip (1, {}); listen(); l = hear(); CHECK (l[1] < -80); CHECK (l[3] > -21); a.takeOutPeak (0); a.takeInPeak (0); pump (200); CHECK (a.takeOutPeak (0) < 1e-4f); CHECK (a.takeInPeak (0) > 0.09f);
    a.setStrip (0, { 0, 0, false, true }); listen(); l = hear(); CHECK (l[1] > -21); CHECK (l[3] < -80);
    a.setStrip (0, {}); listen (300); for (int i = 0; i < 6; ++i) { a.setStrip (0, { 0, 0, i % 2 == 0, false }); pump (60); } CHECK (worstStep() < 0.07f);          // the tones alone move 0.05 per sample
    a.setStrip (0, {}); toneLevel = 0.85f; listen(); { const std::scoped_lock k (heardLock); float pk = 0; for (float v : heardL) pk = jmax (pk, std::abs (v)); std::cout << "both loud: peak " << vf::gainToDb (pk) << " dB\n"; CHECK (pk <= vf::dbToGain (-1.0f) + 1e-4f); CHECK (pk > 0.8f); } toneLevel = 0.1f;
    CHECK_FALSE (a.sameSource()); c.channelB = 1; a.setConfig (c); CHECK (a.sameSource()); CHECK (a.dropouts() == 0); a.stop(); CHECK (opened == 0);
}
TEST_CASE ("One microphone sounds exactly as before", "[dual]")
{
    Processor p, q; plain (p); plain (q); q.setValue (P::outputGain, 12); LiveAudio a (p, &q); a.useType ("asio", std::make_unique<FakeType> (true)); LiveAudio::Config c; c.driver = "asio"; c.input = c.output = "Card"; c.channelB = 2; a.setConfig (c); a.setStrip (0, { -20, 1, true, false }); a.setStrip (1, { 0, 0, false, true });
    a.start(); listen(); const auto l = hear(), r = hear (true); CHECK (std::abs (l[0] + 20) < 0.3f); CHECK (std::abs (r[0] + 20) < 0.3f); for (size_t i : { 1u, 2u, 3u }) CHECK (l[i] < -80); CHECK_FALSE (a.isTwo()); const double one = a.latencyMs();      // strips belong to the two-microphone mode
    a.setStrip (0, {}); a.setStrip (1, {}); c.two = true; a.setConfig (c); pump (200); const double extra = a.latencyMs() - one; std::cout << "one microphone " << one << " ms, a second one adds " << extra << " ms\n"; CHECK (extra < 1.7); a.stop();
    LiveAudio alone (p); alone.setConfig (c); CHECK_FALSE (alone.isTwo());
    LiveAudio::Config old = LiveAudio::Config::fromVar (JSON::parse ("{\"driver\":\"asio\",\"input\":\"Card\",\"channel\":1}")); CHECK_FALSE (old.two); CHECK (LiveAudio::Config::fromVar (c.toVar()) == c);
}
TEST_CASE ("Two separate microphones: one may come and go", "[dual]")
{
    gone[0] = gone[1] = false; Processor p, q; plain (p); plain (q); LiveAudio a (p, &q); a.useType ("shared", std::make_unique<FakeType> (false)); LiveAudio::Config c; c.output = "Phones"; c.input = "Mic A"; c.inputB = "Mic B"; c.two = true; a.setConfig (c); a.start(); pump (800); listen(); auto l = hear();
    std::cout << "two devices: " << l[0] << " " << l[1] << " dB\n"; CHECK (std::abs (l[0] + 20) < 0.5f); CHECK (std::abs (l[1] + 20) < 0.5f); CHECK (a.dropouts() == 0); CHECK_FALSE (a.micMissing (0)); CHECK_FALSE (a.micMissing (1));
    for (int m : { 1, 0 })
    {
        gone[m] = true; pump (3500); CAPTURE (m); CHECK (a.micMissing (m)); CHECK_FALSE (a.micMissing (1 - m)); CHECK (a.status() == LiveAudio::State::running); listen(); l = hear(); CHECK (l[(size_t) m] < -70); CHECK (std::abs (l[(size_t) (1 - m)] + 20) < 0.5f);
        gone[m] = false; pump (3500); CHECK_FALSE (a.micMissing (m)); listen(); l = hear(); CHECK (std::abs (l[0] + 20) < 0.5f); CHECK (std::abs (l[1] + 20) < 0.5f);
    }
    gone[0] = gone[1] = true; pump (4500); CHECK (a.status() == LiveAudio::State::waitingInput); gone[0] = gone[1] = false; pump (3500); CHECK (a.status() == LiveAudio::State::running); listen(); l = hear(); CHECK (l[0] > -21); CHECK (l[1] > -21);
    c.inputB = "Mic A"; c.channelB = 1; a.setConfig (c); pump (500); listen(); l = hear(); CHECK (l[0] > -21); CHECK (l[1] > -21); CHECK_FALSE (a.sameSource()); a.stop(); CHECK (opened == 0); std::cout << "latest callback of a fake device " << worstLate << " ms\n";      // two channels of one ordinary device
}
TEST_CASE ("CPU load of two full chains", "[dual]")
{
    Processor p, q; for (auto* x : { &p, &q }) { for (auto id : { P::pitchOn, P::eqOn, P::deessOn, P::compOn, P::satOn, P::doublerOn, P::delayOn, P::reverbOn }) x->setValue (id, 1); x->prepareToPlay (48000, 128); }
    std::vector<float> l (128), r (128); double worst = 0; const int blocks = 48000 * 8 / 128; const double t0 = Time::getMillisecondCounterHiRes();
    for (int b = 0; b < blocks; ++b) { const double t = Time::getMillisecondCounterHiRes(); for (auto* x : { &p, &q }) { for (int i = 0; i < 128; ++i) l[(size_t) i] = r[(size_t) i] = 0.2f * (float) std::sin (2 * vf::kPi * 220 * (b * 128 + i) / 48000.0); x->processStereo (l.data(), r.data(), 128, 0); } worst = jmax (worst, Time::getMillisecondCounterHiRes() - t); }
    const double load = (Time::getMillisecondCounterHiRes() - t0) / 8000 * 100; std::cout << "both chains, all effects: " << load << " % of one core, worst block " << worst << " of 2.67 ms\n"; CHECK (load < 35);
}
TEST_CASE ("Two-microphone interface", "[dual]")
{
    gone[0] = gone[1] = false; Processor p, q; Settings s ("Live"); s.set ("language", "ru"); s.set ("theme", "lilac"); s.set ("bothPanels", false); LiveAudio a (p, &q); a.useType ("shared", std::make_unique<FakeType> (false)); LiveAudio::Config c; c.output = "Phones"; c.input = "Mic A"; c.inputB = "Mic B"; a.setConfig (c); a.start();
    LiveContent v (p, a, s); v.setVisible (true); CHECK (v.logicalHeight() == MainView::height + LiveContent::barHeight);
    const auto shot = [&] (const String& n) { pump (400); const auto f = File (VF_SHOT_DIR).getChildFile (n + ".png"); f.getParentDirectory().createDirectory(); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds(), true, 1.0f), o); };
    c.two = true; a.setConfig (c); pump (300); CHECK (v.logicalHeight() == MainView::height + LiveContent::barHeight + LiveContent::mixHeight); v.setSize (1340, v.logicalHeight()); a.setStrip (0, { -3, -0.3f, false, false }); a.setStrip (1, { 2, 0.4f, true, false }); saveStrips (a, s); Presets ("Live").loadFactory (q, 2); v.select (1); shot ("dual_tab"); v.openSettings (true); shot ("dual_settings"); v.openSettings (false);
    v.showBoth (true); v.setSize (1880, 1880 * v.logicalHeight() / 1340); shot ("dual_both"); a.setStrip (1, {}); loadStrips (a, s); CHECK (a.strip (1) == LiveAudio::Strip { 2, 0.4f, true, false });
    c.two = false; a.setConfig (c); pump (300); CHECK (v.logicalHeight() == MainView::height + LiveContent::barHeight);
    c.output2 = "CABLE Fake"; a.useType ("cable", std::make_unique<FakeCableType> (false)); a.useType ("cablePrivate", std::make_unique<FakeCableType> (true)); a.setConfig (c); v.setSize (1340, v.logicalHeight());
    for (auto lang : { "ru", "en" }) for (const bool on : { true, false }) { Strings::get().setLanguage (lang); a.setMonitor (on); a.setSendMuted (! on); a.sendChangeMessage(); shot (String ("buttons_") + lang + (on ? "_on" : "_off")); }
    a.stop(); Theme::get().set ("mint"); Strings::get().setLanguage ("en");
}
TEST_CASE ("A cable that cannot be taken exclusively still works, with a warning", "[dual]")
{
    gone[0] = gone[1] = false; for (const bool main : { true, false }) for (const int mode : { 0, 1, 2 })
    {
        CAPTURE (main, mode); cableMode = mode; Processor p; plain (p); LiveAudio a (p); a.useType ("shared", std::make_unique<FakeType> (false)); a.useType ("cable", std::make_unique<FakeCableType> (false)); a.useType ("cablePrivate", std::make_unique<FakeCableType> (true));
        LiveAudio::Config c; c.output = main ? "Phones" : "Unplugged"; c.input = "Mic A"; c.output2 = "CABLE Fake"; a.setConfig (c); a.start(); pump (mode == 2 ? 5500 : 1500);
        CHECK (a.status() == LiveAudio::State::running); CHECK (a.isCableOnly() == ! main); CHECK (a.secondStatus() == LiveAudio::Second::running); CHECK (a.streamHearsSecond() == (mode != 0)); a.takeSendPeak(); pump (300); CHECK (a.takeSendPeak() > 0.05f); a.stop();
    }
    cableMode = 0; CHECK (opened == 0);
}
// The voice (a quiet made-up tone) goes to the real cable. VF_WATCH is a tool that records what a screen stream would.
TEST_CASE ("Voice reaches the cable but not a screen stream", "[cable]")
{
    gone[0] = gone[1] = false; toneLevel = 0.002f; Processor p, q; plain (p); plain (q); LiveAudio a (p, &q); a.useType ("shared", std::make_unique<FakeType> (false)); LiveAudio::Config c; c.output = "Phones"; c.input = "Mic A"; c.inputB = "Mic B"; c.two = true;
    for (auto& n : a.secondDevices()) if (LiveAudio::isCable (n)) c.output2 = n; if (c.output2.isEmpty()) { WARN ("no virtual cable"); toneLevel = 0.1f; return; }
    a.setConfig (c); a.start(); pump (2000); CHECK (a.secondStatus() == LiveAudio::Second::running); CHECK_FALSE (a.streamHearsSecond());
    struct Rec : AudioIODeviceCallback { std::vector<float> x; Rec() { x.reserve (480000); } void audioDeviceIOCallbackWithContext (const float* const* i, int n, float* const*, int, int k, const AudioIODeviceCallbackContext&) override { if (n > 0 && x.size() + (size_t) k < x.capacity()) x.insert (x.end(), i[0], i[0] + k); } void audioDeviceAboutToStart (AudioIODevice*) override {} void audioDeviceStopped() override {} } rec;
    std::unique_ptr<AudioIODeviceType> t (AudioIODeviceType::createAudioIODeviceType_WASAPI (WASAPIDeviceMode::shared)); t->scanForDevices(); String mic; for (auto& n : t->getDeviceNames (true)) if (n.contains ("CABLE Output")) mic = n; REQUIRE (mic.isNotEmpty());
    std::unique_ptr<AudioIODevice> d (t->createDevice ({}, mic)); BigInteger bits; bits.setBit (0); REQUIRE (d->open (bits, {}, 48000, 480).isEmpty()); d->start (&rec);
    if (const auto tool = SystemStats::getEnvironmentVariable ("VF_WATCH", {}); tool.isNotEmpty()) { ChildProcess w; REQUIRE (w.start (tool + " watch " + String (_getpid()))); while (w.isRunning()) pump (50); std::cout << w.readAllProcessOutput(); }
    pump (3000); d->stop(); d->close(); rec.x.erase (rec.x.begin(), rec.x.begin() + jmin ((int) rec.x.size() / 2, 48000)); std::cout << c.output2 << " -> " << mic << ": " << level (rec.x, tones[0]) << " and " << level (rec.x, tones[1]) << " dB (sent -54), others " << a.sendLatencyMs() << " ms, dropouts " << a.dropouts() << "\n";
    CHECK (std::abs (level (rec.x, tones[0]) + 54) < 1.5f); CHECK (std::abs (level (rec.x, tones[1]) + 54) < 1.5f); a.stop(); toneLevel = 0.1f;
}
