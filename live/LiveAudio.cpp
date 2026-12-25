// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "LiveAudio.h"

namespace vfapp
{
using namespace juce;

var LiveAudio::Config::toVar() const
{
    auto* o = new DynamicObject(); o->setProperty ("driver", driver); o->setProperty ("input", input); o->setProperty ("output", output); o->setProperty ("output2", output2);
    o->setProperty ("channel", channel); o->setProperty ("two", two); o->setProperty ("inputB", inputB); o->setProperty ("channelB", channelB); o->setProperty ("rate", rate); o->setProperty ("buffer", buffer); return o;
}
LiveAudio::Config LiveAudio::Config::fromVar (const var& v)
{
    Config c; if (! v.isObject()) return c;
    if (drivers().contains (v["driver"].toString())) c.driver = v["driver"].toString();
    c.input = v["input"].toString(); c.output = v["output"].toString(); c.output2 = v["output2"].toString(); c.channel = jlimit (0, 255, (int) v["channel"]);
    c.two = v["two"]; c.inputB = v["inputB"].toString(); c.channelB = jlimit (0, 255, (int) v["channelB"]);
    const double r = v["rate"]; c.rate = r >= 8000 && r <= 384000 ? r : 0; c.buffer = jlimit (0, 8192, (int) v["buffer"]); return c;
}
StringArray LiveAudio::drivers() { return { "shared", "fastmic", "lowlatency", "exclusive", "asio" }; }

LiveAudio::LiveAudio (Processor& p, Processor* b) { voices[0].proc = &p; voices[1].proc = b; startTimer (500); }
LiveAudio::~LiveAudio() { stopTimer(); close(); for (auto& t : types) if (t.second) t.second->removeListener (this); for (auto* t : { type2.get(), type2x.get() }) if (t) t->removeListener (this); }
void LiveAudio::useType (const String& driver, std::unique_ptr<AudioIODeviceType> t) { t->scanForDevices(); t->addListener (this); (driver == "cable" ? type2 : driver == "cablePrivate" ? type2x : types[driver]) = std::move (t); }

AudioIODeviceType* LiveAudio::typeFor (const String& driver)
{
    auto& t = types[driver];
    if (t == nullptr)
    {
        using M = WASAPIDeviceMode;
        t.reset (driver == "asio" ? AudioIODeviceType::createAudioIODeviceType_ASIO()
                                      : AudioIODeviceType::createAudioIODeviceType_WASAPI (driver == "exclusive" ? M::exclusive : driver == "lowlatency" ? M::sharedLowLatency : M::shared));
        if (t != nullptr) { t->scanForDevices(); t->addListener (this); }
    }
    return t.get();
}
void LiveAudio::scan() { auto* o = type(); if (o != nullptr) o->scanForDevices(); if (auto* m = inType(); m != nullptr && m != o) m->scanForDevices(); }
StringArray LiveAudio::devices (bool inputs) { auto* t = inputs ? inType() : type(); auto n = t != nullptr ? t->getDeviceNames (inputs) : StringArray(); if (hidden.isNotEmpty()) n.removeString (hidden); return n; }
void LiveAudio::rescan() { scan(); sendChangeMessage(); }
String LiveAudio::resolve (const String& name, bool input)
{
    const auto names = devices (input); if (name.isNotEmpty()) return names.contains (name) ? name : String();
    auto* t = input ? inType() : type(); const int d = t != nullptr ? t->getDefaultDeviceIndex (input) : -1; const auto def = names[jmax (0, d)];
    // Virtual cables like to make themselves the default device; that would silence or loop the voice.
    if (def.containsIgnoreCase ("CABLE")) for (const auto& n : names) if (! n.containsIgnoreCase ("CABLE")) return n;
    return def;
}

void LiveAudio::setState (State s, const String& e) { if (s != st || e != error) { st = s; error = e; sendChangeMessage(); } }
void LiveAudio::setConfig (const Config& c)
{
    if (c == cfg) return;
    const bool run = wantRunning; close(); cfg = c; privateFails = false; for (auto& v : voices) v.channelNames.clear(); rateList.clear(); bufferList.clear();
    if (run) { retry = 0; open(); } sendChangeMessage();
}
void LiveAudio::start() { if (wantRunning) return; wantRunning = true; retry = 0; scan(); open(); sendChangeMessage(); }
void LiveAudio::keepSending()
{
    // Started by us, not by the user: stay silent on the main output, so speakers cannot suddenly howl.
    if (cfg.output2.isNotEmpty()) { if (! wantRunning) { monitor = false; start(); } }
    else if (! monitor) { monitor = true; if (wantRunning) stop(); }
}
void LiveAudio::toggleMain()
{
    if (cfg.output2.isEmpty()) { if (wantRunning) stop(); else start(); return; }
    if (! wantRunning) keepSending();
    monitor = ! monitor; sendChangeMessage();
}
void LiveAudio::stop() { wantRunning = false; close(); setState (State::stopped); sendChangeMessage(); }

static double pickRate (AudioIODevice&, double wanted);

AudioIODeviceType* LiveAudio::secondType()
{
    if (type2 == nullptr) { type2.reset (AudioIODeviceType::createAudioIODeviceType_WASAPI (WASAPIDeviceMode::shared)); if (type2 != nullptr) { type2->scanForDevices(); type2->addListener (this); } }
    return type2.get();
}
// A driver may accept an exclusive stream and then never play it. Such a one is not tried again until the settings change.
void LiveAudio::cableDied() { if (cablePrivate && Time::getMillisecondCounter() - cableSince < 10000) privateFails = true; }
// Exclusive first: Windows leaves such a stream out of what screen sharing records. Shared is the fallback.
std::unique_ptr<AudioIODevice> LiveAudio::openCable (double rate)
{
    if (type2x == nullptr && isCable (cfg.output2)) { type2x.reset (AudioIODeviceType::createAudioIODeviceType_WASAPI (WASAPIDeviceMode::exclusive)); if (type2x != nullptr) type2x->scanForDevices(); }
    for (const bool own : { true, false })
    {
        if (own && privateFails) continue;
        auto* t = own ? (isCable (cfg.output2) ? type2x.get() : nullptr) : secondType(); if (t == nullptr) continue;
        if (own && ! t->getDeviceNames (false).contains (cfg.output2)) t->scanForDevices();
        if (! t->getDeviceNames (false).contains (cfg.output2)) continue;
        std::unique_ptr<AudioIODevice> d (t->createDevice (cfg.output2, {})); if (d == nullptr) continue;
        const double r = pickRate (*d, rate); int size = d->getDefaultBufferSize(); if (own) for (const int n : d->getAvailableBufferSizes()) if (n >= r * 0.0099) { size = n; break; }
        BigInteger bits; bits.setRange (0, jmin (2, jmax (1, d->getOutputChannelNames().size())), true);
        if (d->open (BigInteger(), bits, r, size).isEmpty()) { cablePrivate = own; cableSince = Time::getMillisecondCounter(); return d; }
    }
    return {};
}
StringArray LiveAudio::secondDevices() { auto* t = secondType(); return t != nullptr ? t->getDeviceNames (false) : StringArray(); }
void LiveAudio::closeSecond()
{
    { const SpinLock::ScopedLockType l (sendLock); sending = false; }
    if (out2 != nullptr) { out2->stop(); out2->close(); out2.reset(); }
}
void LiveAudio::openSecond()
{
    closeSecond(); failed2 = false; stalled2 = 0; last2 = -1; retry2 = 4;
    if (cfg.output2.isEmpty() || cfg.output2 == openOutput || ! secondDevices().contains (cfg.output2)) return;
    auto d = openCable (outRate); if (d == nullptr) return;
    bridge2.prepare (outRate, d->getCurrentSampleRate(), outBuffer, d->getCurrentBufferSizeSamples());   // audio thread keeps out: sending is false
    out2 = std::move (d); out2->start (&secondSide); { const SpinLock::ScopedLockType l (sendLock); sending = true; } sendChangeMessage();
}

void LiveAudio::close()
{
    closeSecond(); if (out != nullptr) { out->stop(); out->close(); }
    for (int i = 0; i < maxMics; ++i) closeMic (i);
    out.reset(); outRate = 0; outBuffer = 0; cableOnly = false;
}

//------------------------------------------------------------------------------ microphones
void LiveAudio::setStrip (int mic, const Strip& s) { auto& v = voices[(size_t) mic]; v.strip = s; v.gain = vf::dbToGain (jlimit (-40.0f, 12.0f, s.db)); v.pan = jlimit (-1.0f, 1.0f, s.pan); v.mute = s.mute; v.solo = s.solo; }
bool LiveAudio::sameSource() const { return isTwo() && voices[0].device.isNotEmpty() && voices[0].device == voices[1].device && voices[0].channel == voices[1].channel; }
void LiveAudio::closeMic (int i)
{
    for (auto& v : voices) if (v.source == i) { const SpinLock::ScopedLockType l (v.lock); v.live = false; }
    auto& m = mics[(size_t) i]; if (m.dev != nullptr) { m.dev->stop(); m.dev->close(); m.dev.reset(); }
}
void LiveAudio::takeChannels (AudioIODevice& d, const String& name, int source, BigInteger& bits)
{
    const auto names = d.getInputChannelNames();
    for (int i = 0; i < micCount(); ++i) if (auto& v = voices[(size_t) i]; v.device == name) { v.source = source; v.channelNames = names; v.channel = jlimit (0, jmax (0, names.size() - 1), i == 0 ? cfg.channel : cfg.channelB); bits.setBit (v.channel); }
    for (int i = 0; i < micCount(); ++i) if (auto& v = voices[(size_t) i]; v.device == name) { v.slot = 0; for (int c = 0; c < v.channel; ++c) v.slot += bits[c]; }
}
// The output must be open. Two channels of one device are opened together, through the first microphone.
bool LiveAudio::openMic (int i, String& e)
{
    closeMic (i); auto& m = mics[(size_t) i]; const auto name = voices[(size_t) i].device; if (name.isEmpty()) return false;
    std::unique_ptr<AudioIODevice> d (inType()->createDevice ({}, name)); if (d == nullptr) { e = "createDevice"; return false; }
    BigInteger bits; takeChannels (*d, name, i, bits); const double rate = out->getCurrentSampleRate(), r = pickRate (*d, rate);      // the same time, not the same number of samples
    int size;
    if (cfg.driver == "fastmic") { const auto sizes = d->getAvailableBufferSizes(); size = jmax (sizes.isEmpty() ? 1 : sizes.getFirst(), roundToInt (cfg.buffer > 0 ? cfg.buffer * r / rate : r * 0.003)); }
    else size = bufferFor (*d, cfg.driver == "shared" ? roundToInt (cfg.buffer * r / rate) : cfg.buffer, r);
    const auto error1 = d->open (bits, BigInteger(), r, size); if (error1.isNotEmpty()) { e = error1; return false; }
    m.failed = false; m.stalled = 0; m.last = -1; m.dev = std::move (d); return true;
}
void LiveAudio::startMic (int i)
{
    auto& m = mics[(size_t) i]; if (m.dev == nullptr) return;
    for (int k = 0; k < micCount(); ++k) if (auto& v = voices[(size_t) k]; v.source == i && v.device.isNotEmpty())
    { const SpinLock::ScopedLockType l (v.lock); v.bridge.prepare (m.dev->getCurrentSampleRate(), outRate, m.dev->getCurrentBufferSizeSamples(), outBuffer); v.live = true; }
    m.dev->start (i == 0 ? &inSide : &inSideB);
}
// With two microphones, one that disappears is reopened later without touching the other.
void LiveAudio::watchMics()
{
    if (duplex) return;
    for (int i = 0; i < maxMics; ++i)
    {
        auto& m = mics[(size_t) i]; if (m.dev == nullptr) continue;
        const int c = m.calls.load(); m.stalled = c == m.last ? m.stalled + 1 : 0; m.last = c;
        if (m.failed || m.stalled >= 5 || ! m.dev->isPlaying()) { if (isTwo()) { closeMic (i); m.retry = 0; sendChangeMessage(); } else failed = true; }
    }
    if (anyMic() == nullptr) { failed = true; return; } if (! isTwo()) return;
    for (int i = 0; i < maxMics; ++i)
    {
        auto& v = voices[(size_t) i]; auto& m = mics[(size_t) i]; if (v.live || v.source != i || --m.retry > 0) continue;
        m.retry = 4; inType()->scanForDevices(); const auto name = resolve (i == 0 ? cfg.input : cfg.inputB, true); if (name.isEmpty()) continue;
        if (name == voices[(size_t) (1 - i)].device) { open(); return; }          // now both live on one device
        v.device = name; String e; if (openMic (i, e)) { startMic (i); sendChangeMessage(); }
    }
}

static double pickRate (AudioIODevice& d, double wanted)
{
    const auto r = d.getAvailableSampleRates(); if (wanted > 0 && r.contains (wanted)) return wanted;
    return r.contains (48000.0) ? 48000.0 : r.contains (44100.0) ? 44100.0 : r.isEmpty() ? 48000.0 : r.getLast();
}

// In plain shared mode Windows converts to and from any common rate, although the device lists only its own.
double LiveAudio::rateFor (AudioIODevice& d) const { return sharedOutput (cfg.driver) && cfg.rate > 0 ? cfg.rate : pickRate (d, cfg.rate); }
int LiveAudio::bufferFor (AudioIODevice& d, int wanted, double rate) const
{
    const auto sizes = d.getAvailableBufferSizes();
    if (cfg.driver == "fastmic") wanted = 0;                 // there the choice is about the microphone
    if (sharedOutput (cfg.driver)) return jmax (wanted, roundToInt (rate * 0.010));      // Windows itself works in 10 ms steps, less is impossible
    if (wanted > 0) return wanted;
    const double ms = cfg.driver == "exclusive" ? 9.9 : cfg.driver == "lowlatency" ? 2.9 : 0;
    if (ms > 0) for (const int n : sizes) if (n >= rate * ms * 0.001) return n;
    return d.getDefaultBufferSize();
}
void LiveAudio::readChoices (AudioIODevice& d, double rate)
{
    rateList = d.getAvailableSampleRates(); bufferList = d.getAvailableBufferSizes(); shownRate = rate; if (! sharedOutput (cfg.driver)) return;
    for (const double r : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 }) if (! rateList.contains (r)) rateList.addUsingDefaultSort (r);
    bufferList.clear();
    if (cfg.driver == "fastmic") for (const int ms : { 3, 4, 5, 7 }) bufferList.add (roundToInt (rate * ms * 0.001));
    else for (const int ms : { 10, 15, 20, 30, 40 }) bufferList.add (roundToInt (rate * ms * 0.001));
}
void LiveAudio::queryChoices()
{
    if (st == State::running || ! rateList.isEmpty() || cfg.driver == "asio") return; auto* t = type(); const auto name = resolve (cfg.output, false); if (t == nullptr || name.isEmpty()) return;
    if (const std::unique_ptr<AudioIODevice> d (t->createDevice (name, {})); d != nullptr) readChoices (*d, rateFor (*d));
}

