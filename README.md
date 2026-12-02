<p align="center">
  <img width="320" alt="Logo LunaONE" src="https://github.com/user-attachments/assets/c54bcb07-319d-4e4b-92c6-7f68e4453d3c" />
</p>

<h1 align="center">LunaONE</h1>

<p align="center">
  <strong>The open-source Amazon Luna cloud gaming client: play Luna without a web browser.</strong><br>
  macOS · Windows · Linux · FreeBSD · iPhone &amp; iPad · Android · Google TV
</p>

<p align="center">
  <a href="LICENSE"><img alt="License: GPL-3.0" src="https://img.shields.io/badge/license-GPL--3.0-7c4dff"></a>
  <img alt="Version 1.1" src="https://img.shields.io/badge/version-1.1-aa88ff">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-5b3fd6">
</p>

> [!IMPORTANT]
> **LunaONE is an independent community project. It is not affiliated with, endorsed by or sponsored by Amazon or Amazon Luna.** Amazon and Amazon Luna are trademarks of their respective owners. LunaONE does not provide games, accounts or subscriptions: you sign in with your own Amazon account and play the games your Luna plan gives you access to.

## Download

Get **[LunaONE V1.1](https://github.com/kazar-root/LunaONE/releases/latest)** for macOS, Windows, Linux, FreeBSD, Android and Google TV, iPhone and iPad, and KNULLI handhelds. The release page explains how to install each version.

## New in V1.1: a virtual gamepad made to measure

The virtual gamepad now adapts to the way you play, on iPhone, iPad and Android, and it arrives on Windows, Linux and FreeBSD touch screens.

- **Your own layout.** During a game, hold the small gamepad button at the top of the screen to open the editor. There you can:
  - drag any control (a stick, the D-pad, A B X Y, a trigger…) to move it;
  - make it bigger or smaller with **−** and **+**, or by pinching it with two fingers;
  - **hide** what you do not need, such as the right stick or the D-pad, to see more of the game;
  - set the size of the whole gamepad, from 20 % to 140 %, and its opacity, from 5 % to 100 %, and see the result over the game at once.

  Tap **Done** to keep your layout. Portrait and landscape each keep their own, and **Reset** brings the original one back.
- **Smaller on tablets.** On iPad and Android tablets, the controls now stay thumb-sized instead of covering the screen. **Settings › Controller** sets the size of the gamepad and can restore the original layout.
- **Windows, Linux and FreeBSD touch screens.** On a touch-screen PC, tablet or laptop, the same virtual gamepad appears over the game, with the same editor. A finger elsewhere on the picture acts as the mouse.
- **More room on Android.** The phone's own buttons (Back, Home, recent apps) and the status bar now stay hidden in the library too. Swipe from the edge of the screen to bring them back for a moment.

## New: Anbernic handhelds with KNULLI

LunaONE now runs on Anbernic handhelds with [KNULLI](https://knulli.org), first of all the RG35XX Plus. It opens from the **Ports** menu, with its picture and description, and shows the Google TV library in full screen. Everything is driven by the built-in controls:
- sign in with the QR code, scanned with a phone;
- play in 720p at 30 frames a second, the lightest stream for the handheld to decode;
- leave a game with **MENU**, or **SELECT + START** held for a second.

The handheld has no sticks, so **Settings › Controller › D-pad as left stick** lets the D-pad move the game's left stick. See [docs/KNULLI.md](docs/KNULLI.md) for installing and troubleshooting.

## The virtual gamepad (since V1.0)

**Play on your phone or tablet without a Bluetooth controller.** On iPhone, iPad and Android, a virtual gamepad appears over the game, laid out like an Xbox controller:
- two analog sticks;
- the D-pad and A B X Y;
- LB, RB, LT and RT;
- the stick buttons;
- View and Menu.

Several fingers work at once: walk with the left stick while you aim with the right one and fire with RT.

- **Portrait or landscape.** The controls rearrange themselves so that no two buttons touch, whether you hold the phone upright or on its side.
- **As discreet as you like.** A small button at the top shows or hides the gamepad during the game. Its opacity goes from 5 % to 100 % in **Settings › Controller**, where you can also turn it off entirely. Hold that button to move, resize or hide each control (V1.1).
- **Your controller first.** Connect a real controller and the virtual gamepad steps aside; it comes back when you disconnect it.

<p align="center">
  <img src="docs/images/iphone-portrait-gamepad.jpg" width="23%" alt="The virtual gamepad on an iPhone held upright, under a racing game">
  <img src="docs/images/iphone-landscape-gamepad.jpg" width="75%" alt="The virtual gamepad over a racing game on an iPhone held on its side">
</p>
<p align="center"><sub>The virtual gamepad on iPhone, upright and on its side.</sub></p>

V1.0 also brings the library screen of Google TV to the iPhone and iPad, sign-in included, and shows the catalog ten games at a time with clear "Previous 10" and "Next 10" buttons.

## What is LunaONE?

LunaONE lets you play your Amazon Luna games in a native app instead of a web browser. It is built for the couch: pick up a controller, browse the catalog, press A and play. The same app runs on your Mac, your PC, your Linux or FreeBSD machine, your iPad, your Android phone and your Google TV.

LunaONE is a fork of my project **[LunaNX](https://github.com/kazar-root/LunaNX)**, the Amazon Luna client for the Nintendo Switch. LunaONE takes the LunaNX engine (Amazon sign-in, Luna catalog, game sessions, streaming and controller input), ports it to modern C++20 and brings it to every major platform with one shared code base.

I hope LunaONE will please as many players as possible. Feedback, bug reports and contributions are very welcome!

*— KazaR-RooT*

## Screenshots

<p align="center">
  <img src="docs/images/iphone-library.jpg" width="49%" alt="The LunaONE library on an iPhone: the Top 10 with large covers">
  <img src="docs/images/iphone-search.jpg" width="49%" alt="Searching the Luna catalog on an iPhone">
</p>
<p align="center"><sub>The library on iPhone: the Top 10 and the search, as on Google TV.</sub></p>

<p align="center">
  <img src="docs/images/iphone-launch-gamepad.jpg" width="80%" alt="A game launching on an iPhone, with the virtual gamepad already in place">
</p>
<p align="center"><sub>Launching a game on iPhone: the virtual gamepad is ready before the picture arrives.</sub></p>

<p align="center">
  <img src="docs/images/freebsd-indiana-jones.jpg" width="49%" alt="LunaONE on FreeBSD: the library and Indiana Jones and the Great Circle streaming in 1080p at 60 FPS">
  <img src="docs/images/android-auto-wrc.jpg" width="49%" alt="LunaONE on the screen of a car with Android Auto, launching WRC Generations">
</p>
<p align="center"><sub>Left: FreeBSD, Indiana Jones and the Great Circle in 1080p at 60 FPS over a wired network. Right: Android Auto in a car, WRC Generations.</sub></p>

<p align="center">
  <img src="docs/images/sign-in.jpg" width="80%" alt="The LunaONE sign-in screen in the library's frame: the menu, the account country and the three sign-in steps">
</p>
<p align="center"><sub>The sign-in screen, in the library's frame, the same on every platform.</sub></p>

## Features

- **A virtual gamepad on touch screens**: play on iPhone, iPad, Android and Windows, Linux or FreeBSD touch screens without a controller, in portrait or landscape. Since V1.1, move, resize or hide each control, and set the size and opacity of the whole gamepad.
- **Sign in without typing a password.** Scan the QR code, confirm the code on Amazon's official page, and you're in. The sign-in screen fits every screen, from a phone held upright to a TV that crops the edges of the picture.
- **The whole Luna catalog.** Top 10, Recently Played, All Games and search, with large cover art, ten games at a time with "Previous 10" and "Next 10" (or pull the row of covers past its end). Games that are not in your plan are clearly marked.
- **Smooth streaming up to 1080p at 60 FPS**, with a quality profile for every connection:

  | Profile | H.264 profile offered | Picture | Best for |
  | --- | --- | --- | --- |
  | **Automatic** (default) | Platform default | Follows your screen; Luna adapts the stream to what it measures | Everyone |
  | Low | Baseline | 720p, 30 FPS, steady bitrate | Weak Wi-Fi |
  | Medium | Main | 720p, 60 FPS | Average Wi-Fi |
  | High | High | 1080p, 60 FPS, Luna's best quality | Good Wi-Fi |
  | Ultra | High | 1080p, 60 FPS, high minimum bitrate, full-rate audio | Wired connection |
  | Custom | — | Resolution, frame rate, bitrate and mode set by hand | Tinkerers |

- **Made for controllers.** Xbox, PlayStation, Nintendo and 8BitDo controllers, wired over USB or wireless over Bluetooth, with the button names of the controller in your hands. Swap A/B, swap X/Y and invert the left stick, in the menus and in game.
- **Handy shortcuts.** L3 + R3 + R1 leaves a game. L1 + L2 + R1 + R2 opens the on-screen keyboard for search. L3 + R3 shows the technical overlay.
- **Keyboard and mouse in game** on macOS, Windows, Linux and FreeBSD, as on Luna's website: keys, clicks, wheel and mouse movements go to the game. Games that capture the mouse, such as first-person games, get a hidden mouse that never leaves the window. The arrow keys move too: each one also presses the key at its W, A, S or D place (Z, Q, S, D on a French keyboard), since many PC games move only with those. Ctrl + Alt + Shift + Q (⌃⌥⇧Q on Mac) or **Space + Esc** leaves the game, and Ctrl + Alt + Shift + Z (⌃⌥⇧Z) frees the mouse; a click in the picture captures it again. A connected controller takes priority: while one is plugged in, the game gets only the controller. The keyboard, mouse and TV remote also drive the library.
- **Borderless full screen** on desktop (F11, Alt + Enter on Windows, Control + Command + F on Mac, or the title bar's maximize button, like the Mac's green button; in the library and on the launch screen, Esc returns to the window).
- **Updates in one click.** In **Settings › About**, select the version or **Check for updates**. On macOS, Windows, Linux and FreeBSD, LunaONE downloads the new version from GitHub, checks its SHA-256, installs it and restarts. On Android and Google TV, since V1.0, it downloads the new version itself and opens the system installer, with no detour through GitHub (install V1.1 by hand once if you still have 0.4 or 0.5). On iPhone and iPad, install the new IPA with AltStore or Sideloadly.
- **11 interface languages**: English, French, German, Spanish, Italian, Portuguese, Russian, Chinese, Polish, Dutch and Swedish.
- **Private by design.** No LunaONE server and no telemetry (see [Privacy](#privacy)).

## Supported platforms

| Platform | Interface | Video | Audio | Controllers |
| --- | --- | --- | --- | --- |
| macOS 13+ (Apple Silicon and Intel) | AppKit | VideoToolbox, Metal | Audio Queue | GameController |
| Windows 10/11 (x64 and ARM64) | Direct2D, DirectWrite | Media Foundation | waveOut | SDL2, virtual gamepad on touch screens |
| Linux | GTK 3, Cairo, Pango | FFmpeg | SDL2 | SDL2, virtual gamepad on touch screens |
| FreeBSD 14.4+ and 15 (amd64 and ARM64) | GTK 3, Cairo, Pango | FFmpeg | SDL2 | SDL2, virtual gamepad on touch screens |
| iPhone and iPad (iOS / iPadOS 17+) | Core Graphics (shared library screen), UIKit | VideoToolbox | Audio Queue | GameController, virtual gamepad |
| Android 8+ and Google TV | Android views | MediaCodec | AAudio | Android gamepads, virtual gamepad on touch screens |
| KNULLI handhelds (Anbernic H700, ARM64; experimental) | SDL2, drawn in software | FFmpeg (software) | SDL2 | Built-in controls, D-pad as left stick |
| Apple Watch (watchOS 10+) | SwiftUI | Mirrored from the iPhone | — | A, B, Digital Crown |

macOS is the reference client. The other platforms share the same engine and are in active testing. On Apple Watch, the game runs on the paired iPhone and its picture is mirrored on the wrist ([how it works](docs/IPADOS.md#apple-watch-mirror)).

## FAQ

### Can I play Amazon Luna on Linux or FreeBSD?

Yes. LunaONE is a native GTK app for Linux and FreeBSD, with FFmpeg for video and SDL2 for sound and controllers. The release has archives for Alpine Linux ARM64 and for FreeBSD 14.4, 14.5, 15.0 and 15.1 on amd64 and ARM64. Other Linux distributions can [build it from source](#building).

### Can I use a PS5 DualSense, a PS4 DualShock 4, a Switch Pro Controller or an 8BitDo controller with Amazon Luna on Windows?

Yes, over USB or Bluetooth, with no extra software. 8BitDo controllers work in X-input, Switch and D-input modes. LunaONE names the buttons as they are printed on the controller in your hands.

### Does Amazon Luna work on Android TV, Google TV or in a car?

The LunaONE APK runs on Android 8+ phones and tablets, on Google TV with the TV remote, and on the Android screen of a car (see the [screenshots](#screenshots)). On a TV, the sign-in screen stays inside the picture, even on sets that crop its edges.

### How do I play Amazon Luna on iPhone or iPad without Safari?

Install the LunaONE IPA with [AltStore](https://altstore.io) or [Sideloadly](https://sideloadly.io) and your own Apple ID. An Apple Watch can mirror the game when you build the app from source.

### Can I play on my phone without a controller?

Yes. LunaONE shows a virtual gamepad on iPhone, iPad and Android touch screens, in portrait and landscape, and since V1.1 on Windows, Linux and FreeBSD touch screens too. A small button at the top hides it; hold it to move, resize or hide each control, and to set the size and opacity of the whole gamepad. **Settings › Controller** has the same size and opacity settings and can turn the gamepad off. A Bluetooth or USB controller still works and takes over as soon as it is connected.

### Can I use a keyboard and mouse?

Yes, on macOS, Windows, Linux and FreeBSD, in the library and in game, as on Luna's website. The arrow keys move like W, A, S and D (or Z, Q, S, D). Space + Esc or Ctrl + Alt + Shift + Q (⌃⌥⇧Q on Mac) leaves a game, and Ctrl + Alt + Shift + Z (⌃⌥⇧Z) frees the mouse. On iPhone, iPad and Android, play with a controller or the virtual gamepad; on Google TV, with a controller.

### Is LunaONE official? Do I need a Luna subscription?

LunaONE is an independent open-source project, not affiliated with Amazon. You sign in with your own Amazon account and play the games your Luna plan includes.

## How it works

```mermaid
flowchart LR
    A["Amazon sign-in<br/>(device code + QR)"] --> B["Luna catalog<br/>(shelves, search, entitlements)"]
    B --> C["Game session job<br/>(SDP offer, nearest region)"]
    C --> D["WebRTC transport<br/>ICE · DTLS-SRTP · SCTP"]
    D --> E["H.264 video<br/>platform decoder"]
    D --> F["Opus audio<br/>platform output"]
    G["Controller"] --> H["Luna input encoder"] --> D
```

1. **Sign-in.** LunaONE registers itself as an Amazon device with Amazon's device-code flow. You confirm a short code on Amazon's own website; LunaONE never sees your password. The resulting tokens are stored only in the app's private data folder on your device.
2. **Catalog.** The app reads the same Luna pages as the official clients, follows their linked collections to build the complete catalog, and checks which games your plan includes.
3. **Session.** When you press Play, LunaONE measures the Luna regions, picks the nearest one and asks Luna for a game session with a WebRTC offer that describes what it can decode. It shows the launch progress while the cloud machine starts. You can cancel the launch at any time.
4. **Streaming.** The video and audio arrive over WebRTC: ICE connectivity, DTLS-SRTP encryption ([libpeer](https://github.com/sepfy/libpeer), [Mbed TLS](https://github.com/Mbed-TLS/mbedtls), [libSRTP](https://github.com/cisco/libsrtp)), retransmission of lost packets and a jitter buffer. H.264 pictures go to the platform's hardware decoder, and Opus audio goes to the platform's low-latency output.
5. **Input.** The controller, or the virtual gamepad on a touch screen, is read every 2 ms and encoded in Luna's input format (Xbox layout), then sent over the WebRTC data channel. Your button options (swap A/B, swap X/Y, invert Y) are applied before sending. On computers, keys, mouse buttons, the wheel and mouse movements go over the same channel in the format of Luna's web client, and LunaONE captures the mouse when the game asks for it.
6. **Quality.** The app tells Luna the resolution, frame rate and bitrate range it wants. Luna's servers adapt the stream within that range to your connection.

### Source layout

| Path | Contents |
| --- | --- |
| `app/src/luna` | Amazon sign-in, Luna API client, catalog, SDP |
| `app/src/webrtc` | Game session and streaming engine |
| `app/src/stream` | Audio buffering and video quality helpers |
| `app/src/input` | Controller encoding, button names, virtual gamepad |
| `app/src/core` | Settings, quality profiles, translations, storage, logs |
| `app/src/ui` | Library interface shared by Windows, Linux, FreeBSD, iPhone and iPad, on-screen keyboard |
| `app/apple`, `app/ipados` | macOS and iPhone/iPad apps |
| `app/windows`, `app/linux` | Windows app, and the GTK app for Linux and FreeBSD |
| `app/android` | Android and Google TV app |
| `app/knulli` | SDL2 app for KNULLI handhelds, its launcher and its Ports entry |
| `app/cli` | Command-line client |
| `third_party` | libpeer, Mbed TLS, libSRTP, Opus, Jansson, QR Code generator |
| `tests` | Unit and integration tests (CTest) |

## Building

All platforms use CMake 3.25 or newer and a C++20 compiler.

**macOS** (full Xcode installed):

```sh
cmake --preset macos
cmake --build --preset macos
ctest --preset macos
open build/macos/Debug/LunaONE.app
```

**Linux** (Ninja and the development packages for libcurl, GTK 3, SDL2 and FFmpeg):

```sh
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
./build/linux/LunaONE
```

**FreeBSD** (packages installed as root with `pkg install cmake ninja pkgconf curl gtk3 ffmpeg sdl2 dejavu`):

```sh
cmake --preset freebsd
cmake --build --preset freebsd
ctest --preset freebsd
./build/freebsd/LunaONE
```

**Windows** (x64 or ARM64 toolchain, Ninja, libcurl):

```powershell
cmake --preset windows
cmake --build --preset windows
ctest --preset windows
.\build\windows\LunaONE.exe
```

**Android and Google TV** (JDK 17, Android SDK 35, NDK 28.2.13676358):

```sh
app/android/build-apk.sh
```

**iPhone and iPad** (Xcode, your own Apple Development team):

```sh
cmake --preset ipados -DLUNACORE_APPLE_TEAM_ID=YOUR_TEAM_ID
open build/ipados/LunaONE.xcodeproj
```

More details: [Windows, Linux and FreeBSD](docs/DESKTOP.md) · [Android and Google TV](docs/ANDROID.md) · [iPhone and iPad](docs/IPADOS.md) · [macOS streaming](docs/MACOS-STREAMING.md) · [LunaNX source audit](docs/LUNANX-AUDIT.md)

## Privacy

- Your Amazon sign-in, cookies, settings, recently played games and logs stay in the app's private data folder on your device. Use **Sign out** in the settings to remove them.
- LunaONE has no server of its own and sends no telemetry. It only talks to Amazon and Luna, to Luna's streaming servers, and to GitHub when you check for or install updates.
- The diagnostic log (`runtime.log`) never leaves your device. Please remove personal details before you attach it to an issue.

## Roadmap

LunaONE keeps growing. I am currently developing versions for:

- **Anbernic** handhelds
- **PlayStation**: PS Vita, PS4 and PS5
- **Nintendo DS**

Stay tuned!

## Contributing

Bug reports, ideas and pull requests are welcome. Please open an issue describing your device, your platform and what happened. Run the tests (`ctest`) before you send a pull request.

## Credits and license

**LunaONE is created by KazaR-RooT** and released under the [GNU General Public License v3.0](LICENSE). It is a fork of **[LunaNX](https://github.com/kazar-root/LunaNX)**, also by KazaR-RooT. Preserve the original notices when sharing the project. Dependencies retain their own authors and licenses; see [NOTICE](NOTICE), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and [licenses/](licenses).

Thanks to devkitPro, libnx, deko3d, Borealis, libpeer, FFmpeg and averne's NVTEGRA branch, Moonlight-Switch, OpenNOW-Switch, Mbed TLS, libsrtp, usrsctp, curl, Jansson and the other open-source projects listed in the notices, which made LunaNX and then LunaONE possible. LunaONE also builds on Opus, the QR Code generator library by Project Nayuki, SDL2, GTK, Cairo and Pango. Game artwork and game screenshots belong to their respective rights holders.

Development assistance: Claude Code and Codex.

---

<p align="center"><sub>LunaONE is not affiliated with, endorsed by or sponsored by Amazon or Amazon Luna.</sub></p>
