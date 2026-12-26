# Glosmira

Real-time voice processing with natural pitch correction for Windows 10/11 (64-bit). Free and open source. [Русская версия ниже](#по-русски).

![Glosmira](docs/images/main_en.png)

- **Glosmira**, a standalone program: microphone → effects → headphones, and optionally voice chat or games through a virtual audio cable. Up to two microphones, each with its own effects.
- **Glosmira plug-in**: the same engine as an effect plug-in for your DAW (64-bit, Windows).

Pitch correction, harmony voices, voice size (formants), dynamic EQ, de-esser, compressor, saturation, doubler, delay, reverb, limiter; undo and redo; the program also has noise suppression and fun voices. Everything runs on your computer: no account, no network access, no recording.

## Plug-in for your DAW
<img src="docs/images/vst_compatible.png" alt="VST Compatible" width="150" align="left">

**Format: VST® 3** · 64-bit · Windows 10/11

Put Glosmira first on the vocal track: natural pitch correction and the whole effect chain in one window. Almost every parameter can be automated, and the settings are saved with your project.

<br clear="left">

## Install
Download the archive from [Releases](https://github.com/kutendaw/Glosmira/releases/latest), unpack it and run `Install.cmd`: it installs both the program and the plug-in. The program is not digitally signed, so Windows may show a warning.

## Being heard in voice chat and games
This needs a virtual audio cable, for example [VB-CABLE](https://vb-audio.com/Cable/). It is a separate product by another author, with its own terms, and is not included in Glosmira.

1. Install the cable and restart the computer.
2. In Glosmira: *Audio settings* → *Second output* → **CABLE Input**.
3. In the chat or game, choose **CABLE Output** as the microphone.

The DAW plug-in, listening in headphones and karaoke work without a cable.

## Audio interfaces
<img src="docs/images/asio_compatible.png" alt="ASIO Compatible" width="130" align="left">

**Driver: ASIO®** · in the standalone program

If your audio interface has an ASIO driver, choose it in *Audio settings* → *Driver*. The microphone and the headphones then work through one device with short buffers, which usually means less delay than the standard Windows drivers.

<br clear="left">

Expected delay with ASIO (**an estimate, not a measurement**: 48 kHz, noise suppression off, a typical interface):

| *Latency* | Buffer of 64 samples | Buffer of 128–256 samples |
|---|---|---|
| **No correction** | about 6–10 ms | about 9–18 ms |
| Low latency | about 21–25 ms | about 24–33 ms |

The real figure depends on the interface and its driver; we have not tested one yet. If you try it, please report the interface model, the buffer size and the delay shown at the top of the window in [Issues](https://github.com/kutendaw/Glosmira/issues).

## Lowest latency
Set *Latency* to **No correction**, *Noise* to **Off** and the driver to **Fast microphone**: about 34 ms instead of 60 ms on our test computer. The price: no pitch correction, no noise removal, and other programs cannot use that microphone directly. [Step by step, with all the trade-offs](docs/USER_GUIDE.en.md#lowest-latency).

## More

[User guide](docs/USER_GUIDE.en.md) · [Building](docs/BUILD.md) · [Architecture](docs/ARCHITECTURE.md) · [Licences](docs/LICENSES.md) · [Tests and known limits (Russian)](docs/TESTING.md)

Status: tested on one Windows 11 computer and in plug-in test hosts; not yet tried in common music software or with a studio audio interface.

**Please use it responsibly.** Do not use voice effects to deceive or harass people or to pass yourself off as someone else. You are responsible for following the law and the rules of the services you use. (This is a request, not a condition of the licence.)

## По-русски
Обработка голоса в реальном времени с естественной коррекцией высоты. Бесплатно, с открытым кодом.

- **Программа Glosmira**: микрофон → обработка → наушники, а через виртуальный аудиокабель ещё голосовой чат и игры. До двух микрофонов, у каждого свои эффекты.
- **Плагин Glosmira**: тот же движок как плагин эффектов для вашей DAW (64-bit, Windows).

Коррекция высоты, гармонии (бэк-вокал из вашего же голоса), тембр, эквалайзер, де-эссер, компрессор, сатурация, дублер, эхо, реверберация, лимитер, отмена действий; в программе ещё шумодав и забавные голоса. Всё работает на вашем компьютере: без регистрации, интернета и записи голоса.

### Плагин для вашей DAW
<img src="docs/images/vst_compatible.png" alt="VST Compatible" width="150" align="left">

**Формат: VST® 3** · 64-bit · Windows 10/11

Поставьте Glosmira первым эффектом на дорожку с голосом: естественная коррекция высоты и вся цепочка обработки в одном окне. Почти все параметры можно автоматизировать, а настройки сохраняются вместе с проектом.

<br clear="left">

### Установка
Скачайте архив из раздела [Releases](https://github.com/kutendaw/Glosmira/releases/latest), распакуйте и запустите `Install.cmd`: он установит и программу, и плагин.

### Чтобы вас слышали в чате и играх
Нужен виртуальный аудиокабель, например [VB-CABLE](https://vb-audio.com/Cable/). Это отдельная программа другого автора со своими условиями, в Glosmira она не входит.

1. Установите кабель и перезагрузите компьютер.
2. В Glosmira: «Настройки звука» → «Второй выход» → **CABLE Input**.
3. В чате или игре выберите микрофоном **CABLE Output**.

Для плагина в DAW, прослушивания в наушниках и караоке кабель не нужен.

### Звуковые интерфейсы
<img src="docs/images/asio_compatible.png" alt="ASIO Compatible" width="130" align="left">

**Драйвер: ASIO®** · в программе Glosmira

Если у вашего звукового интерфейса есть драйвер ASIO, выберите его: «Настройки звука» → «Драйвер». Микрофон и наушники будут работать через одно устройство с короткими буферами, и задержка обычно меньше, чем со стандартными драйверами Windows.

<br clear="left">

Ожидаемая задержка через ASIO (**это расчёт, а не замер**: 48 кГц, шумодав выключен, обычный интерфейс):

| «Задержка» | Буфер 64 | Буфер 128–256 |
|---|---|---|
| **Без коррекции** | около 6–10 мс | около 9–18 мс |
| Низкая | около 21–25 мс | около 24–33 мс |

Настоящая задержка зависит от интерфейса и его драйвера, на реальном оборудовании мы её ещё не проверяли. Если попробуете, напишите в [Issues](https://github.com/kutendaw/Glosmira/issues) модель интерфейса, размер буфера и задержку, которая показана вверху окна.

### Самая маленькая задержка
Выберите «Задержка» → **«Без коррекции»**, «Шумодав» → **«Выключен»**, «Драйвер» → **«Быстрый микрофон»**: на нашем компьютере вышло около 34 мс вместо 60. Цена: нет коррекции высоты и очистки шума, а другие программы не могут взять звук прямо с этого микрофона. [По шагам и со всеми ограничениями](docs/USER_GUIDE.ru.md#самая-маленькая-задержка).

### Ещё
[Подробнее об установке](docs/INSTALL.ru.md) · [Руководство](docs/USER_GUIDE.ru.md) · [Проверка и ограничения](docs/TESTING.md)

**Пользуйтесь ответственно.** Не обманывайте и не преследуйте людей с помощью изменённого голоса и не выдавайте себя за других. За соблюдение законов и правил сервисов отвечаете вы. (Это просьба, а не условие лицензии.)

## Licence
Copyright 2026 Glosmira contributors. [GNU AGPL, version 3 only](LICENSE), without any warranty. If you pass on the program or a modified version, you must offer its source code under the same licence. Components by others: [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).

Glosmira is an independent project, not affiliated with, sponsored or endorsed by any other company or product. VST is a registered trademark of Steinberg Media Technologies GmbH. ASIO is a registered trademark of Steinberg Media Technologies GmbH.