bool LiveAudio::open()
{
    close(); failed = false; stalled = 0; auto* t = type();
    if (t == nullptr || inType() == nullptr) { setState (State::error, "Driver not available"); return false; }
    duplex = cfg.driver == "asio";
    openOutput = resolve (duplex && cfg.output.isEmpty() ? cfg.input : cfg.output, false); for (int i = 0; i < maxMics; ++i) { auto& v = voices[(size_t) i]; v.source = i; v.device = i >= micCount() ? String() : duplex ? openOutput : resolve (i == 0 ? cfg.input : cfg.inputB, true); }
    if (cfg.output.isEmpty() && openOutput == cfg.output2) openOutput = {};         // only the cable is left: that is not a place to listen
    if (voices[0].device.isEmpty() && voices[1].device.isEmpty()) { setState (State::waitingInput); return false; }
    String e; const bool haveMain = openOutput.isNotEmpty();
    if (! haveMain || ! openDevices (false, e))
    {
        // No main output, but others must keep hearing the voice: let the cable drive the engine.
        String e2; if (duplex || cfg.output2.isEmpty() || ! secondDevices().contains (cfg.output2) || ! openDevices (true, e2))
        {
            if (haveMain) setState (State::error, e); else setState (State::waitingOutput); return false;
        }
        retry2 = 4;
    }
    outRate = out->getCurrentSampleRate(); outBuffer = out->getCurrentBufferSizeSamples(); scratch = jmax (8192, outBuffer * 2);
    left.calloc ((size_t) scratch); right.calloc ((size_t) scratch); tap.calloc ((size_t) scratch);
    for (auto* l : { &mixLimiter, &sendLimiter }) { l->prepare (outRate); l->update (-1.0f); }
    for (auto* r : { &sendRamp, &monitorRamp }) r->prepare (outRate, 20); sendRamp.snap (0); monitorRamp.snap (monitor ? 1.0f : 0.0f);
    for (int i = 0; i < micCount(); ++i)
    {
        auto& v = voices[(size_t) i]; v.l.calloc ((size_t) scratch); v.r.calloc ((size_t) scratch); for (auto* r : { &v.rampL, &v.rampR, &v.rampMono }) { r->prepare (outRate, 20); r->snap (0); }
        v.proc->setRateAndBufferSizeDetails (outRate, outBuffer); v.proc->prepareToPlay (outRate, scratch); v.denoiser.prepare (outRate, outBuffer);
    }
    for (int i = 0; i < maxMics; ++i) startMic (i);
    lastOut = -1; out->start (&outSide); setState (State::running); if (! cableOnly) openSecond(); sendChangeMessage(); return true;
}
bool LiveAudio::openDevices (bool viaCable, String& e)
{
    close();
    if (viaCable) { out = openCable (0); if (out == nullptr) { e = "createDevice"; return false; } }
    else
    {
        out.reset (type()->createDevice (openOutput, duplex ? voices[0].device : String())); if (out == nullptr) { e = "createDevice"; return false; }
        BigInteger micBits, outBits; if (duplex) takeChannels (*out, voices[0].device, 0, micBits); outBits.setRange (0, jmin (2, jmax (1, out->getOutputChannelNames().size())), true);
        const double rate = rateFor (*out); readChoices (*out, rate); e = out->open (micBits, outBits, rate, bufferFor (*out, cfg.buffer, rate));
    }
    if (e.isEmpty() && ! duplex)
    {
        // One of two microphones is enough to start; the other is retried by watchMics().
        openMic (0, e); if (isTwo() && voices[1].device != voices[0].device) { String e2; openMic (1, e2); if (e.isEmpty()) e = e2; }
        if (anyMic() != nullptr) e = {}; else if (e.isEmpty()) e = "createDevice";
    }
    if (e.isNotEmpty()) { close(); return false; }
    cableOnly = viaCable; return true;
}
bool LiveAudio::mainIsBack()
{
    // Try the device out before touching the running cable, so a busy output never interrupts the voice.
    auto* t = type(); if (t == nullptr) return false; t->scanForDevices();
    const auto name = resolve (cfg.output, false); if (name.isEmpty() || name == cfg.output2) return false;
    std::unique_ptr<AudioIODevice> d (t->createDevice (name, {})); if (d == nullptr) return false;
    BigInteger bits; bits.setRange (0, jmin (2, jmax (1, d->getOutputChannelNames().size())), true); const double rate = rateFor (*d);
    const bool ok = d->open (BigInteger(), bits, rate, bufferFor (*d, cfg.buffer, rate)).isEmpty(); d->close(); return ok;
}

