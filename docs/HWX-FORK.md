# LunaONE-HWx — record of the fork's work

This is the working record of everything this fork (`Kronos256/LunaONE-HWx`,
branch `rk3566-hwdec`) adds on top of upstream [LunaONE](https://github.com/kazar-root/LunaONE).
It complements:

- [README](../README.md) — what the build is and the benchmark headline;
- [HWDEC.md](HWDEC.md) — kernel/FFmpeg detail for the Hantro VPU;
- [KNULLI.md](KNULLI.md) — upstream's KNULLI install/use notes.

French in this document is used only for the on-screen setting names (in
parentheses) and for paths.

## Where the work lives

- Upstream: `origin` = `kazar-root/LunaONE` (`main`, currently **V1.6**, `fc88d75`).
- Fork: `fork` = `Kronos256/LunaONE-HWx`. The work is on **`rk3566-hwdec`**.
- The branch was rebased onto upstream V1.6 and its committer dates set to the
  author dates, so GitHub groups the history by the real dates.
- An upstream pull request carries the GPU-interface work alone:
  **kazar-root/LunaONE#9** (`gpu-ui`, 7 commits), with none of the earlier
  hardware/clock/journal changes.

Releases are tagged `Vx.y-HWx[-rN]` and published on the fork. Release notes
list **only the delta since the previous release** (the convention started at
V1.6-HWx). The binary is `build/release-binaries/LunaONE-Vx.y-HWx[-rN]`.

## Work by release

| Release | Base | What it added |
| --- | --- | --- |
| V1.4-HWx-r1 | V1.4 | First hardware H.264: `h264_v4l2request` on the Hantro VPU, one pooled CPU copy. |
| V1.4-HWx-r2 | V1.4 | Zero-copy dma-buf import (opt-in); `copy_ms`/`upload_ms` reach 0. |
| V1.4-HWx-r3 | V1.4 | BT.601 limited-range colour match; zero-copy becomes the default. |
| V1.4-HWx-r4 | V1.4 | **Import direct (zéro copie)** Settings row. |
| V1.5-HWx | V1.5 | Work rebased onto V1.5, static FFmpeg 9.0, self-contained binary. |
| V1.5-HWx-r2 | V1.5 | Launcher applies the system controller mapping (A/B, X/Y fixed). |
| V1.5-HWx-r3 | V1.5 | RK3566 **CPU/GPU clock caps** during a game + **quiet journal**; exit hotkey no longer leaves the clock capped. |
| V1.6-HWx | V1.6 | The whole work rebased onto V1.6 (keeps the on-screen keyboard rows): hardware H.264 on the Hantro VPU, zero-copy by default, RK3566 CPU/GPU clock caps, quiet journal. |
| V1.6-HWx-r2 | V1.6 | Translates the fork's Settings rows (they stayed French in English). |
| V1.6-HWx-r3 | V1.6 | **Interface drawn on the GPU** (60 fps instead of 5–15), faster D-pad repeat, frame pacing. |
| V1.6-HWx-r4 | V1.6 | Bounds the interface image caches (memory no longer climbs with the library). |
| V1.6-HWx-r5 | V1.6 | Artwork is no longer held twice (texture stands in for the decoded picture) + **Artwork cache (Cache des jaquettes)** setting. |
| V2.0.3-HWx | V2.0.3 | Upstream V2.0.3 merged (new library interface, settings categories, letter-based menu buttons, V1.7/V1.8 shortcuts and Select combos, local multiplayer, verification-link sign-in). RK3566 hardware decode/zero-copy/clocks/journal/GPU interface unchanged. |

Relevant commits (oldest first):

```
33e1c94  Decode H.264 on the RK3566 Hantro VPU
9498213  Import the VPU's dma-buf into a GL external texture
be73f83  Match SDL's BT.601 conversion and enable zero-copy by default
feefa66  Offer a zero-copy row in the RK3566 video settings
3c1e31e  Cap the CPU/GPU clock during a game, and a quiet journal by default
800ae77  Translate the settings rows this fork adds
84810c4  Draw the interface on the GPU: 60 fps instead of the software rasteriser's 5-15
3ba0fdb  Bound the GPU image texture cache (it grew to about 200 MB)
80989dd  Bound the resized-image caches and stop keeping a copy on the GPU path
b6d5d3a  Bound the decoded-artwork cache to 128 MB (least recently drawn first)
4edde75  Let a cached texture stand in for the decoded picture, so art is not held twice
ab2cf2d  Raise the decoded-picture budget to 48 MB (fewer evictions)
eed2036  Settings: an Artwork cache row (Cache des jaquettes), 24 to 128 MB, for the decoded artwork
ccfd2f7  Merge upstream V2.0.3 into rk3566-hwdec
```

## 1. Hardware H.264 decoding (RK3566)

- H.264 is decoded by the **Hantro VPU** (`hantro-vpu`,
  `rockchip,rk3568-vpu-dec`) through FFmpeg's `h264_v4l2request` (mainline
  **V4L2 Request API**), producing `AV_PIX_FMT_DRM_PRIME` NV12 frames.
