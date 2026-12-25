// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Presets.h"
#include "Storage.h"
#include "Strings.h"
#include <BinaryData.h>

namespace vfapp
{
using namespace juce; using vf::P;
static const String factoryPrefix = "factory:";

Presets::Presets (const String& app)
{
    const auto root = dataFolder().getChildFile ("Presets");
    folder = root.getChildFile (app); otherFolder = root.getChildFile (app == "Live" ? "Plugin" : "Live");
    const auto v = JSON::parse (String::fromUTF8 (BinaryData::factory_presets_json, BinaryData::factory_presets_jsonSize));
    if (auto* a = v["presets"].getArray()) for (auto& p : *a) if (app == "Live" || ! (bool) p["fun"]) factoryList.push_back ({ p["id"].toString(), p["params"], (bool) p["fun"] });
}
bool Presets::isSessionParameter (P p) { return p == P::bypass || p == P::inputGain || p == P::latencyMode; }
bool Presets::validName (const String& n)
{
    static const StringArray reserved { "CON", "PRN", "AUX", "NUL" };
    return n.trim() == n && n.isNotEmpty() && n.length() <= 60 && ! n.containsAnyOf ("\\/:*?\"<>|\t\r\n") && ! n.endsWithChar ('.')
        && ! n.startsWithChar ('.') && ! reserved.contains (n.toUpperCase());
}
StringArray Presets::custom() const
{
    StringArray r; for (const auto& f : folder.findChildFiles (File::findFiles, false, "*.glospreset")) r.add (f.getFileNameWithoutExtension());
    r.sortNatural(); return r;
}
void Presets::apply (Processor& pr, const var& params)
{
    for (const auto& s : vf::paramSpecs())
    {
        if (isSessionParameter (s.id)) continue;
        const Identifier id (s.key);
        if (params.hasProperty (id)) pr.setValue (s.id, (float) params[id]);
        else if (s.id != P::pitchKey && s.id != P::pitchScale) pr.setValue (s.id, s.def);
    }
}
var Presets::capture (const Processor& pr)
{
    auto* o = new DynamicObject();
    for (const auto& s : vf::paramSpecs()) if (! isSessionParameter (s.id) && pr.has (s.id)) o->setProperty (s.key, pr.value (s.id));
    return o;
}
void Presets::loadNeutral (Processor& p) { apply (p, new DynamicObject()); p.presetName = {}; }
void Presets::loadFactory (Processor& p, int i) const
{
    if (isPositiveAndBelow (i, (int) factoryList.size())) { apply (p, factoryList[(size_t) i].params); p.presetName = factoryPrefix + factoryList[(size_t) i].id; }
}
var Presets::paramsOf (const String& id) const
{
    if (id.startsWith (factoryPrefix)) { for (auto& f : factoryList) if (factoryPrefix + f.id == id) return f.params; return {}; }
    if (! validName (id)) return {};
    return JSON::parse (fileFor (id))["params"];
}
bool Presets::loadCustom (Processor& p, const String& name) const
{
    if (! validName (name)) return false;
    const auto v = readJsonSafely (fileFor (name))["params"];
    if (! v.isObject()) return false;
    apply (p, v); p.presetName = name; return true;
}
bool Presets::save (const Processor& p, const String& name) const
{
    if (! validName (name)) return false;
    auto* o = new DynamicObject(); const var v (o);
    o->setProperty ("format", "GlosmiraPreset"); o->setProperty ("version", 1); o->setProperty ("name", name); o->setProperty ("params", capture (p));
    return writeJsonSafely (fileFor (name), v);
}
bool Presets::rename (const String& a, const String& b) const
{
    if (! validName (a) || ! validName (b) || ! fileFor (a).existsAsFile()) return false;
    if (! a.equalsIgnoreCase (b) && fileFor (b).exists()) return false;
    if (! fileFor (a).moveFileTo (fileFor (b))) return false;
    fileFor (a).withFileExtension (".glospreset.bak").deleteFile(); return true;
}
bool Presets::remove (const String& n) const
{
    if (! validName (n) || ! fileFor (n).existsAsFile()) return false;
    fileFor (n).withFileExtension (".glospreset.bak").deleteFile();
    return fileFor (n).moveToTrash() || fileFor (n).deleteFile();
}
bool Presets::exportTo (const String& n, const File& f) const { return validName (n) && fileFor (n).copyFileTo (f); }
String Presets::importFrom (const File& f) const
{
    const auto v = JSON::parse (f);
    if (v["format"].toString() != "GlosmiraPreset" || ! v["params"].isObject()) return {};
    auto base = f.getFileNameWithoutExtension(); if (! validName (base)) return {};
    auto name = base; for (int i = 2; fileFor (name).exists(); ++i) name = base + " " + String (i);
    return writeJsonSafely (fileFor (name), v) ? name : String();
}
bool Presets::copyToOtherApp (const String& n) const
{
    return validName (n) && otherFolder.createDirectory() && fileFor (n).copyFileTo (otherFolder.getChildFile (n + ".glospreset"));
}
bool Presets::restoreFactory (Processor& p) const
{
    for (int i = 0; i < (int) factoryList.size(); ++i) if (p.presetName == factoryPrefix + factoryList[(size_t) i].id) { loadFactory (p, i); return true; }
    return false;
}
bool Presets::isModified (const Processor& p) const
{
    const auto v = p.presetName.isEmpty() ? var (new DynamicObject()) : paramsOf (p.presetName);
    if (! v.isObject()) return false;
    for (const auto& s : vf::paramSpecs())
    {
        if (isSessionParameter (s.id) || ! p.has (s.id)) continue;
        const bool has = v.hasProperty (Identifier (s.key));
        if (! has && (s.id == P::pitchKey || s.id == P::pitchScale)) continue;
        if (std::abs (p.value (s.id) - (has ? (float) v[Identifier (s.key)] : s.def)) > (s.max - s.min) * 1.0e-4f) return true;
    }
    return false;
}
String Presets::displayName (const Processor& p) const
{
    auto n = p.presetName.isEmpty() ? tr ("preset.manual") : p.presetName.startsWith (factoryPrefix) ? tr ("preset." + p.presetName.fromFirstOccurrenceOf (":", false, false)) : p.presetName;
    return p.presetName.isNotEmpty() && isModified (p) ? n + " *" : n;
}
}