// The n-th channel really delivered: drivers pass only the opened ones, some leave gaps.
static const float* channelAt (const float* const* x, int nx, int slot) noexcept { for (int i = 0; i < nx; ++i) if (x[i] != nullptr && slot-- == 0) return x[i]; return nullptr; }

void LiveAudio::InputSide::audioDeviceIOCallbackWithContext (const float* const* x, int nx, float* const* y, int ny, int n, const AudioIODeviceCallbackContext&)
{
    const double now = Time::getMillisecondCounterHiRes() * 0.001; a.mics[(size_t) index].calls.fetch_add (1, std::memory_order_relaxed);
    for (auto& v : a.voices) if (v.source == index && v.live.load (std::memory_order_relaxed)) v.bridge.push (channelAt (x, nx, v.slot), n, now);
    for (int c = 0; c < ny; ++c) if (y[c] != nullptr) FloatVectorOperations::clear (y[c], n);
}
const float* LiveAudio::runVoice (Voice& v, const float* const* x, int nx, int offset, int n) noexcept
{
    bool fed = false;
    if (duplex) { if (const auto* mic = channelAt (x, nx, v.slot)) { FloatVectorOperations::copy (v.l, mic + offset, n); fed = true; } }
    else if (const SpinLock::ScopedTryLockType l (v.lock); l.isLocked() && v.live.load (std::memory_order_relaxed)) { v.bridge.pull (v.l, n, Time::getMillisecondCounterHiRes() * 0.001); fed = true; }
    if (! fed) FloatVectorOperations::clear (v.l, n);
    const auto range = FloatVectorOperations::findMinAndMax (v.l.getData(), n); const float pk = jmax (-range.getStart(), range.getEnd()); if (pk > v.inPeak.load (std::memory_order_relaxed)) v.inPeak.store (pk, std::memory_order_relaxed);
    v.denoiser.setLevel (v.noise.load (std::memory_order_relaxed));
    v.denoiser.process (v.l, n); FloatVectorOperations::copy (v.r, v.l, n); v.proc->processStereo (v.l, v.r, n, 0); return v.l;
}
// Volume, balance, mute and solo of each voice, then one limiter for the sum. Others get the sum without the panorama, in mono.
void LiveAudio::mixVoices (int n) noexcept
{
    for (auto* b : { &left, &right, &tap }) FloatVectorOperations::clear (b->getData(), n);
    const bool solo = voices[0].solo.load (std::memory_order_relaxed) || voices[1].solo.load (std::memory_order_relaxed);
    for (auto& v : voices)
    {
        const bool heard = ! v.mute.load (std::memory_order_relaxed) && (! solo || v.solo.load (std::memory_order_relaxed)); const float g = heard ? v.gain.load (std::memory_order_relaxed) : 0.0f, p = v.pan.load (std::memory_order_relaxed); float pk = 0;
        v.rampL.set (g * jmin (1.0f, 1.0f - p)); v.rampR.set (g * jmin (1.0f, 1.0f + p)); v.rampMono.set (g);
        for (int i = 0; i < n; ++i) { const float l = v.l[i], r = v.r[i], m = 0.5f * (l + r) * v.rampMono.next(); left[i] += l * v.rampL.next(); right[i] += r * v.rampR.next(); tap[i] += m; pk = jmax (pk, std::abs (m)); }
        if (pk > v.outPeak.load (std::memory_order_relaxed)) v.outPeak.store (pk, std::memory_order_relaxed);
    }
    for (int i = 0; i < n; ++i) { mixLimiter.process (left[i], right[i], 1.0f); float same = tap[i]; sendLimiter.process (tap[i], same, 1.0f); }
}
void LiveAudio::send (int n) noexcept
{
    sendRamp.set (sendMuted.load (std::memory_order_relaxed) ? 0.0f : sendGain.load (std::memory_order_relaxed)); float pk = 0;
    for (int i = 0; i < n; ++i) { tap[i] = jlimit (-1.0f, 1.0f, tap[i] * sendRamp.next()); pk = jmax (pk, std::abs (tap[i])); }
    if (pk > sendPeak.load (std::memory_order_relaxed)) sendPeak.store (pk, std::memory_order_relaxed);
    if (muted.load (std::memory_order_relaxed)) FloatVectorOperations::clear (tap, n);
    const SpinLock::ScopedTryLockType l (sendLock); if (l.isLocked() && sending) bridge2.push (tap, n, Time::getMillisecondCounterHiRes() * 0.001);
}
void LiveAudio::SecondSide::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* y, int ny, int n, const AudioIODeviceCallbackContext&)
{
    a.calls2.fetch_add (1, std::memory_order_relaxed); float* first = nullptr;
    for (int c = 0; c < ny; ++c)
    {
        if (y[c] == nullptr) continue;
        if (first == nullptr) { first = y[c]; a.bridge2.pull (first, n, Time::getMillisecondCounterHiRes() * 0.001); } else FloatVectorOperations::copy (y[c], first, n);
    }
}
void LiveAudio::OutputSide::audioDeviceIOCallbackWithContext (const float* const* x, int nx, float* const* y, int ny, int n, const AudioIODeviceCallbackContext&)
{
    a.outCalls.fetch_add (1, std::memory_order_relaxed); const bool two = a.isTwo();
    for (int s = 0; s < n; s += a.scratch)
    {
        const int k = jmin (a.scratch, n - s); auto& v = a.voices[0]; a.runVoice (v, x, nx, s, k);
        if (two) { a.runVoice (a.voices[1], x, nx, s, k); a.mixVoices (k); }
        else { FloatVectorOperations::copy (a.left, v.l, k); FloatVectorOperations::copy (a.right, v.r, k); for (int i = 0; i < k; ++i) a.tap[i] = 0.5f * (a.left[i] + a.right[i]); }
        a.send (k);
        if (a.cableOnly) { for (int c = 0; c < ny; ++c) if (y[c] != nullptr) FloatVectorOperations::copy (y[c] + s, a.tap, k); continue; }
        a.monitorRamp.set (a.monitor.load (std::memory_order_relaxed) ? 1.0f : 0.0f);
        if (a.monitorRamp.moving() || a.monitorRamp.value() < 1.0f) for (int i = 0; i < k; ++i) { const float g = a.monitorRamp.next(); a.left[i] *= g; a.right[i] *= g; }
        if (a.muted.load (std::memory_order_relaxed)) { FloatVectorOperations::clear (a.left, k); FloatVectorOperations::clear (a.right, k); }
        int used = 0; for (int c = 0; c < ny; ++c) used += y[c] != nullptr;
        int seen = 0;
        for (int c = 0; c < ny; ++c)
        {
            if (y[c] == nullptr) continue;
            if (used == 1) for (int i = 0; i < k; ++i) y[c][s + i] = 0.5f * (a.left[i] + a.right[i]);
            else if (seen < 2) FloatVectorOperations::copy (y[c] + s, seen == 0 ? a.left : a.right, k);
            else FloatVectorOperations::clear (y[c] + s, k);
            ++seen;
        }
    }
}

