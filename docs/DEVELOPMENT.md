# Developing LunaONE

How LunaONE works, where its code lives, and how to build it. For downloading and playing, see the [README](../README.md).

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
5. **Input.** The controller, or the virtual gamepad on a touch screen, is read every 2 ms and encoded in Luna's input format (Xbox layout), then sent over the WebRTC data channel. Your button options (swap A/B, swap X/Y, invert Y) are applied before sending. A keyboard and a mouse act as one more controller by default (`app/src/input/keyboard_gamepad.cpp`): the arrows and the W A S D places move the left stick, Space is A, and so on; the mouse becomes the right stick after a click. The controller in hand keeps priority. With **Settings › Controller › Keyboard in game › Keyboard and mouse**, keys, mouse buttons, the wheel and mouse movements go over the same channel in the format of Luna's web client instead, and LunaONE captures the mouse when the game asks for it.
6. **Quality.** The app tells Luna the resolution, frame rate and bitrate range it wants. Luna's servers adapt the stream within that range to your connection.

Portugal already uses the `pt` market with Portuguese selected for Luna and the Spanish Amazon endpoints. Keep `pt` as the stored country when Amazon launches its dedicated store in 2027. Update its entry in `AmazonMarkets()` once the Portuguese marketplace ID, Luna origin and device sign-in endpoints are available and verified. [Amazon's announcement](https://www.aboutamazon.eu/news/company-news/amazon-announces-plans-to-launch-amazon-pt-in-2027)

## Source layout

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
