# User guide

## Glosmira
1. **Wear headphones**; with speakers the microphone can howl.
2. Open **Audio settings**, choose the microphone and the output, press **Start**.
3. Set **Input** so that loud singing peaks between −12 and −6 dB.
4. Pick a preset or build a sound from scratch.

Closing the window keeps the program in the tray. Quit from the tray icon's right-click menu or with *Quit Glosmira* in the audio settings. The delay to your headphones and to the second output is shown at the top, in the tray menu and in its tooltip.

**With a karaoke player:** both programs use the same output device; keep the driver on *WASAPI shared*. No virtual cable is needed. Exclusive mode would silence the player.

**Chat and games:** install a virtual audio cable driver (a separate product by others), choose your real microphone and headphones explicitly, set *Second output* to CABLE Input and the microphone in the chat program to CABLE Output. While a second output is chosen, your voice is sent for as long as the app is open, and the Start button becomes *To headphones*, which affects only your headphones. If the headphones are unplugged, sending resumes after a short pause (not with the studio driver), and they are picked up again when they return. *To chat* mutes only the second output.

**Screen sharing with sound:** the cable is opened exclusively, so a stream does not capture your voice a second time; other programs cannot play into that CABLE input meanwhile. If the cable is busy, a warning appears at the top. Keep *To headphones* off while streaming, because a stream does capture your headphones.

**Two microphones** (Glosmira only): *Audio settings* → *Second microphone*. With the studio driver of an audio interface both are channels of one interface; otherwise it may be another device or another channel. A bar appears with meters, volume, panorama, mute (M), solo (S) and noise suppression for each; *Microphone 1/2* switches the effect panel and *Both panels* shows them side by side. All effects and presets are separate. The voices are mixed to one stereo output through a common limiter (adds 1.5 ms); the second output gets the mono sum without panorama. If one microphone is unplugged the other keeps working (not with the studio driver, which is one device).

**Fast microphone** (a driver choice): Glosmira takes the microphone for itself and reads it in 3 ms blocks, which saved about 12 ms in our measurement. Other sounds keep playing, but other programs cannot use that microphone directly. If it crackles, choose 4 or 5 ms.

**Fun voices** (Glosmira only, not in the plugin): preset list → *Fun*, 22 voices such as a cheap mic from the 2000s, a helicopter, bad internet, chipmunk or robot. Adjust them in the *Fun* module. Their noise is sent even while you are silent.

**Noise suppression** (Glosmira only, the *Noise* button at the top): the open RNNoise network, running locally. *Light* touches the voice least and suits singing; *Medium* cleans fully; *Strong* also quietens pauses; *Maximum* makes pauses silent, including nearly all keyboard and mouse noise, for talking; clicks that land on a word are only slightly reduced, and the very start of a word after a pause may soften. While you talk the voice has priority, so clicks between words stay audible, only quieter. They add 20-30 ms. Fans, hiss and hum go well; music and other voices from speakers do not. From *Medium* up, high or soft sustained notes may be reduced. Do not combine it with noise suppression in the chat program itself. *Bypass* does not switch it off.

**Colour:** the *Colour* button at the top right recolours the whole window, in the app and in the plugin.

**Sample rate and buffer:** in *Audio settings*; *Automatic* is right almost always. In WASAPI shared mode any rate from 44.1 to 192 kHz and buffers of 10 to 40 ms are available. A larger buffer adds delay and helps only against crackling.

**Latency:** the *Latency* switch only changes the engine's share (31.5 ms, 16.5 ms, or 1.5 ms with *No correction*, where pitch correction does not work). An audio interface with its own studio driver gives the lowest total.

## Plug-in
![VST Compatible](images/vst_compatible.png)

Format: VST® 3, 64-bit. VST is a registered trademark of Steinberg Media Technologies GmbH.

Insert Glosmira first on the vocal track. Every parameter except the latency mode can be automated. Settings are saved with the project.

## Pitch correction
Set the song's **key** and **scale**, or leave *Chromatic* if unsure. Natural: Amount 70–85 %, Speed 35–55 %, Humanize 25–50 %. Tighter: Amount 100 %, Speed 65–80 %, Humanize 0–15 %. Amount above 100 % turns into a hard, robotic pitch effect. Keep Vibrato at 100 %. It expects a single voice without backing music.

## Equaliser
The live spectrum of the voice (after the EQ) moves behind the curve. **Auto** makes a band dynamic: it works only while its own range is louder than *Threshold*, and *Gain* is the most it may do. Example: 250 Hz, −6 dB, Auto removes boom on loud low notes and leaves soft ones alone. The pale line is the limit, the bright one is what happens now, the orange dot moves with the voice.

## Presets
The program starts neutral. An asterisk marks modified settings. Factory presets cannot be overwritten; *Restore factory values* undoes changes. The plugin and Live keep separate lists; use *Copy to…* or export/import to exchange presets.
