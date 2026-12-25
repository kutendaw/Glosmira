# Building

All tools are free of charge.

1. Install **Visual Studio Build Tools 2022** with the *Desktop development with C++* workload (includes CMake, Ninja and the Windows SDK). Its terms require a Visual Studio licence; the free Community edition is enough for individuals and open source:
   `winget install Microsoft.VisualStudio.2022.BuildTools --override "--passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"`
2. Dependencies are already in `external/`: JUCE 9.0.7 (contains the plug-in and driver headers), RNNoise 0.2 and Catch2 3.16.1. JUCE carries one local change, marked `Glosmira change` in `juce_WASAPI_windows.cpp`: shared mode honours buffers larger than 10 ms. Reapply it when updating JUCE.
3. Run:

| Command | Result |
|---|---|
| `scripts\build.cmd` | everything, Release, in `build\` |
| `scripts\build.cmd plugin` | one target (also `app`, `vf_core_tests`, `vf_app_tests`, `vf_render`) |
| `scripts\test.cmd` | all automated tests, in parallel |
| `scripts\package.cmd` | fills `dist\` |

Core only, without JUCE: `cmake -S . -B build-core -DGLOSMIRA_BUILD_APPS=OFF`.
