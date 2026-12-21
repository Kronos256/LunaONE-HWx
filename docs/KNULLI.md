# LunaONE on KNULLI handhelds (experimental)

LunaONE runs on [KNULLI](https://knulli.org) handhelds built on the Allwinner H700, first of all the Anbernic RG35XX Plus. It shows the library of the Google TV version in full screen, driven by the built-in controls, and plays games in 720p at 30 frames a second.

This version is experimental. It was built without the handheld and its drawing checked in a virtual machine. On 2026-12-02 the project's author ran it on an RG35XX Plus and reported that it works.

## Install

1. Extract `LunaONE-V…-KNULLI-aarch64.zip`. It holds `LunaONE.sh`, a `lunaone` folder and an `images` folder.
2. Copy all three into the `roms/ports` folder of the SD card, which is `/userdata/roms/ports` on the handheld. Use a card reader, or KNULLI's network share. If `roms/ports/images` already exists, merge the folders.
3. On the handheld, update the games list. **LunaONE** then appears under **Ports**.

In the Ports list, LunaONE shows its logo (`images/LunaONE-image.png`) and the description *Custom Amazon Luna cloud gaming client.*:
- Each time it starts, `LunaONE.sh` runs `lunaone/gamelist.py`. The script writes LunaONE's entry in `gamelist.xml` (name, description, picture) and changes no other entry; it leaves an unreadable list alone.
- EmulationStation keeps its own copy of the list. When it reloads the list after a game, it first saves its own LunaONE entry (the play count changed), without the picture. So a few seconds after the game, `LunaONE.sh` writes the entry, asks KNULLI to reload, writes it again and reloads once more. EmulationStation then reads the entry with its picture and keeps it. The script stops once a reload leaves the entry in place (at most four rounds).
- `lunaone/gamelist.log` records each step. If the picture still does not show, send that file.

KNULLI from 2024 on is needed: the program asks for glibc 2.36 or later.

## Use

| Where | Buttons |
| --- | --- |
| Library | D-pad to move, A to choose, B to go back, START for the menu |
| Library | SELECT + START pressed briefly: search with the purple keyboard (START searches, SELECT closes) |
| Library | MENU, or SELECT + START held for 5 seconds: back to KNULLI |
| Sign-in | Choose the country, then **Create a code**. Scan the QR code with a phone and confirm the code on Amazon's page. |
| Launch screen | B cancels |
| Game | L1 + R1 + SELECT: technical info (FPS, bitrate, connection, battery) on or off |
| Game | SELECT + START pressed briefly: the on-screen keyboard |
| Game | MENU, or SELECT + START held for 5 seconds: back to the library |

The handheld has no sticks. **Settings › Controller › D-pad as left stick** makes the D-pad push the game's left stick, diagonals included. Since V1.8, three more rows of **Settings › Controller** help in game, all off by default: **SELECT + A / B / X / Y** push the right stick toward the button's place (X up, B down, Y left, A right on the RG35XX Plus; two buttons side by side make a diagonal), **SELECT + L1 / R1** click the left or right stick (L3 / R3), and **SELECT + D-pad** sends the real D-pad while the D-pad is the left stick. SELECT alone still reaches the game; SELECT + START stays the keyboard, and L1 + R1 + SELECT the info.

Since V1.6, the on-screen keyboard (SELECT + START since V1.7) is resized with L2 / R2 and faded with L1 / R1, each pressed alone (40 % to 100 % and 20 % to 100 %). The **@#&** key (or L3, on handhelds with sticks) shows the symbols, and SELECT closes it. **Settings › Controller** keeps its size, opacity and place.

Since V1.4, a USB keyboard and mouse plugged into the handheld also play in game, as on a computer. **Settings › Controller › Keyboard in game › Automatic** gives real keys and the mouse to the games that accept them, and makes them a controller in the others (arrows or W A S D move, Space is A, the mouse is the right stick after a click; full table in [DESKTOP.md](DESKTOP.md#keyboard-and-mouse-in-game)). The pointer is captured when the game asks for it. Otherwise it is the game's own pointer, but only when no controller is in use: the handheld's built-in controls count as one, so on the handheld itself the pointer stays hidden and the mouse works without it. Space + Esc or Ctrl + Alt + Shift + Q leaves the game, and Ctrl + Alt + Shift + Z frees the mouse. Esc alone now goes to the game; on the launch screen it still cancels.

On its first start, LunaONE chooses the **Low** quality profile: Baseline, 720p, 30 frames a second, 5 Mbit/s. That stream is the lightest for the H700 to decode. **Settings › Quality profile** can change it.

**Settings › Advanced settings › Video optimization** has two switches, both **on by default** since V1.5:
- **Deblocking filter** reduces visual compression artifacts: the blocks that can stay on the picture, even when nothing moves.
- **Low latency mode** decodes each picture as soon as it arrives.

On most handhelds they make the picture cleaner and smoother. If the game stutters, turn the deblocking filter off first in **Settings › Advanced settings**: it is the one that costs the most. Settings saved by V1.4 or before switch to the new defaults once. Thanks to **Kronos256**, who found this combination on a ROCKNIX RGB30 (RK3566) and suggested these settings.

## Hardware decoding (RK3566)

On mainline Linux, as ROCKNIX runs it, the RK3566 exposes its Hantro VPU through the **V4L2 Request API**: a media controller node (`/dev/media0`) drives a stateless H.264 video node, and the Hantro driver (`hantro_vpu`) decodes 1080p H.264 without the CPU. LunaONE uses it when its static FFmpeg was built with the V4L2 Request patch; the same archive still runs on the H700, which has no media controller node, so the software path stays in use.

**Settings › Advanced settings › Décodage vidéo** chooses:
- **Automatique** tries the hardware decoder, then falls back to software when the device or the stream cannot use it;
- **Matériel** also tries hardware first (the fallback is kept, so a wrong choice never stops playback);
- **Logiciel** always decodes in software.

The hardware decoder ignores the deblocking filter and low latency switches, which tune the software decoder only. If the stream is larger than 1080p or uses a profile the Hantro cannot take, LunaONE logs the failure and switches to software for the rest of the game.

By default each decoded picture is copied once out of the VPU's buffer on the CPU, which costs about 0.7 of one core at 720p60. Setting `LUNAONE_HWDEC_ZEROCOPY=1` imports the VPU's dma-buf straight into the GPU instead: the copy disappears and the decode thread goes almost idle. It is opt-in for now, and falls back to the copy by itself when the display stack cannot import the buffer.

**Settings › Advanced settings** has two RK3566 extras:

- **Performances › Fréquence CPU maximale / Fréquence GPU maximale** cap the clock while a game runs, chosen from the frequencies the handheld offers (**Système** = no cap). The cap only holds during a game; the system's own values come back when the game ends, when LunaONE closes, and at the next start after a crash, and a reboot clears everything. Nothing is written to the SD card for it.
- **Journal détaillé** is off by default: quiet, the journal keeps the errors, the decoder and the stream counters that prove the VPU is used. Turned on, it adds the per‑10 s metrics and the HTTP/page traffic, which write to the SD card all the time — for development.

The journal (`lunaone/data/runtime.log`) records what happened: `decoder_request`, `video_device`, `media_devices`, `ffmpeg_info` (the V4L2 media driver FFmpeg picked), `decoder` with `backend=v4l2request` or `backend=software`, `hwdec_unavailable` or `hwdec_fallback` when the hardware was not used, and `stream_metrics` with the backend and the decoded picture count. See [HWDEC.md](HWDEC.md) for the kernel and FFmpeg details and the verification commands.

## When something goes wrong

LunaONE writes two logs in its folder on the SD card:
- `lunaone/lunaone.log`: what the program prints;
- `lunaone/data/runtime.log`: its journal, with the display, the renderer, the controllers SDL sees and the stream's counters.

The sign-in and the settings are also in `lunaone/data`. Do not share that folder: it holds the Amazon sign-in.

## How it works

- **Display.** The library is drawn in software into a picture (`app/knulli/canvas.cpp`), with stb_truetype for the text and stb_image for the covers. SDL shows that picture, so no particular graphics driver is needed.
- **Video.** The H.264 stream is decoded by a small static FFmpeg. On the H700, which has no video decoder the kernel drives, this is software, on three threads. On the RK3566 (ROCKNIX and other mainline kernels), the Hantro VPU decodes through the V4L2 Request API, as on [ROCKNIX](https://rocknix.org) itself. SDL shows the YUV picture scaled to the screen; the software path sends IYUV, the hardware path the NV12 the VPU produces.
- **Environment variables.** When set, they take precedence over the settings.
  - `LUNAONE_HWDEC=auto` follows **Settings › Advanced settings › Décodage vidéo**; `off` keeps the software decoder; `v4l2request` tries the hardware decoder whatever the setting.
  - `LUNAONE_HWDEC_ZEROCOPY=0` forces the CPU copy of each decoded picture. Zero-copy (importing the VPU's dma-buf straight into the GPU, about 0.7 core saved on the RK3566) is on by default; it falls back to the copy on its own when the display stack cannot take the dma-buf.
  - `LUNAONE_DEBLOCK=1` keeps the deblocking filter (`0` skips it); the hardware decoder ignores it.
  - `LUNAONE_LOW_DELAY=1` decodes with slice threads only, for less latency (`0` uses frame threads); the hardware decoder ignores it.
  - `LUNAONE_DECODE_THREADS=n` sets the number of software decoder threads.
- **Libraries.** SDL2 and libcurl come from KNULLI. FFmpeg, Opus, Mbed TLS, the C++ library and the fonts ship with LunaONE.
- **Controls.** KNULLI usually gives SDL a mapping for the built-in controls. When it does not, `LunaONE.sh` asks PortMaster, if it is installed. Failing that, LunaONE builds a mapping from EmulationStation's `es_input.cfg`, as KNULLI does for its emulators. Always start the app through its `.sh` launcher (`LunaONE.sh`, or `Luna-HWx.sh` in this fork): that step is what lets the system hand SDL its controller mapping. Started any other way, SDL falls back to its built-in layout and **A/B and X/Y come out swapped together**. If A and B still end up swapped, use **Settings › Controller › Swap A/B**.
- **Data folder.** KNULLI runs as root from an SD card that may be exFAT, so the KNULLI build accepts a data folder that the file system cannot make private.

## Build

The archive is built natively on Debian 12 arm64: glibc 2.36, GCC 12, and the SDL2 2.26 and libcurl headers.
1. Install the packages:

   ```sh
   sudo apt-get install build-essential cmake ninja-build pkg-config libsdl2-dev libcurl4-openssl-dev \
     git curl xz-utils libdrm-dev libudev-dev fonts-dejavu-core zip
   ```

2. Build the small static FFmpeg (9.0, with the ROCKNIX V4L2 Request patch) through the script, which checks the checksums and refuses a build without the hardware decoder:

   ```sh
   sh ./scripts/build_ffmpeg_knulli.sh
   ```

   It installs to `$HOME/ffmpeg-static` (change it with `LUNAONE_FFMPEG_PREFIX`). The script verifies the configure result and stops if the V4L2 Request decoder was left out, so it cannot ship a software-only FFmpeg by accident. Debian 12's 6.1 kernel headers are enough.

3. Build LunaONE:

   ```sh
   cmake -S . -B build-knulli -G Ninja -DCMAKE_BUILD_TYPE=Release -DLUNACORE_BUILD_KNULLI_APP=ON \
     -DLUNAONE_FFMPEG_PREFIX=$HOME/ffmpeg-static
   cmake --build build-knulli
   ```

   On ROCKNIX, whose FFmpeg 9.0 is already built with the V4L2 Request decoder, `-DLUNAONE_FFMPEG_SHARED=ON` links the handheld's `libavcodec`, `libswscale` and `libavutil` instead of the static archive: nothing to build, but the binary only runs where those libraries are installed.

4. Pack the archive. It holds `LunaONE.sh`, plus a `lunaone` folder with:
   - the stripped `LunaONE` program;
   - `LunaONE.png`;
   - `DejaVuSans.ttf`, `DejaVuSans-Bold.ttf` and `DejaVuSansMono.ttf` in `fonts/`;
   - the licenses.

To check the drawing without a handheld, run `SDL_VIDEODRIVER=offscreen LUNAONE_SNAPSHOT=shot.bmp ./LunaONE`. It saves the 640 × 480 screen after 8 seconds. `LUNAONE_SNAPSHOT_DEMO=1` adds demo covers, and `LUNAONE_SNAPSHOT_KEYS=right,down` presses keys first.
