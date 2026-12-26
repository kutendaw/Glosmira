// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Processor.h"
#include "Strings.h"

namespace vfapp
{
using namespace juce; using vf::P;

String formatValue (const vf::ParamSpec& s, float v, bool loc)
{
    const auto u = [loc] (const char* en) { return " " + (loc ? tr (String ("unit.") + en) : String (en)); };
    switch (s.unit)
    {
        case vf::Unit::dB:      return (v > 0.04f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + u ("dB");
        case vf::Unit::Hz:      return v >= 1000 ? String (v / 1000, 2) + u ("kHz") : String (roundToInt (v)) + u ("Hz");
        case vf::Unit::ms:      return String (v, v < 10 ? 1 : 0) + u ("ms");
        case vf::Unit::seconds: return String (v, 2) + u ("s");
        case vf::Unit::percent: return String (roundToInt (v)) + " %";
        case vf::Unit::ratio:   return String (v, 1) + ":1";
        case vf::Unit::none:    break;
    }
    return String (v, 2);
}

static float parseValue (const vf::ParamSpec& s, const String& t)
{
    const auto lower = t.toLowerCase().replaceCharacter (',', '.');
    float v = lower.retainCharacters ("0123456789.-+").getFloatValue();
    if (s.unit == vf::Unit::ratio) v = lower.upToFirstOccurrenceOf (":", false, false).getFloatValue();
    if (s.unit == vf::Unit::Hz && (lower.contains ("k") || lower.contains (String::fromUTF8 ("\xd0\xba")))) v *= 1000;
    return v;
}

AudioProcessorValueTreeState::ParameterLayout Processor::layout (bool withFun)
{
    AudioProcessorValueTreeState::ParameterLayout l;
    for (const auto& s : vf::paramSpecs())
    {
        if (! withFun && s.id >= P::funOn && s.id <= P::funDrop) continue;
        const ParameterID id { s.key, 1 };
        if (s.kind == vf::Kind::toggle) l.add (std::make_unique<AudioParameterBool> (id, s.name, s.def > 0.5f));
        else if (s.kind == vf::Kind::choice)
            l.add (std::make_unique<AudioParameterChoice> (id, s.name, StringArray::fromTokens (s.choices, "|", ""), (int) s.def,
                                                           AudioParameterChoiceAttributes().withAutomatable (s.id != P::latencyMode)));
        else
        {
            NormalisableRange<float> r (s.min, s.max); if (s.centre > 0) r.setSkewForCentre (s.centre);
            const auto* sp = &s;
            l.add (std::make_unique<AudioParameterFloat> (id, s.name, r, s.def, AudioParameterFloatAttributes()
                .withStringFromValueFunction ([sp] (float v, int) { return formatValue (*sp, v, false); })
                .withValueFromStringFunction ([sp] (const String& t) { return parseValue (*sp, t); })));
        }
    }
    return l;
}

Processor::Processor (bool withFun)
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo())),
      state (*this, nullptr, "Glosmira", layout (withFun))
{
    for (const auto& s : vf::paramSpecs())
    {
        params[(size_t) s.id] = state.getParameter (s.key);
        raw[(size_t) s.id] = state.getRawParameterValue (s.key);
    }
    state.addParameterListener (vf::spec (P::latencyMode).key, this); steps.attach();
}
Processor::~Processor() { state.removeParameterListener (vf::spec (P::latencyMode).key, this); cancelPendingUpdate(); }

void Processor::setValue (P p, float v)
{
    if (! has (p)) return; auto& q = param (p); const float n = q.convertTo0to1 (vf::sanitise (p, v));
    if (q.getValue() != n) { q.beginChangeGesture(); q.setValueNotifyingHost (n); q.endChangeGesture(); }
}

bool Processor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
    const auto mono = AudioChannelSet::mono(), st = AudioChannelSet::stereo();
    return (in == mono && (out == mono || out == st)) || (in == st && out == st);
}

