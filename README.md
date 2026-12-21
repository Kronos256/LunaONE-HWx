# LunaONE-HWx — hardware H.264 decoding on the RK3566

A fork of **[LunaONE](https://github.com/kazar-root/LunaONE)** that decodes H.264 on the
Rockchip **RK3566** VPU under mainline Linux (ROCKNIX / KNULLI handhelds) instead of on
the CPU. Upstream LunaONE is by **KazaR-RooT**; this fork is by **Kronos256** and tracks
upstream `main` (currently **V2.0.3**). It answers
[kazar-root/LunaONE#7](https://github.com/kazar-root/LunaONE/issues/7).

## What was done

- H.264 is decoded by the **Hantro VPU** (`hantro-vpu`, `rockchip,rk3568-vpu-dec`) through
  FFmpeg's `h264_v4l2request` (the mainline **V4L2 Request API**), which returns
  `AV_PIX_FMT_DRM_PRIME` NV12 frames.
- **Zero-copy, on by default.** The VPU's dma-buf is imported straight into the GPU as an
  EGL external texture; no picture is read or copied on the CPU.
- **Colour-correct.** The import is told to convert in BT.601 limited range, exactly like
  SDL's NV12 shader, so the picture does not shift.
- **Settings.** A new **Import direct (zéro copie)** row next to **Décodage vidéo**
  (stored as the `zero_copy` preference, default on; `LUNAONE_HWDEC_ZEROCOPY=0` forces the copy).
- **Safe fallback.** With no media-controller node (the H700), with an FFmpeg build without
  the decoder, or when the VPU refuses the stream, decoding is done in software. A *silent*
  software fallback is detected from the first frame's pixel format and reported as such.
- **Self-contained build.** A static aarch64 FFmpeg 9.0 carrying the ROCKNIX v4l2-request
  patch can be linked in, so the binary brings the decoder with it (no `libav*` dependency).
- **Upstream V2.0.3.** The fork tracks upstream V2.0.3 (app 2.0.3): the new library
  interface and settings categories, letter-based menu buttons, the V1.7/V1.8
  shortcuts and Select combos, local multiplayer, and sign-in by verification link.
  The RK3566 work above is unchanged.

## How it was achieved

- **Decoder** (`app/knulli/player.cpp`): opens the `v4l2request` hwaccel with
  `av_hwdevice_find_type_by_name`, gated on a `/dev/media*` node so the H700 never even
  tries it. Decoded DRM PRIME frames are either copied once into a reusable NV12 pool, or
  imported with no copy.
- **Zero-copy** (`DmaBufImporter`): imports the dma-buf with `EGL_EXT_image_dma_buf_import`
  (plane FDs/offsets/pitches, and `EGL_DMA_BUF_PLANE0_MODIFIER_LO/HI_EXT` when
  `EGL_EXT_image_dma_buf_import_modifiers` is present), attaches it to an
  `SDL_PIXELFORMAT_EXTERNAL_OES` texture with `SDL_GL_BindTexture` +
  `glEGLImageTargetTexture2DOES`, and crops the coded size to the codec's visible size
  (the VPU pads 1080p to 1088 lines). It passes `EGL_YUV_COLOR_SPACE_HINT_EXT` =
  `EGL_ITU_REC601_EXT` and `EGL_SAMPLE_RANGE_HINT_EXT` = `EGL_YUV_NARROW_RANGE_EXT` so
  Mali's external sampler matches SDL's NV12 shader. The EGLImage is rebuilt per picture,
  so a recycled capture buffer is never sampled through a stale image.
- **Fallback policy**: no `/dev/media*`, no `v4l2request`, or three hardware failures in a
  row → software for the rest of the game; the swap happens at the next key frame so the
  pictures never stop. The hardware decoder is never assumed: `backend=v4l2request` is only
  reported after a real DRM PRIME frame comes back.
- Details: **[docs/HWDEC.md](docs/HWDEC.md)** (kernel and FFmpeg, verification commands) and
  **[docs/KNULLI.md](docs/KNULLI.md)** (settings, environment variables, build).

## Benchmarks

Device: **Powkiddy RGB30**, ROCKNIX 20261206 (mainline kernel 7.3.5, aarch64, glibc 2.44),
Hantro VPU, Mali-G52, kwin_wayland, SDL 2.32.10.

### Offline decoding — `build/hdbench.c` (local files, VPU only)

| File | VPU decode-only | CPU copy per frame | End-to-end with the copy |
| --- | --- | --- | --- |
| 720p60 | 235.8 fps | 9.92 ms | 70.6 fps |
| 1080p60 (10 s) | 120.5 fps | 22.21 ms | 32.8 fps |
| 1080p60 (30 s, Big Buck Bunny) | 327.6 fps | 23.98 ms | 37.0 fps |

The Hantro decodes 1080p60 with room to spare; it is the CPU copy out of the uncached
dma-buf (22–24 ms per 1080p frame) that caps the copy path — exactly what zero-copy removes.

### In-game Luna decoding — `stream_metrics` (720p60 stream, Goat Simulator 3)

| Path | Decode thread | `copy_ms` | `upload_ms` | Frame rate\* |
| --- | --- | --- | --- | --- |
| Pooled CPU copy | 71 % of one core | ~12 | 1 | 59 fps |
| **Zero-copy (default)** | **4 %** | **0.00** | **0** | **59.4 fps** |

\* measured with EmulationStation paused. Whole-process average with zero-copy:
**36.8 % of one core (0.37 cores)**, against ~71 % on the decode thread alone for the copy.

**The intermittent ~36 fps cap** is **EmulationStation's animated UI** competing with kwin:
it appears with *and* without the copy, and pausing the frontend
(`kill -STOP $(pgrep -f emulationstation)`) restores 59.4 fps. It is not the decoder and not
the copy.

**Colours**: `build/colortest.c` renders one decoded frame both ways and compares the
readback with the values expected from the NV12 planes. Mali's *default* external-sampler
conversion differs from SDL's NV12 shader by a mean of **7.23** per channel; with the
BT.601 + narrow-range hints the error is **0.01**.

### System use: HWx build vs the main (software) build (in-game, Goat Simulator 3)

Same handheld, same settings (10 Mbit/s, 60 fps), EmulationStation paused, 20 s window.
"Main build" is the stock LunaONE (software decoding).

| Build | Stream | CPU (100 % = one core) | Cores | Decoder | Displayed fps | Frame drops |
| --- | --- | --- | --- | --- | --- | --- |
| **V1.5-HWx** (hardware) | 720p60 | **35.5 %** | **0.36** | Hantro VPU, zero-copy | ~57–59 | `dropped` 11–19 / 10 s, one 415 ms hitch |
| **V1.5-HWx** (hardware) | 1080p60 | **40.6 %** | **0.41** | Hantro VPU, zero-copy | **59.4** | `dropped` 14–33 / 10 s, `gap_max_ms` ≤ 39 |
| Main build (software) | 720p60 | 125.6 % | 1.26 | FFmpeg software, 3 decode threads | not logged | — |
| Main build (software) | 1080p60 | 180.7 % | 1.81 | FFmpeg software, 3 decode threads | not logged | `received_fps` dips to 56–58 |

- HWx build uses about **3.5× less CPU at 720p60 and 4.4× less at 1080p60** than the software
  build.
- At 1080p60 HWx build holds **59.4 fps with no stall** (`gap_max_ms` 27–39 ms), while the
  software build climbs to ~1.8 cores and its `received_fps` falls below 60.
- At 720p60 both are smooth; HWx build shows the occasional hitch too (one 415 ms gap during
  the startup/ramp window). The `dropped` counter is the renderer keeping the newest picture
  when the VPU decodes slightly ahead: `shown` itself stays at ~59 fps.
- The software build does **not** log presented frames, so it has no shown-fps or dropped
  figure — see the diagnostics note below.

### Diagnostics added in this fork

HWx build writes a `stream_metrics` line every 10 s and at the end of a game —
`backend=… zero_copy=… shown=… decoded=… dropped=… copy_ms=… gap_max_ms=… upload_ms=…
video=… video_units=… audio_packets=… gamepad_changes=…` — plus `decoder
backend=v4l2request pix_fmt=drm_prime`, `ffmpeg_info Using V4L2 media driver …`, and
`hwdec_zerocopy` / `hwdec_unavailable` / `hwdec_fallback`. That is what makes "is the VPU
really decoding?" and "how many frames were shown versus decoded?" answerable at all.

The stock build only logs `stream_quality` (`received_kbps`, `received_fps`, `picture_lag_ms`
/ `_peak_ms`, loss/RTX counters) and `decoder deblocking=… low_delay=…`; it has **no
presented-frame, copy or gap counter**, which is why the table quotes shown fps and drops for
HWx build but only CPU plus `received_fps`/lag for the main build.

## How it was tested

- On a real **Powkiddy RGB30** over SSH. The original install was left untouched; the build
  was staged non-destructively under `/storage/roms/ports` and driven with a virtual-keyboard
  tool (`build/ukey.py`) that plays a game through the app's own controls.
- The decoder genuinely in use is read from the journal: `ffmpeg_info Using V4L2 media driver
  hantro-vpu (7.3.5) for S264`, `decoder backend=v4l2request pix_fmt=drm_prime`,
  `stream_metrics … zero_copy=1 copy_ms=0.00`, and **no** `hwdec_unavailable` /
  `hwdec_fallback` line.
- Standalone probes: `build/hdtest.c` (VPU / V4L2 probe), `build/hdbench.c` (decode + copy
  timing), `build/colortest.c` (colour-path comparison, both paths on the same frame).
- Counters: `stream_metrics` is written every 10 s while a game runs and once at the end.

## Builds

Each build is upstream LunaONE plus the hardware-decoding work. Binaries are kept with the
project backups.

| Build | Base | Summary |
| --- | --- | --- |
| **V2.0.3-HWx** (current) | LunaONE **V2.0.3** | Upstream V2.0.3 (app 2.0.3): the new library interface (sections bar, covers wall, starry background) with settings in categories, menu buttons by their printed letter, the V1.7/V1.8 shortcuts and Select combos, local multiplayer, automatic video settings, and sign-in by verification link. The RK3566 work (hardware H.264 on the Hantro VPU, zero-copy, clock caps, quiet journal, GPU interface) is unchanged; verified on device (`backend=v4l2request pix_fmt=drm_prime`). |
| V1.6-HWx-r5 | LunaONE **V1.6** | Artwork is no longer held twice: a cached GPU texture stands in for a picture whose decoded copy was released, so the decoded cache drops to 48 MB by default and a full browse peaks at about 257 MB instead of 318. Adds Settings › Advanced settings › Artwork cache (Cache des jaquettes), 24-128 MB. Same GPU interface as r4. |
| V1.6-HWx-r4 | LunaONE **V1.6** | Bounds the interface's image caches (GPU textures 32 MB, resized images 24 MB, decoded originals 128 MB), so memory no longer climbs with the library. |
| V1.6-HWx-r3 | LunaONE **V1.6** | Draws the interface on the GPU (SDL/OpenGL ES) instead of the software rasteriser, so it holds 60 fps instead of 5-15 (Settings › Advanced settings › Interface on the GPU (Interface sur le GPU), on by default). Also a faster D-pad repeat and the frame-pacing fix. |
| V1.6-HWx-r2 | LunaONE **V1.6** | Translates the Settings rows this fork adds (they stayed in French in the English interface). Same binary otherwise. |
| V1.6-HWx | LunaONE **V1.6** | The whole work rebased onto upstream V1.6, keeping its on-screen-keyboard rows. Hardware H.264 on the Hantro VPU (`v4l2request`, `drm_prime` frames), zero-copy by default, the RK3566 **CPU/GPU clock caps** while a game runs (restored when it ends, when the app closes, and after a crash) and the **quiet journal**. 720p60 at 59.4 fps, 0.37 cores. |
| V1.5-HWx-r3 | LunaONE V1.5 | Adds the RK3566 **CPU/GPU clock caps** while a game runs (restored when it ends, when the app closes, and after a crash) and a **quiet journal** by default. The exit hotkey no longer leaves the clock capped. 720p60 at 59.4 fps, 0.37 cores. |
| V1.5-HWx-r2 | LunaONE V1.5 | Launcher applies the system controller mapping (A/B and X/Y no longer swapped). |
| V1.5-HWx | LunaONE V1.5 | The whole work rebased onto upstream V1.5. Hardware H.264, zero-copy by default, BT.601 colour match, the Import direct row, and a **static aarch64 FFmpeg 9.0** so the binary is self-contained. 720p60 at 59.4 fps, 0.37 cores. |
| V1.4-HWx-r4 | LunaONE V1.4 | Adds the **Import direct (zéro copie)** Settings row and turns zero-copy on by default. 59.4 fps, 0.37 cores. |
| V1.4-HWx-r3 | LunaONE V1.4 | BT.601 colour match; zero-copy the default path. |
| V1.4-HWx-r2 | LunaONE V1.4 | Zero-copy dma-buf import (opt-in); `copy_ms`/`upload_ms` drop to 0. |
| V1.4-HWx-r1 | LunaONE V1.4 | First hardware decoding: `h264_v4l2request` on the Hantro, one pooled CPU copy. 59 fps. |

## Privacy

Your Amazon sign-in, settings and logs stay in LunaONE's private folder on your device; **Sign out** removes them. LunaONE talks only to Amazon, to Luna's streaming servers, and to GitHub for updates.

## For developers

How it works, the source layout and build instructions are in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md). Platform notes: [desktop](docs/DESKTOP.md) · [Android](docs/ANDROID.md) · [iPhone and iPad](docs/IPADOS.md) · [KNULLI](docs/KNULLI.md) · **[RK3566 hardware decoding](docs/HWDEC.md)** · **[record of this fork's work](docs/HWX-FORK.md)**.

## License and credits

LunaONE is created by **KazaR-RooT** and released under the [GPL-3.0](LICENSE). It grew out of **[LunaNX](https://github.com/kazar-root/LunaNX)**, the Amazon Luna client for the Nintendo Switch.

Thanks to **Kronos256** for the idea of the **Video optimization** settings (deblocking filter and low latency mode), which greatly improve performance on some Anbernic handhelds, and for reporting the keyboard, mouse, Windows and bitrate issues fixed in V1.4, and for the RK3566 hardware decoding in this fork. Third-party components keep their own licenses: see [NOTICE](NOTICE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Game artwork belongs to its rights holders.

<p align="center"><sub>LunaONE is not affiliated with, endorsed by or sponsored by Amazon or Amazon Luna.</sub></p>