- **Zero-copy is the default**: the dma-buf is imported as an EGL external
  texture (`EGL_EXT_image_dma_buf_import`), with BT.601 + narrow-range hints so
  Mali matches SDL's NV12 shader. The EGLImage is rebuilt per picture.
- The RK3566 VPU exposes **H.264 (S264) only** — no HEVC format — so this fork
  does not add H.265. Upstream LunaONE is H.264-only as well.
- **Safe fallback**: no `/dev/media*`, no decoder, or three hardware failures in
  a row -> software for the rest of the game, switching at a key frame.
- Details and verification commands: [HWDEC.md](HWDEC.md).
- Source: `app/knulli/player.cpp` (`DmaBufImporter`), settings in
  `app/knulli/main.cpp` and `app/src/core/playback_preferences.*`.

## 2. Clock caps and quiet journal (RK3566)

- **Performances › Fréquence CPU maximale / Fréquence GPU maximale** cap the
  clocks while a game runs; **Système** means no cap. Values are restored when
  the game ends, when the app closes, and at the next start after a crash;
  nothing is written to the SD card for it, and a reboot clears it.
- **Journal détaillé** is off by default: the quiet journal keeps errors, the
  decoder event and the stream counters; the detailed one adds per-10 s metrics
  and HTTP/page traffic.
- Source: `app/knulli/power_clocks.*`, `app/src/core/runtime_journal.*`.

## 3. Translated fork rows

The fork's Settings rows were authored in French (the project's source
language); V1.6-HWx-r2 added the table entries so they show in English and the
other languages. Keys stay French (the i18n table is keyed on the French
string); the UI shows the user's language. Source: `app/src/core/i18n.cpp`.

## 4. GPU interface — V1.6-HWx-r3

The library/settings rasteriser cost **113–215 ms per frame** on the RK3566
(5–15 fps). r3 draws the same scene through SDL's renderer (OpenGL ES):

- `knulli::RenderGpu` in `app/knulli/canvas.cpp` — cached textures for images
  and glyphs, rounded rectangles as a fill + four anti-aliased corner masks,
  strokes/icons as one `SDL_RenderGeometry` polyline, the shade as a one-column
  gradient.
- **Settings › Advanced settings › Interface on the GPU (Interface sur le GPU)**
  (on by default) and `LUNAONE_UI_CPU=1` select the path; a software renderer or
  a GPU that cannot take the frames falls back to the rasteriser.
- The D-pad starts repeating sooner and faster (250 ms then 60 ms, instead of
  420/110), and the loop no longer sleeps 16 ms on top of the vblank.
- **Measured**: ~6.6 ms per frame and 60 fps on the GPU, against 113–215 ms and
  5–15 fps on the CPU rasteriser.

## 5. Bounded image caches — V1.6-HWx-r4

The GPU renderer introduced caches the CPU path did not have; without bounds,
browsing grew the process by ~200 MB. r4 bounds them (least-recently-drawn
first, at a safe point in the frame):

- GPU image textures: **32 MB**;
- the player's resized-image cache: **24 MB** (was 60 entries, i.e. hundreds of
  MB for full-screen backdrops);
- decoded originals: **128 MB**;
- on the GPU path, a picture is resized only on a texture miss, and the resized
  bitmap is released after upload instead of being kept beside the texture.

## 6. Artwork no longer held twice — V1.6-HWx-r5

A drawn picture lived on as a GPU texture, but the host kept the decoded bitmap
beside it and only accepted the bitmap as "ready". r5 lets a cached texture
stand in:

- the renderer tracks which textures belong to an address
  (`g_address_textures`);
- the host counts a cached texture as ready (`ImageReady`);
- a draw whose decoded picture was released uses the largest cached texture,
  scaled.
- The decoded originals are only needed to build a texture, so their budget
  drops to **48 MB** by default. The size is user-selectable:
  **Settings › Advanced settings › Artwork cache (Cache des jaquettes)**,
  **24 / 48 / 64 / 96 / 128 MB**, default **48 MB** (`artwork_cache_mb` in
  `playback_preferences`).
- Source: `app/knulli/canvas.cpp` (`HasTexture`, `AddressTexture`),
  `app/knulli/main.cpp` (readiness + settings), `playback_preferences.*`,
  `library_scene.*`, `i18n.cpp`.

