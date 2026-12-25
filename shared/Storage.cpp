// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Storage.h"

namespace vfapp
{
using namespace juce;

File dataFolder()
{
    if (const auto o = SystemStats::getEnvironmentVariable ("GLOSMIRA_DATA_DIR", {}); o.isNotEmpty()) return File (o);   // tests, portable use
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Glosmira");
}

bool writeJsonSafely (const File& file, const var& data)
{
    if (! file.getParentDirectory().createDirectory()) return false;
    TemporaryFile temp (file);
    if (! temp.getFile().replaceWithText (JSON::toString (data), false, false, "\n")) return false;
    if (file.existsAsFile() && JSON::parse (file).isObject()) file.copyFileTo (file.withFileExtension (file.getFileExtension() + ".bak"));
    return temp.overwriteTargetFileWithTemporary();
}

var readJsonSafely (const File& file, bool* recovered)
{
    if (recovered != nullptr) *recovered = false;
    if (auto v = JSON::parse (file); v.isObject()) return v;
    const auto backup = file.withFileExtension (file.getFileExtension() + ".bak");
    if (file.existsAsFile())
    {
        file.moveFileTo (file.withFileExtension (file.getFileExtension() + ".corrupt"));
        if (recovered != nullptr) *recovered = true;
    }
    if (auto v = JSON::parse (backup); v.isObject()) return v;
    return {};
}

Settings::Settings (const String& app) : file (dataFolder().getChildFile (app + ".settings"))
{
    const auto v = readJsonSafely (file, &recovered);
    data = v.getDynamicObject();
    if (data == nullptr) data = new DynamicObject();
}
var Settings::get (const Identifier& k, const var& fallback) const { return data->hasProperty (k) ? data->getProperty (k) : fallback; }
void Settings::set (const Identifier& k, const var& v) { if (! data->hasProperty (k) || data->getProperty (k) != v) { data->setProperty (k, v); dirty = true; } }
void Settings::resetToDefaults() { data = new DynamicObject(); dirty = true; save(); }
bool Settings::save()
{
    if (! dirty) return true;
    if (! writeJsonSafely (file, var (data.get()))) return false;
    dirty = false; return true;
}
}
