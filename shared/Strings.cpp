// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Strings.h"
#include <BinaryData.h>

namespace vfapp
{
using namespace juce;
Strings& Strings::get() { static Strings s; return s; }
Strings::Strings() { english = current = load ("en"); }
var Strings::load (const String& c)
{
    return JSON::parse (c == "ru" ? String::fromUTF8 (BinaryData::ru_json, BinaryData::ru_jsonSize) : String::fromUTF8 (BinaryData::en_json, BinaryData::en_jsonSize));
}
String Strings::systemLanguage() { return SystemStats::getUserLanguage().startsWithIgnoreCase ("ru") ? "ru" : "en"; }
void Strings::setLanguage (const String& c)
{
    const String wanted = c == "ru" ? "ru" : "en";
    if (wanted == code) return;
    code = wanted; current = load (code); sendSynchronousChangeMessage();
}
String Strings::text (const String& key) const
{
    const Identifier id (key);
    if (current.hasProperty (id)) return current[id].toString();
    if (english.hasProperty (id)) return english[id].toString();
    return key;
}
}
