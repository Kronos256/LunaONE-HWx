<p align="center">
  <img width="300" alt="LunaONE logo" src="https://github.com/user-attachments/assets/c54bcb07-319d-4e4b-92c6-7f68e4453d3c" />
</p>

<h1 align="center">LunaONE V1.3</h1>

<p align="center">
  <strong>Amazon Luna as a native app, on almost any device with an internet connection.</strong><br>
  macOS · Windows · Linux · FreeBSD · iPhone &amp; iPad · Android · Google TV · KNULLI handhelds
</p>

<p align="center">
  <a href="https://github.com/kazar-root/LunaONE/releases/latest"><img alt="Download V1.3" src="https://img.shields.io/badge/download-V1.3-7c4dff"></a>
  <a href="LICENSE"><img alt="License: GPL-3.0" src="https://img.shields.io/badge/license-GPL--3.0-5b3fd6"></a>
</p>

> [!IMPORTANT]
> **Unofficial project.** LunaONE is an independent, open-source client. It is not affiliated with, endorsed by or sponsored by Amazon. You sign in with your own Amazon account and play the games your Luna plan includes.

## What is LunaONE?

LunaONE plays your **Amazon Luna** games in a real app instead of a web browser. Sign in once by scanning a QR code, browse the catalog, press Play.

Play the way you like:
- **a controller**: Xbox, PlayStation, Nintendo or 8BitDo, over USB or Bluetooth;
- **a keyboard and a mouse**, which work as a controller in every game;
- **a touch screen**, with a virtual gamepad you can move, resize and hide.

<p align="center">
  <img src="docs/images/freebsd-indiana-jones.jpg" width="92%" alt="Indiana Jones and the Great Circle streaming in 1080p at 60 FPS in a LunaONE window, over the library">
</p>
<p align="center"><sub>Indiana Jones and the Great Circle in 1080p at 60 FPS, over the LunaONE library (FreeBSD desktop).</sub></p>

## Download

