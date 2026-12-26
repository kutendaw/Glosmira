# User guide

## Glosmira
1. **Wear headphones**; with speakers the microphone can howl.
2. Open **Audio settings**, choose the microphone and the output, press **Start**.
3. Set **Input** so that loud singing peaks between −12 and −6 dB.
4. Pick a preset or build a sound from scratch.

Closing the window keeps the program in the tray. Quit from the tray icon's right-click menu or with *Quit Glosmira* in the audio settings. The delay to your headphones and to the second output is shown at the top, in the tray menu and in its tooltip.

**With a karaoke player:** both programs use the same output device; keep the driver on *WASAPI shared*. No virtual cable is needed. Exclusive mode would silence the player.

**Chat and games:** install a virtual audio cable driver (a separate product by others), choose your real microphone and headphones explicitly, set *Second output* to CABLE Input and the microphone in the chat program to CABLE Output. While a second output is chosen, your voice is sent for as long as the app is open, and the Start button becomes *To headphones*, which affects only your headphones. If the headphones are unplugged, sending resumes after a short pause (not with an ASIO® driver), and they are picked up again when they return. *To chat* mutes only the second output.

**Screen sharing with sound:** the cable is opened exclusively, so a stream does not capture your voice a second time; other programs cannot play into that CABLE input meanwhile. If the cable is busy, a warning appears at the top. Keep *To headphones* off while streaming, because a stream does capture your headphones.

**Two microphones** (Glosmira only): *Audio settings* → *Second microphone*. With the ASIO driver of an audio interface both are channels of one interface; otherwise it may be another device or another channel. A bar appears with meters, volume, panorama, mute (M), solo (S) and noise suppression for each; *Microphone 1/2* switches the effect panel and *Both panels* shows them side by side. All effects and presets are separate. The voices are mixed to one stereo output through a common limiter (adds 1.5 ms); the second output gets the mono sum without panorama. If one microphone is unplugged the other keeps working (not with ASIO, which is one device).

**Fast microphone** (a driver choice): Glosmira takes the microphone for itself and reads it in 3 ms blocks, which saved about 12 ms in our measurement. Other sounds keep playing, but other programs cannot use that microphone directly. If it crackles, choose 4 or 5 ms.

**Fun voices** (Glosmira only, not in the plugin): preset list → *Fun*, 22 voices such as a cheap mic from the 2000s, a helicopter, bad internet, chipmunk or robot. Adjust them in the *Fun* module. Their noise is sent even while you are silent.

**Noise suppression** (Glosmira only, the *Noise* button at the top): the open RNNoise network, running locally. *Light* touches the voice least and suits singing; *Medium* cleans fully; *Strong* also quietens pauses; *Maximum* makes pauses silent, including nearly all keyboard and mouse noise, for talking; clicks that land on a word are only slightly reduced, and the very start of a word after a pause may soften. While you talk the voice has priority, so clicks between words stay audible, only quieter. They add 20-30 ms. Fans, hiss and hum go well; music and other voices from speakers do not. From *Medium* up, high or soft sustained notes may be reduced. Do not combine it with noise suppression in the chat program itself. *Bypass* does not switch it off.

**Colour:** the *Colour* button at the top right recolours the whole window, in the app and in the plugin.

**Sample rate and buffer:** in *Audio settings*; *Automatic* is right almost always. In WASAPI shared mode any rate from 44.1 to 192 kHz and buffers of 10 to 40 ms are available. A larger buffer adds delay and helps only against crackling.

**Latency:** the *Latency* switch only changes the engine's share (31.5 ms, 16.5 ms, or 1.5 ms with *No correction*, where pitch correction does not work). An audio interface with its own ASIO driver usually gives the lowest total.

## Lowest latency
The most useful steps come first. The delay is shown at the top of the window; check it after each step.

1. **Pitch Correction panel → *Latency* list → *No correction*.** Switching the panel off with its toggle is not enough: the delay stays the same.
2. **Noise → *Off*.** Every level adds 20–30 ms.
3. ***Audio settings* → *Driver* → *Fast microphone***, *Buffer size* → *Automatic*. If you have an audio interface with an ASIO driver, try *ASIO* with a small buffer instead.
4. **Second microphone:** switch it off if you do not need it; it costs another 1.5 ms.
5. **Use wired headphones.** Bluetooth adds its own delay, often more than 100 ms, which the program may not show.