## 7. Upstream V2.0.3 sync — V2.0.3-HWx

Upstream moved V1.6 -> V2.0.3 (V2.0 interface rewrite, V1.7/V1.8 shortcuts and
Select combos, V2.0.2 local multiplayer, V2.0.1 verification-link sign-in).
This sync is a **merge** (`ccfd2f7`), not a rebase, so the fork commits keep
their hashes and dates; the `gpu-ui` worktree (PR #9) is untouched and still
V1.6-based.

- Conflicts were only README, `playback_preferences.cpp` and
  `library_scene.*`. The settings file keeps the fork's fields first
  (zero-copy, clock caps, detailed logs, GPU interface, artwork cache), then
  upstream's Select-combination fields, in both the writer and the reader, so
  an existing `playback_preferences.txt` keeps parsing as it did.
- `library_scene` keeps the fork's host choices (decoder, GPU interface,
  artwork cache, clock-cap frequency lists) on upstream's new
  `PlaybackChoices` signature, and the faster D-pad repeat timing.
- The GPU canvas takes upstream's new `Path` and starfield `Space` paint
  kinds; artwork now loads through upstream's disk image cache (the Amazon
  host allow-list moved there with it).
- Verified on the device: two games streamed with
  `decoder backend=v4l2request pix_fmt=drm_prime` and
  `hwdec_zerocopy enabled` in the journal.

## Memory measured on the device

Same browse (right through the library and back), peak RSS:

| Build | Peak |
| --- | --- |
| V1.6-HWx-r3 (unbounded) | **425 MB** |
| V1.6-HWx-r4 (bounded caches) | **318 MB** |
| V1.6-HWx-r5 (texture stands in, default 48 MB) | **257 MB** |

Artwork cache setting (same browse): 24 MB -> **201 MB**, 48 MB -> **257 MB**,
128 MB -> **304 MB**. In every case the memory plateaus; it does not keep
climbing.

## Build, deploy and test workflow

- Build host: WSL distro **`Luna-HWx-RK`**, `aarch64-linux-gnu-gcc` 13.3.
  **Do not use `Ubuntu-RK`.**
- Scripts under `build/`:
  - `wsl_build.sh` — shared test build (`build/rk3566/build/LunaONE`);
  - `wsl_build_static.sh` — static release build
    (`build/rk3566/build-static/LunaONE`);
  - `build_ffmpeg_static_wsl.sh` / `wsl_configure_static.sh` — the static
    FFmpeg 9.0 cross-build;
  - `make_release_v16*.ps1` — stage the zip, create/update the GitHub release
    and upload the asset;
  - `stage_device.sh`, `test_launcher_net.sh`, `ukey.py` — device deploy and
    on-device drive helpers.
- Device: **Powkiddy RGB30**, ROCKNIX, kernel 7.3.5, aarch64, SDL 2.32.10,
  Mali-G52, Hantro VPU. Deployed to `/storage/roms/ports/Luna-HWx/`
  (`LunaONE` + `Luna-HWx.sh`), data in `.../Luna-HWx/data`.
- On-device headless tests: `es-run sh <script>` hides EmulationStation;
  snapshots are read back from the framebuffer. A reboot clears `/tmp`, so
  re-push `/tmp/ukey.py` when needed.
- Builds are checked on the device (md5 of the deployed binary, framebuffer
  snapshots, journal events such as `decoder backend=v4l2request`).

## Release conventions

- Only the **delta since the previous release** goes in the notes.
- Release titles are **ASCII** (PowerShell 5.1 reads UTF-8 `.ps1` without a BOM
  as ANSI; an em dash was mojibaked once).
- Go back and cut a release with the static binary; the tag points at the
  `README: list the ... build` commit of that release.

## Attribution and limitations

- Ghosting/smearing seen on the panel happens with both decoders and with mpv
  on the same stream; the fork's decoder matches upstream's, so it is attributed
  to the Luna stream rather than the port (no code change made).
- No hardware HEVC: the device VPU advertises H.264 only.
- The GPU interface + memory work was posted upstream as PR #9; the hardware
  decode, clock/journal and fork-specific rows remain fork-only.

## Current state

- `rk3566-hwdec` tip: `README: list the V2.0.3-HWx build` on top of the
  upstream V2.0.3 merge (`ccfd2f7`).
- Latest release: **V2.0.3-HWx** (`V2.0.3-HWx.zip`, static binary).
- Upstream PR #9: GPU interface + bounded caches, 7 commits; still based on
  V1.6 (the `gpu-ui` worktree was not part of the V2.0.3 sync).