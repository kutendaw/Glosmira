# Licences

Glosmira is licensed under the **GNU AGPL, version 3 only** (see `LICENSE`, in the ready-made package `LICENSE.txt`). Paths below refer to the source code. Anyone who receives the program must also be able to get its source code. Private use needs nothing. Copyright 2026 Glosmira contributors.

| Component | Licence used | Cost |
|---|---|---|
| JUCE 9.0.7, with a small change in `juce_WASAPI_windows.cpp` (marked `Glosmira change`) | AGPLv3 only (the commercial option is *not* used) | free |
| Libraries bundled with JUCE: zlib, libpng, IJG jpeglib, libwebp, HarfBuzz, SheenBidi, LunaSVG, PlutoVG with parts of FreeType, FLAC, Ogg, Vorbis, Opus, LV2 | permissive (zlib, IJG, BSD, MIT, ISC, FreeType, Apache 2.0) | free |
| Steinberg plug-in SDK 3.8 (inside JUCE) | MIT | free |
| Steinberg audio driver headers (inside JUCE, app only) | GPLv3 option, see `licenses/GPL-3.0.txt` | free |
| RNNoise 0.2 with its trained network, unmodified (Glosmira) | BSD 3-Clause, see `external/rnnoise/COPYING`; the authors confirmed the same for the network ([issue 284](https://github.com/xiph/rnnoise/issues/284)) | free |
| Catch2 3.16.1 (tests only) | Boost Software License 1.0 | free |
| pluginval (external test tool, not included) | GPLv3 | free |
| Visual Studio Build Tools (compiler, not included) | Microsoft, proprietary; needs a Visual Studio licence, for which the free Community edition is enough for individuals and open source | free |
| VocalSet recordings (tests only, not included) | CC BY 4.0 | free |


The full texts are in `THIRD_PARTY_NOTICES.txt`; it must accompany the ready-made programs. The driver headers under GPLv3 may be combined with AGPLv3 code (section 13 of both licences). Because JUCE is used under the AGPL, Glosmira cannot be relicensed as closed source without a commercial JUCE licence and Steinberg's own agreement for the driver headers.

## Trademarks
![VST Compatible](images/vst_compatible.png) ![ASIO Compatible](images/asio_compatible.png)

The plug-in format is VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH. The program supports ASIO® drivers. ASIO is a registered trademark of Steinberg Media Technologies GmbH. The logos are Steinberg's official, unmodified artwork. The licence of Glosmira gives no rights to the names or the logos; anyone who uses them must follow Steinberg's guidelines for [VST](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/Usage+guidelines.html) and [ASIO](https://github.com/audiosdk/asio).

## Publishing
When publishing a ready-made program, publish the matching source code next to it (for example, the same tag on GitHub).

Names of products by others are used only where a licence requires it, to say what a component is or to state compatibility. Glosmira is not affiliated with, sponsored or endorsed by their owners.