void LiveAudio::timerCallback()
{
    if (std::exchange (listChanged, false))
    {
        // Still-present devices keep playing; a vanished one is handled below.
        if (st == State::running && ! duplex) { const auto names = devices (true); for (int i = 0; i < maxMics; ++i) { if (mics[(size_t) i].dev != nullptr && ! names.contains (voices[(size_t) i].device)) mics[(size_t) i].failed = true; mics[(size_t) i].retry = 0; } }
        if (st == State::running && ! (cableOnly ? secondDevices().contains (cfg.output2) : devices (false).contains (openOutput))) failed = true;
        retry = 0; retry2 = 0; sendChangeMessage();
        if (st == State::running && out2 != nullptr && ! secondDevices().contains (cfg.output2)) failed2 = true;
    }
    if (! wantRunning) return;
    if (st == State::running)
    {
        const int o = outCalls.load(); stalled = o == lastOut ? stalled + 1 : 0; lastOut = o; watchMics(); if (st != State::running) return;
        if (failed || stalled >= 5 || ! out->isPlaying()) { if (cableOnly && (stalled >= 5 || ! out->isPlaying())) cableDied(); close(); retry = 0; scan(); for (auto* t2 : { type2.get(), type2x.get() }) if (t2) t2->scanForDevices(); open(); if (st != State::running) retry = 4; return; }
        if (cableOnly) { if (--retry2 <= 0) { retry2 = 4; if (mainIsBack()) open(); } return; }
        if (cfg.output2.isNotEmpty())           // trouble here never disturbs the main output
        {
            if (out2 != nullptr) { const int c = calls2.load(); stalled2 = c == last2 ? stalled2 + 1 : 0; last2 = c; if (failed2 || stalled2 >= 5 || ! out2->isPlaying()) { cableDied(); closeSecond(); retry2 = 0; sendChangeMessage(); } }
            if (out2 == nullptr && --retry2 <= 0) { secondType(); for (auto* t2 : { type2.get(), type2x.get() }) if (t2) t2->scanForDevices(); openSecond(); }
        }
        return;
    }
    if (--retry <= 0) { retry = 4; scan(); for (auto* t2 : { type2.get(), type2x.get() }) if (t2) t2->scanForDevices(); open(); }     // every two seconds
}