**[Get LunaONE V1.3](https://github.com/kazar-root/LunaONE/releases/latest)**. Each file of the release is for one device:

| Device | File |
| --- | --- |
| Mac (Apple Silicon and Intel, macOS 13+) | `LunaONE-V1.3-macOS-universal.zip` |
| Windows 10/11 | `…-Windows-x64.zip` or `…-Windows-arm64.zip` |
| Linux (ARM64) | `…-Linux-Alpine-arm64.tar.gz` |
| FreeBSD 14.4+ and 15 | `…-FreeBSD-amd64.tar.gz` or `…-FreeBSD-aarch64.tar.gz` |
| Android 8+, Google TV | `…-Android-GoogleTV.apk` |
| iPhone and iPad (iOS 17+) | `…-iOS.ipa`, installed with AltStore or Sideloadly |
| Anbernic handhelds with KNULLI | `…-KNULLI-aarch64.zip`, see [docs/KNULLI.md](docs/KNULLI.md) |

The release page explains how to install each one. Once installed, **Settings › About › Check for updates** keeps LunaONE up to date.

## New in V1.3

- **An on-screen keyboard that works in games.** Games such as Fallout 4 ask you to type a name or other details during play. Press **LB + LT + RB + RT** (L1 + L2 + R1 + R2) during a game: a simple keyboard in your language appears over the game, and the game receives real key presses. See [On-screen keyboard in games](#on-screen-keyboard-in-games).
- **Larger or smaller interface text.** **Settings › General › Text size** goes from −20 % to +30 %, for a text easier to read on a TV, a phone or a small handheld screen, on every platform. The controller settings are grouped under headings, and a scrollbar shows when there is more below.
- **A virtual gamepad you can fully customize.** In its editor, show or hide, move, enlarge or shrink every control, including A, B, X and Y one by one. Layouts saved with an earlier version are kept.
- **The gamepad and ABC buttons, your way.** Hold either one to open the editor, where both can be moved and resized. **Settings › Controller** sets the opacity of each, down to 0 % (out of sight, but a tap still works), or hides ABC entirely; LB + LT + RB + RT still opens the keyboard.
- **The D-pad stays a D-pad.** When Steam, DS4Windows or a controller's keyboard mode also sends the D-pad as arrow keys, the D-pad no longer moves like the left stick.
- **Video optimization on Anbernic handhelds (KNULLI).** **Settings › Advanced settings › Video optimization** turns on the **deblocking filter**, which reduces visual compression artifacts, and the **low latency mode**, for a cleaner and smoother picture on some handhelds. Thanks to **Kronos256** for the idea. See [docs/KNULLI.md](docs/KNULLI.md).

## Screenshots

<table>
  <tr>
    <td colspan="2"><img src="docs/images/iphone-fallout4-keyboard.jpg" alt="Fallout 4 on iPhone: the character's name typed with the on-screen keyboard over the game"></td>
  </tr>
  <tr>
    <td colspan="2" align="center"><sub><b>New in V1.3: the on-screen keyboard.</b> Type a name or any text in a game, so games like Fallout 4 can now be played from start to finish (Fallout 4 on iPhone).</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/images/iphone-library.jpg" alt="The library on iPhone: the Top 10 with large covers"></td>
    <td width="50%"><img src="docs/images/iphone-search.jpg" alt="Searching the Luna catalog on iPhone"></td>
  </tr>
  <tr>
    <td align="center"><sub><b>Library</b>: Top 10, Continue playing, All games, ten at a time.</sub></td>
    <td align="center"><sub><b>Search</b> through the whole Luna catalog.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/iphone-landscape-gamepad.jpg" alt="A racing game on an iPhone held on its side, with the virtual gamepad"></td>
    <td><img src="docs/images/iphone-launch-gamepad.jpg" alt="A game launching on iPhone, with the virtual gamepad already in place"></td>
  </tr>
  <tr>
    <td align="center"><sub><b>Virtual gamepad</b> over a racing game on iPhone.</sub></td>
    <td align="center"><sub><b>Launch</b>: the virtual gamepad is ready before the picture.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/android-auto-wrc.jpg" alt="WRC Generations launching on the screen of a car with Android Auto"></td>
    <td><img src="docs/images/sign-in.jpg" alt="The sign-in screen: account country and the three sign-in steps"></td>
  </tr>
  <tr>
    <td align="center"><sub><b>Android</b>, even on a car's screen.</sub></td>
    <td align="center"><sub><b>Sign-in</b> with a QR code, no password typed.</sub></td>
  </tr>
</table>

## Controls

| Action | Controller | Keyboard and mouse |
| --- | --- | --- |
| Move | Left stick, D-pad | Arrows, or ZQSD (WASD on a QWERTY keyboard) |
| Camera | Right stick | Mouse, after a click in the picture |
| A · B · X · Y | A · B · X · Y | Space · Esc or Backspace · X · Y |
| Menu · View | Menu · View | Enter · Tab |
| LB · RB · LT · RT | LB · RB · LT · RT | A · E (Q · E in QWERTY) · 1 · 3, or right click · left click |
| On-screen keyboard | LB + LT + RB + RT | — |
| Leave the game | L3 + R3 + RB | Space + Esc |

Prefer real keys for a keyboard-and-mouse PC game? Choose **Settings › Controller › Keyboard in game › Keyboard and mouse**.

### On-screen keyboard in games

Press **LB + LT + RB + RT** together (L1 + L2 + R1 + R2 on PlayStation, L + ZL + R + ZR on Nintendo) during a game. A keyboard in your language (AZERTY in French, QWERTZ in German…) appears over the game, and what you type reaches the game as real key presses:

| Button | Action |
| --- | --- |
| D-pad or left stick | Move between the keys |
| A | Type the selected key |
| B | Delete |
| X | Space |
| Y | Shift (capital letters and symbols) |
| Menu | Enter, and close the keyboard |
| LB + LT + RB + RT | Close the keyboard |

On a touch screen, tap the keys directly, and tap the small **ABC** button next to the virtual gamepad's show/hide button to open or close the keyboard. In **Settings › Controller**:
- **Keyboard button opacity** fades ABC, down to 0 %: out of sight, but a tap at its place still works;
- **On-screen keyboard button** hides ABC entirely: LB + LT + RB + RT still opens and closes the keyboard;
- **On-screen keyboard** turns the keyboard off.

### Virtual gamepad on touch screens

On a phone, a tablet or a touch-screen PC, a virtual gamepad appears over the game.
- **Show or hide it:** tap the small gamepad button at the top of the screen. **Settings › Controller › Controller button opacity** fades that button, down to 0 % (out of sight, but a tap at its place still works).
- **Customize it:** hold that button for a moment to open the editor. Drag a control to move it, pinch it or use **−** / **+** to resize it, and tap **Hide** on what you do not need (a stick, the D-pad…). A, B, X and Y move, resize and hide one by one. Holding ABC opens the editor too, and both buttons at the top can be moved and resized there; select one to set its opacity on the opacity row. The whole gamepad's size (20 % to 140 %) and opacity (5 % to 100 %) are set there too. Tap **Done** to keep your layout, or **Reset** to bring the original back. Portrait and landscape keep their own layouts.
- **Settings › Controller** sets its size and opacity, or turns it off. A real controller takes over as soon as it is connected.

## Streaming resolution and FPS settings

I've added support for 60 FPS and the option to select 2K (1440p) and 4K (2160p) in anticipation of future developments on Amazon Luna's side, when these options become officially available.

Depending on your Luna subscription and the time of day you play, 60 FPS may work perfectly fine. However, if you want the most stable experience under all conditions and want to avoid frame skipping issues, switch to 30 FPS.

**Recommendation:**
- **30 FPS:** recommended for maximum stability and compatibility.
- **60 FPS:** available for users who want smoother gameplay. Performance may vary depending on your subscription and playing conditions.
- **1440p (2K) and 2160p (4K):** available as resolution options, anticipating future Amazon Luna support.

If you experience frame skipping, switching to 30 FPS is the recommended workaround. Change it in **Settings › Advanced settings › Frame rate** (and **Resolution**).

## Features

- **1080p at 60 FPS**, or 30 FPS for maximum stability, with quality profiles from *Low* (weak Wi-Fi) to *Ultra* (wired), or fully automatic. 1440p (2K) and 2160p (4K) can already be selected for when Luna offers them (see [Streaming resolution and FPS settings](#streaming-resolution-and-fps-settings)).
- **The whole Luna catalog**: Top 10, Continue playing, All games and search. Games outside your plan are clearly marked.
- **Sign-in without a password**: scan the QR code and confirm on Amazon's own page.
- **Your controller's button names**, with swap A/B, swap X/Y and invert Y.
- **One-click updates** checked against GitHub's SHA-256.
- **11 languages**: English, French, German, Spanish, Italian, Portuguese, Russian, Chinese, Polish, Dutch and Swedish.
- **Private**: no LunaONE server, no telemetry. Your sign-in stays on your device.

## FAQ

**Do I need a Luna subscription?** Yes. LunaONE only replaces the browser: you play the games your Amazon Luna plan includes.

**Does it work without a controller?** Yes: with the keyboard and mouse on a computer, or with the virtual gamepad on a phone, a tablet or a touch-screen PC.

**Is it safe?** LunaONE never sees your password: you confirm a code on Amazon's website. The source code is open; see [Privacy](#privacy).

**Where do I report a problem?** [Open an issue](https://github.com/kazar-root/LunaONE/issues) with your device and what happened. The `runtime.log` file in LunaONE's data folder helps; remove personal details first.

## Privacy

Your Amazon sign-in, settings and logs stay in LunaONE's private folder on your device; **Sign out** removes them. LunaONE talks only to Amazon, to Luna's streaming servers, and to GitHub for updates.

## For developers

How it works, the source layout and build instructions are in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md). Platform notes: [desktop](docs/DESKTOP.md) · [Android](docs/ANDROID.md) · [iPhone and iPad](docs/IPADOS.md) · [KNULLI](docs/KNULLI.md).

## License and credits

LunaONE is created by **KazaR-RooT** and released under the [GPL-3.0](LICENSE). It grew out of **[LunaNX](https://github.com/kazar-root/LunaNX)**, the Amazon Luna client for the Nintendo Switch.

Thanks to **Kronos256** for the idea of the **Video optimization** settings (deblocking filter and low latency mode), which greatly improve performance on some Anbernic handhelds. Third-party components keep their own licenses: see [NOTICE](NOTICE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Game artwork belongs to its rights holders.

<p align="center"><sub>LunaONE is not affiliated with, endorsed by or sponsored by Amazon or Amazon Luna.</sub></p>
