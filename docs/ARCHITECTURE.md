# Architecture

```
core/     DSP and engine. Standard C++20 only: no JUCE, no UI, no OS calls
  dsp/      ramps, SVF filters, sinc reader, EQ, compressor, de-esser, saturation, delay, reverb, limiter
  pitch/    PitchDetector -> PitchCorrector -> PsolaShifter
  engine/   parameter table, VocalEngine (chain, dry/wet, bypass, telemetry)
shared/   JUCE layer used by both products: Processor, Presets, Storage, Strings, MainView
plugin/   plug-in adapter      live/  devices, clock-drift bridge, window, tray
resources/  factory presets, en/ru texts      tests/  tools/
```

`core/engine/Parameters.cpp` is the single parameter list; plug-in parameters, UI, presets and validation derive from it. Module order is an array in `VocalEngine`.

## Pitch correction
**Detector.** Running normalised autocorrelation (the YIN / McLeod family) at about 24 kHz, updated every sample, evaluated every 2 ms, 60–1400 Hz. The window grows with the period, so high notes react faster. Octave protection: a penalty for longer periods that depends on how clean the tone is, continuity, and longer confirmation of octave jumps.

**Corrector.** Works on the slow centre of a note (mean over about one vibrato cycle), not on the raw pitch, so vibrato and scoops pass through. A new note must be held past the boundary for 24–72 ms depending on distance; until then the correction stays frozen, which keeps glides natural.

**Shifter.** Pitch-synchronous overlap-add. Marks are chained by cross-correlation; output between marks is a crossfade whose weights always sum to one. Formants and duration are preserved. With zero shift the output is the delayed input. Unvoiced sound passes through unshifted.

*Why not a phase vocoder:* it smears consonants, sounds "phasey" and needs longer windows for low voices. *Why not resampling:* it moves formants and duration.

## Latency
| Mode | Pitch | Limiter look-ahead | Total |
|---|---|---|---|
| High quality | 30 ms | 1.5 ms | 31.5 ms |
| Low latency | 15 ms | 1.5 ms | 16.5 ms |
| No correction | 0 | 1.5 ms | 1.5 ms |

It is constant whether modules are on or off, so DAW compensation never jumps. The low mode reuses an earlier cycle for voices below roughly 120 Hz.

## Real-time safety
`process()` does not allocate (tested), lock or touch files. Parameters are atomics, continuous ones are ramped, modules switch with a 12 ms fade. NaN, infinity and denormals are neutralised.

## The Glosmira app
Microphone and output usually have different clocks. WASAPI devices are opened separately and joined by `DriftBridge`, a lock-free FIFO with a slowly steered resampler. The studio driver of an audio interface uses one duplex device. An optional second output (WASAPI; a virtual cable is opened exclusively, see below) gets a copy of the processed voice through its own bridge; its failures never touch the main output. If the main output disappears, the second one drives the engine directly until a trial open of the main output succeeds. Glosmira installs no virtual device itself. Missing or stalled devices are retried every two seconds. No other application's audio is touched.

## Data
`%APPDATA%\Glosmira`: `Plugin.settings`, `Live.settings`, `Presets\Plugin`, `Presets\Live`. Writes are atomic with one backup; damaged files are set aside as `.corrupt`. The plug-in's sound settings live in the DAW project.

## Two microphones and the private cable
`LiveAudio` owns two `Voice`s: input bridge, noise suppression and a complete `Processor` each. With one microphone the second is not run and the signal path is unchanged. With two, `mixVoices` applies volume, balance, mute and solo with 20 ms ramps and limits the sum (stereo for the main output, mono for the second one). The studio driver opens both channels on the duplex device; other drivers open one or two devices, and `watchMics` reopens a lost one without touching the other. A virtual cable is opened in WASAPI exclusive mode first, because process loopback, which screen sharing uses, does not capture exclusive streams; shared mode is the fallback and raises a warning.