double LiveAudio::voiceLatency (const Voice& v) const
{
    double ms = 1000.0 * (out->getOutputLatencyInSamples() + v.proc->getLatencySamples()) / outRate + v.denoiser.latencyMs();
    if (duplex) return ms + 1000.0 * out->getInputLatencyInSamples() / outRate;
    const auto& d = mics[(size_t) v.source].dev; return d == nullptr ? 0.0 : ms + 1000.0 * d->getInputLatencyInSamples() / d->getCurrentSampleRate() + v.bridge.bufferedMs();
}
double LiveAudio::latencyMs() const
{
    if (st != State::running || out == nullptr || outRate <= 0) return 0;
    return isTwo() ? jmax (voiceLatency (voices[0]), voiceLatency (voices[1])) + 1000.0 * mixLimiter.latency() / outRate : voiceLatency (voices[0]);
}
double LiveAudio::sendLatencyMs() const
{
    if (cableOnly) return latencyMs(); if (st != State::running || out2 == nullptr) return 0;
    return latencyMs() - 1000.0 * out->getOutputLatencyInSamples() / outRate + bridge2.bufferedMs() + 1000.0 * out2->getOutputLatencyInSamples() / out2->getCurrentSampleRate();
}
int LiveAudio::dropouts() const
{
    int n = duplex && out != nullptr ? jmax (0, out->getXRunCount()) : 0;
    for (int i = 0; i < micCount(); ++i) { const auto& v = voices[(size_t) i]; n += duplex ? 0 : v.bridge.dropoutCount(); } return n;
}
bool LiveAudio::hasControlPanel() const { return out != nullptr && out->hasControlPanel(); }
void LiveAudio::showControlPanel() { if (out != nullptr && out->showControlPanel()) { close(); open(); } }
}