void Processor::prepareToPlay (double fs, int block)
{
    engine.prepare (fs); rate = fs;
    second.assign ((size_t) jmax (block, 8192), 0.0f);
    setLatencySamples (engine.latencyFor (roundToInt (value (P::latencyMode))));
}
void Processor::handleAsyncUpdate() { if (rate.load() > 0) setLatencySamples (engine.latencyFor (roundToInt (value (P::latencyMode)))); }

void Processor::processStereo (float* l, float* r, int n, double bpm, bool bypassed) noexcept
{
    for (const auto& s : vf::paramSpecs()) if (const auto* v = raw[(size_t) s.id]) values.set (s.id, v->load (std::memory_order_relaxed));
    if (bypassed) values.set (P::bypass, 1);
    engine.process (l, r, n, values, bpm);
}

void Processor::run (AudioBuffer<float>& b, bool bypassed)
{
    const int n = b.getNumSamples(), in = getTotalNumInputChannels(), out = getTotalNumOutputChannels();
    if (n == 0 || in == 0 || out == 0) return;
    double bpm = 0;
    if (auto* ph = getPlayHead()) if (const auto pos = ph->getPosition()) if (const auto t = pos->getBpm()) bpm = *t;
    if (out >= 2)
    {
        if (in == 1) b.copyFrom (1, 0, b, 0, 0, n);
        processStereo (b.getWritePointer (0), b.getWritePointer (1), n, bpm, bypassed);
        for (int c = 2; c < b.getNumChannels(); ++c) b.clear (c, 0, n);
        return;
    }
    for (int i = 0; i < n; i += (int) second.size())         // mono output: fold the stereo effects
    {
        const int k = jmin (n - i, (int) second.size()); auto* l = b.getWritePointer (0) + i;
        FloatVectorOperations::copy (second.data(), l, k);
        processStereo (l, second.data(), k, bpm, bypassed);
        for (int j = 0; j < k; ++j) l[j] = 0.5f * (l[j] + second[(size_t) j]);
    }
}
void Processor::processBlock (AudioBuffer<float>& b, MidiBuffer&) { run (b, false); }
void Processor::processBlockBypassed (AudioBuffer<float>& b, MidiBuffer&) { run (b, true); }

double Processor::getTailLengthSeconds() const
{
    double t = 0.05;
    if (value (P::reverbOn) > 0.5f) t += value (P::reverbDecay) + 0.2;
    if (value (P::delayOn) > 0.5f)
    {
        const double fb = value (P::delayFeedback) * 0.01;
        t += value (P::delayTime) * 0.001 * (fb > 0.001 ? jmin (100.0, 1 + std::log (0.001) / std::log (fb)) : 1.0);
    }
    return jmin (t, 60.0);
}

void Processor::getStateInformation (MemoryBlock& d)
{
    auto copy = state.copyState();
    for (auto child : copy)                                                          // a setting still at its default may have no number yet
        for (const auto& s : vf::paramSpecs())
            if (! child.hasProperty ("value") && has (s.id) && child["id"].toString() == s.key) child.setProperty ("value", value (s.id), nullptr);
    copy.setProperty ("version", 1, nullptr); copy.setProperty ("preset", presetName, nullptr);
    if (const auto xml = copy.createXml()) copyXmlToBinary (*xml, d);
}
void Processor::setStateInformation (const void* d, int size)
{
    const auto xml = getXmlFromBinary (d, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return;        // foreign or damaged data: keep current state
    auto tree = ValueTree::fromXml (*xml);
    for (auto child : tree)                                                          // never trust stored numbers
        for (const auto& s : vf::paramSpecs())
            if (child["id"].toString() == s.key) child.setProperty ("value", child.hasProperty ("value") ? vf::sanitise (s.id, (float) child["value"]) : s.def, nullptr);
    presetName = tree["preset"].toString();
    state.replaceState (tree); steps.forget();
    triggerAsyncUpdate();
}
}