What it brings (one Windows 11 computer, noise suppression off, as reported by the drivers; yours will differ):

| *Latency* | WASAPI shared | Fast microphone |
|---|---|---|
| Low latency | about 60 ms | about 48 ms |
| **No correction** | about 45 ms | **about 34 ms** |

![ASIO Compatible](images/asio_compatible.png)

Expected delay with ASIO (**an estimate, not a measurement**: 48 kHz, noise suppression off, a typical interface):

| *Latency* | Buffer of 64 samples | Buffer of 128–256 samples |
|---|---|---|
| **No correction** | about 6–10 ms | about 9–18 ms |
| Low latency | about 21–25 ms | about 24–33 ms |

The real figure depends on the interface and its driver and has not been tested on real hardware yet; the window shows what your driver reports. ASIO is a registered trademark of Steinberg Media Technologies GmbH.

**What you give up:**
- **No correction:** the voice is not pulled to the notes, and voice size does not work either. Harmony works; key and scale serve only it. EQ, compressor, reverb, fun voices and the rest work.
- **Noise off:** fans, keyboard and room noise are audible.
- **Fast microphone** takes the whole microphone. Other programs cannot use it directly; choose CABLE Output in the chat. It does not work with every microphone; if it does not start, go back to *WASAPI shared*.
- **A small buffer** may crackle, especially on a busy computer. If you hear crackling or the *Dropouts* counter grows, choose 4 or 5 ms.
- **Other people** in a chat hear you later than you hear yourself: the cable, the chat program and the internet add their share. In conversation this is rarely noticeable, so for chat alone you need not give up noise suppression or correction.

## Plug-in
![VST Compatible](images/vst_compatible.png)

Format: VST® 3, 64-bit. VST is a registered trademark of Steinberg Media Technologies GmbH.

Insert Glosmira first on the vocal track. Every parameter except the latency mode can be automated. Settings are saved with the project.

## Pitch correction
Set the song's **key** and **scale**, or leave *Chromatic* if unsure. Natural: Amount 70–85 %, Speed 35–55 %, Humanize 25–50 %. Tighter: Amount 100 %, Speed 65–80 %, Humanize 0–15 %. Amount above 100 % turns into a hard, robotic pitch effect. Keep Vibrato at 100 %. It expects a single voice without backing music.

## Harmony
Backing vocals made from your own voice, in the program and in the plug-in.

1. Choose the **key** and **scale** of the song in the *Pitch Correction* panel. Correction itself may be off. With *Chromatic* the voices keep a fixed distance from you, and some notes will not fit the song.
2. Switch **Harmony** on and choose what **Voice 1** sings. Start with *Third up*.
3. Add **Voice 2** if you like, for example *Third down* or *Octave down*.
4. Set the levels: backing vocals are usually clearly quieter than the lead. The sum gets louder, so switch the **Limiter** on.

| Control | What it does |
|---|---|
| Voice 1, Voice 2 | what the added voice sings compared to you; *Off* removes it |
| Level 1, 2 | how loud it is |
| Width | moves the first voice left and the second right |
| Humanize | a little pitch drift, as with real singers |

Harmony does not add delay to your own voice: the backing voices simply come in a few hundredths of a second later, as people do. Their notes appear as pale lines in the pitch display. Their consonants are quieter on purpose. The module expects one singing voice: talking, noise and music from speakers give odd results. Ready-made examples: the presets *Vocal with Backing* and *Trio*.

## Voice size
The **Size** knob changes how big the speaker seems while the note stays the same. Left is bigger and darker, right is smaller and brighter, 0 % changes nothing. Up to about ±40 % sounds natural; beyond that it becomes a special effect. It adds no delay and is not available with *No correction*. Hissing consonants are not changed. Ready-made example: the preset *Bigger Voice*.

