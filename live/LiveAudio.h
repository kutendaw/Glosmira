// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// One or two microphones, each with its own engine -> mix -> physical output. Knows nothing about other applications' audio.
#pragma once
#include "Denoiser.h"
#include "DriftBridge.h"
#include "Processor.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace vfapp
{
class LiveAudio : public juce::ChangeBroadcaster, private juce::Timer, private juce::AudioIODeviceType::Listener
{
public:
    struct Config
    {
        juce::String driver { "shared" };                   // shared | fastmic | lowlatency | exclusive | asio
        juce::String input, output;                         // empty = system default
        juce::String output2;                               // optional second output (virtual microphone); empty = off
        int channel = 0; bool two = false; juce::String inputB; int channelB = 0;   // the optional second microphone; with the studio driver another channel of the same device
        double rate = 0; int buffer = 0;   // 0 = automatic
        juce::var toVar() const; static Config fromVar (const juce::var&);
        bool operator== (const Config&) const = default;
    };
    enum class State { stopped, running, waitingInput, waitingOutput, error };

    static constexpr int maxMics = 2;
    explicit LiveAudio (Processor&, Processor* secondMicrophone = nullptr);
    ~LiveAudio() override;

    void setConfig (const Config&);                         // reopens if running
    const Config& config() const { return cfg; }
    void start(); void stop();
    bool wanted() const { return wantRunning; }
    State status() const { return st; }
    juce::String errorText() const { return error; }

    static juce::StringArray drivers();
    juce::StringArray devices (bool inputs);
    juce::StringArray inputChannels (int mic = 0) const { return voices[(size_t) mic].channelNames; }
    juce::Array<double> rates() const { return rateList; }  // what can really be opened with the current driver and device
    juce::Array<int> buffers() const { return bufferList; }
    double listRate() const { return outRate > 0 ? outRate : shownRate; }
    void queryChoices();                                    // fills the lists while stopped
    double activeRate() const { return outRate; }
    int activeBuffer() const { return cfg.driver == "fastmic" && anyMic() != nullptr ? juce::roundToInt (anyMic()->getCurrentBufferSizeSamples() * outRate / anyMic()->getCurrentSampleRate()) : outBuffer; }
    static bool sharedOutput (const juce::String& driver) { return driver == "shared" || driver == "fastmic"; }
    void rescan();
    bool hasControlPanel() const; void showControlPanel();

    // Two microphones. With one, the voice takes exactly the path it always did.
    struct Strip { float db = 0, pan = 0; bool mute = false, solo = false; bool operator== (const Strip&) const = default; };   // pan -1 ... 1
    bool canUseTwo() const { return voices[1].proc != nullptr; }
    bool isTwo() const { return cfg.two && canUseTwo(); }  int micCount() const { return isTwo() ? 2 : 1; }
    Processor* processor (int mic) const { return voices[(size_t) mic].proc; }
    void setStrip (int mic, const Strip&); Strip strip (int mic) const { return voices[(size_t) mic].strip; }
    bool micMissing (int mic) const { return st == State::running && ! duplex && ! voices[(size_t) mic].live; }     // the other one keeps working
    bool sameSource() const;                                // both microphones are the same channel of the same device
    float takeInPeak (int mic) { return voices[(size_t) mic].inPeak.exchange (0); } float takeOutPeak (int mic) { return voices[(size_t) mic].outPeak.exchange (0); }

    /** Device-reported latency + bridge buffer + engine, in milliseconds; of the slower microphone if there are two. */
    double latencyMs() const; int dropouts() const;
    double sendLatencyMs() const;                           // the same up to the second output; 0 when it is not running
    // Second output: the same processed voice, for a chat program behind a virtual cable.
    enum class Second { off, running, unavailable };
    Second secondStatus() const { return cfg.output2.isEmpty() || st != State::running ? Second::off : cableOnly || out2 != nullptr ? Second::running : Second::unavailable; }
    bool isCableOnly() const { return cableOnly; }           // main output is gone, the voice goes straight to the second one
    /** A cable opened exclusively is invisible to programs that record what the computer plays (screen streams);
        opened shared, a stream would carry the voice a second time. */
    bool streamHearsSecond() const { return secondStatus() == Second::running && isCable (cfg.output2) && ! cablePrivate; }
    static bool isCable (const juce::String& name) { return name.containsIgnoreCase ("CABLE"); }
    juce::StringArray secondDevices();
    void setSendGain (float db) { sendGain = vf::dbToGain (juce::jlimit (-24.0f, 12.0f, db)); }
    void setSendMuted (bool m) { sendMuted = m; }  bool isSendMuted() const { return sendMuted; }
    /** Noise suppression of the microphone, before everything else: 0 off ... 4 maximum. */
    static constexpr int noiseLevels = Denoiser::levels;
    void setDenoise (int level, int mic = 0) { voices[(size_t) mic].noise = juce::jlimit (0, noiseLevels - 1, level); }
    int denoise (int mic = 0) const { return voices[(size_t) mic].noise; }
    void keepSending();                                     // a chosen second output runs for as long as the app does
    void toggleMain();                                      // Start/Stop, or only "hear myself" while a second output is chosen
    bool isMonitor() const { return monitor; }
    void setMonitor (bool on) { monitor = on; }             // hear yourself on the main output
    float takeSendPeak() { return sendPeak.exchange (0); }
    void pretendUnplugged (const juce::String& name) { hidden = name; listChanged = true; }   // tests only
    void useType (const juce::String& driver, std::unique_ptr<juce::AudioIODeviceType>);                       // tests only: made-up devices
    void setMuted (bool m) { muted = m; }                   // used by the hardware self-test

private:
    struct InputSide : juce::AudioIODeviceCallback
    {
        InputSide (LiveAudio& o, int i) : a (o), index (i) {}
        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
        void audioDeviceAboutToStart (juce::AudioIODevice*) override {} void audioDeviceStopped() override {}
        void audioDeviceError (const juce::String&) override { a.mics[(size_t) index].failed = true; } LiveAudio& a; int index;
    };
    struct OutputSide : juce::AudioIODeviceCallback
    {
        explicit OutputSide (LiveAudio& o) : a (o) {}
        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
        void audioDeviceAboutToStart (juce::AudioIODevice*) override {} void audioDeviceStopped() override {}
        void audioDeviceError (const juce::String&) override { a.failed = true; } LiveAudio& a;
    };
    struct SecondSide : juce::AudioIODeviceCallback
    {
        explicit SecondSide (LiveAudio& o) : a (o) {}
        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
        void audioDeviceAboutToStart (juce::AudioIODevice*) override {} void audioDeviceStopped() override {}
        void audioDeviceError (const juce::String&) override { a.failed2 = true; } LiveAudio& a;
    };
    struct Voice                                            // one microphone's own chain
    {
        Processor* proc = nullptr; Denoiser denoiser; std::atomic<int> noise { 0 }; DriftBridge bridge; juce::SpinLock lock; std::atomic<bool> live { false };    // lock: the audio thread only try-locks
        juce::String device; juce::StringArray channelNames; int source = 0, channel = 0, slot = 0;                  // slot: place among the opened channels
        Strip strip; std::atomic<float> gain { 1 }, pan { 0 }, inPeak { 0 }, outPeak { 0 }; std::atomic<bool> mute { false }, solo { false };
        vf::Ramp rampL, rampR, rampMono; juce::HeapBlock<float> l, r;
    };
    struct Mic { std::unique_ptr<juce::AudioIODevice> dev; std::atomic<bool> failed { false }; std::atomic<int> calls { 0 }; int last = -1, stalled = 0, retry = 0; };
    juce::AudioIODevice* anyMic() const { return mics[0].dev != nullptr ? mics[0].dev.get() : mics[1].dev.get(); }
    void takeChannels (juce::AudioIODevice&, const juce::String& name, int source, juce::BigInteger& bits); bool openMic (int, juce::String& e); void startMic (int); void closeMic (int); void watchMics();
    double voiceLatency (const Voice&) const; const float* runVoice (Voice&, const float* const* x, int nx, int offset, int n) noexcept; void mixVoices (int n) noexcept;
    std::unique_ptr<juce::AudioIODevice> openCable (double rate);
    juce::AudioIODeviceType* secondType(); void openSecond(); void closeSecond(); void cableDied(); void send (int n) noexcept;
    void readChoices (juce::AudioIODevice&, double rate); double rateFor (juce::AudioIODevice&) const; int bufferFor (juce::AudioIODevice&, int wanted, double rate) const;
    juce::AudioIODeviceType* type() { return typeFor (cfg.driver == "fastmic" ? "shared" : cfg.driver); }       // outputs
    juce::AudioIODeviceType* inType() { return typeFor (cfg.driver == "fastmic" ? "exclusive" : cfg.driver); }  // microphones
    juce::AudioIODeviceType* typeFor (const juce::String& driver); void scan(); juce::String resolve (const juce::String& name, bool input);
    bool open(); bool openDevices (bool viaCable, juce::String& e); bool mainIsBack(); void close(); void setState (State, const juce::String& = {});
    void timerCallback() override; void audioDeviceListChanged() override { listChanged = true; }

    std::array<Voice, maxMics> voices; std::array<Mic, maxMics> mics; vf::Limiter mixLimiter, sendLimiter; Config cfg; std::map<juce::String, std::unique_ptr<juce::AudioIODeviceType>> types;
    std::unique_ptr<juce::AudioIODevice> out; InputSide inSide { *this, 0 }, inSideB { *this, 1 }; OutputSide outSide { *this };
    std::unique_ptr<juce::AudioIODeviceType> type2, type2x; bool cablePrivate = false, privateFails = false; juce::uint32 cableSince = 0; std::unique_ptr<juce::AudioIODevice> out2; SecondSide secondSide { *this }; DriftBridge bridge2;
    juce::SpinLock sendLock; bool sending = false;          // the audio thread only ever try-locks
    std::atomic<float> sendGain { 1 }, sendPeak { 0 }; std::atomic<bool> sendMuted { false }, monitor { true }, failed2 { false };
    std::atomic<int> calls2 { 0 }; int last2 = 0, stalled2 = 0, retry2 = 0; vf::Ramp sendRamp, monitorRamp; juce::HeapBlock<float> tap;
    juce::HeapBlock<float> left, right; int scratch = 0; bool duplex = false, cableOnly = false; juce::String hidden;
    juce::Array<double> rateList; juce::Array<int> bufferList; double outRate = 0, shownRate = 0; int outBuffer = 0;
    juce::String openOutput, error; State st = State::stopped; bool wantRunning = false, listChanged = false; int retry = 0, stalled = 0;
    std::atomic<bool> failed { false }, muted { false }; std::atomic<int> outCalls { 0 }; int lastOut = 0;
};
}