## Undo and redo
The arrows at the top left, next to *i*, undo and redo your changes, up to 100 steps; Ctrl+Z and Ctrl+Y work too. Choosing a preset is one step and can be undone. *Bypass* and DAW automation are not steps. The steps are not kept when the program closes. With two microphones, each has its own.

## Equaliser
The live spectrum of the voice (after the EQ) moves behind the curve. **Auto** makes a band dynamic: it works only while its own range is louder than *Threshold*, and *Gain* is the most it may do. Example: 250 Hz, −6 dB, Auto removes boom on loud low notes and leaves soft ones alone. The pale line is the limit, the bright one is what happens now, the orange dot moves with the voice.

## Effects
Order: pitch correction, voice size and harmony → fun voices (Glosmira only) → equaliser → de-esser → compressor → saturation → doubler → delay → reverb → dry/wet → output → limiter. Each one is switched on separately.

| Effect | In plain words | When to use it |
|---|---|---|
| **Voice size** | makes the voice bigger or smaller without changing the note | you want to sound weightier or younger |
| **Harmony** | adds one or two backing voices made from your own | choruses, karaoke, covers |
| **Equalizer** | makes some frequencies louder and others quieter | the voice booms, sounds dull or too harsh |
| **De-Esser** | softens sharp "s", "sh" and "ts" sounds | sibilants hurt the ear |
| **Compressor** | evens out the volume: loud parts become quieter | you go from shouting to whispering; the voice gets lost in the music |
| **Saturation** | adds overtones, from slight warmth to clear distortion | the voice sounds thin or too clean |
| **Doubler** | adds two quiet copies of the voice, left and right | you want a wide, full sound |
| **Delay** | echo: the voice repeats after a set time | singing and special effects |
| **Reverb** | gives a sense of space, from a room to a hall | the voice sounds too dry |
| **Limiter** | keeps the sound below the *Ceiling* | best left on all the time |

For talking in a chat, the equaliser, de-esser and compressor are usually enough. Echo and reverb make speech harder to understand.

### Effect controls
The program shows a hint too when you point at a control. Double-click a control to reset it; you can also type a value.

**De-Esser**
- **Frequency:** sibilants are looked for above it. Start at 6 kHz.
- **Threshold:** how loud they must be before the effect acts. Lower means more often.
- **Reduction:** the most they are turned down. If you start to lisp, use less.
- **Intensity:** how sharply the effect reacts.

**Compressor**
- **Threshold:** everything louder than this is compressed.
- **Ratio:** how strongly. 3:1 is moderate, 8:1 and more is very dense.
- **Attack:** how fast compression starts. Too fast makes the voice lifeless.
- **Release:** how fast it lets go. If the volume audibly pumps, raise it.
- **Knee:** higher makes the start of compression softer and less noticeable.
- **Makeup:** restores the loudness lost to compression. It raises background noise along with the voice.

**Saturation**
- **Drive:** the strength of the effect.
- **Harmonics:** higher gives a warmer colour.
- **Level:** the volume after the effect.

**Doubler** (audible in stereo only)
- **Level:** how loud the copies are.
- **Width:** how far they are spread left and right.
- **Detune:** higher sounds more like several singers.

**Delay** (an echo; not the *Latency* list of the pitch correction)
- **Time:** the pause between repeats.
- **Tempo sync** and **Division:** repeats in time with the song. The tempo comes from the DAW; the standalone program has none and uses milliseconds.
- **Feedback:** higher makes the echo last longer.
- **Mix:** how much echo is added.

**Reverb**
- **Room size:** the size of the space.
- **Decay:** how many seconds the tail lasts.
- **Pre-delay:** a pause before the reverb that keeps words clear.
- **Damping:** higher makes the tail darker and softer.
- **Mix:** how much reverb is added. Start at 10–15 %.

**Levels**
- **Input** and **Output:** the volume before and after processing.
- **Dry/Wet:** 0 % is the original voice, 100 % the fully processed one.
- **Limiter** and **Ceiling:** the loudest level allowed at the output.

## Presets
The program starts neutral. An asterisk marks modified settings. Factory presets cannot be overwritten; *Restore factory values* undoes changes. The plugin and Live keep separate lists; use *Copy to…* or export/import to exchange presets.
