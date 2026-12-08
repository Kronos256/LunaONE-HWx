# Hardware H.264 decoding on the RK3566

This note answers the investigation behind [issue #7](https://github.com/kazar-root/LunaONE/issues/7) and records how the KNULLI program uses the RK3566 video decoder. The work targets mainline Linux as ROCKNIX ships it, which is also what the KNULLI aarch64 archive runs on an RK3566 handheld.

## 1. What decodes and shows the stream today

- **Transport.** `libpeer` carries the game over WebRTC: RTP/RTCP, SRTP, and H.264 access units in Annex-B form. `third_party/libpeer/src/rtp.c` caches SPS/PPS and prefixes every access unit with a 4-byte start code, so a decoder can consume the stream directly.
- **Decoding.** The KNULLI program links a small static FFmpeg and calls `avcodec_send_packet` / `avcodec_receive_frame` with `AV_CODEC_ID_H264`. It runs the software decoder on three frame threads, skips the deblocking filter by default, and copies the decoded `YUV420P` planes into a `Picture`.
- **Display.** `SDL_CreateTexture(SDL_PIXELFORMAT_IYUV)`, `SDL_UpdateYUVTexture` and `SDL_RenderCopy` draw the picture, scaled to the screen; the GLES2/KMSDRM renderer does the conversion on the GPU.
- **No hardware path.** The FFmpeg binary shipped with LunaONE V1.4 was built with `--disable-everything --enable-decoder=h264 --enable-parser=h264` and has no V4L2 Request support, no Hantro handling and no zero-copy buffer sharing.

## 2. V4L2 Request support on mainline Linux

The RK3566 Hantro decoder is a **stateless** decoder: the kernel does not parse the bitstream, so userspace must submit the H.264 parameter sets and slice controls with each request. Mainline exposes it through the **V4L2 Request API** and a media controller device:

- `CONFIG_MEDIA_CONTROLLER`, `CONFIG_VIDEO_HANTRO=m`, `CONFIG_VIDEO_HANTRO_ROCKCHIP=y`, `CONFIG_VIDEOBUF2_*`, `CONFIG_DMABUF_HEAPS=y`, `CONFIG_DRM_ROCKCHIP=y`, `CONFIG_DRM_PANFROST=y`;
- a media node such as `/dev/media0`, and a stateless H.264 output node (`V4L2_PIX_FMT_H264_SLICE`) with an NV12 capture queue.

ROCKNIX's `next` kernel (6.19) enables these; KNULLI's H700 kernel does not have this decoder at all, and the KNULLI build's FFmpeg archive is the same on both: LunaONE only tries the hardware decoder when a `/dev/media*` node exists, and otherwise logs `hwdec_unavailable no_media_device` and decodes in software.

FFmpeg 9.0 still does not carry the V4L2 Request integration upstream: ROCKNIX applies a 13-patch series on top of FFmpeg, which adds `AV_HWDEVICE_TYPE_V4L2REQUEST`, the `h264_v4l2request` hwaccel, and the DRM PRIME frames context. The patched decoder:

- advertises `AV_PIX_FMT_DRM_PRIME` (`libavcodec/v4l2_request_h264.c`), so decoded frames stay in the VPU's buffers;
- exposes `AV_PIX_FMT_NV12` as the software format for the linear `V4L2_PIX_FMT_NV12` capture buffers;
- implements `transfer_data_from` (mmap plus `av_frame_copy`, a CPU copy) and `map_from` (CPU mapping without a copy);
- finds the video node through udev's `media` subsystem, so the FFmpeg build needs `libudev` and `libdrm` (`v4l2_request_deps="linux_media_h v4l2_timeval_to_ns v4l2_m2m_hold_capture_buf libdrm libudev"`).

`configure` checks the Linux UAPI headers for `v4l2_timeval_to_ns()` and the stateless H.264 controls, and checks for libdrm and libudev. When one is missing, configure silently leaves the hardware decoder out, so `scripts/build_ffmpeg_knulli.sh` greps `config.h` and `config_components.h` and stops unless `CONFIG_V4L2_REQUEST`, `CONFIG_H264_V4L2REQUEST_HWACCEL`, and the H.264 decoder and parser are all enabled. Debian 12's 6.1 headers are enough.

## 3. Hantro and RKVDEC on the RK3566

- The RK3566 **Hantro VPU** (`hantro_vpu`, `CONFIG_VIDEO_HANTRO_ROCKCHIP`) decodes H.264 up to 1080p. That is the supported hardware path here. In mainline 6.19 the RK3568 variant (`rk3568_vpu_variant`, `rockchip_vdpu2_dec_fmts`) offers `V4L2_PIX_FMT_H264_SLICE` and, for capture, only linear `V4L2_PIX_FMT_NV12`, capped at 1920×1080. So the patched decoder always negotiates linear NV12 on this chip; the tiled Rockchip formats do not come into play.
- The separate **RKVDEC2** block handles 4K H.264/HEVC/VP9, but mainline support for it is limited and it is not the decoder to target for 1080p cloud gaming. ROCKNIX enables the Hantro driver and not a usable RKVDEC2 path on this chip.
- H.264 High 10 (10-bit) and resolutions above 1080p are not guaranteed on the Hantro; LunaONE falls back to software if the hardware rejects them.

## 4. Buffer sharing with the display pipeline

Two levels are possible:

1. **Implemented (v1, one CPU copy).** Hardware decode produces `AV_PIX_FMT_DRM_PRIME` NV12 frames. `av_hwframe_transfer_data` maps the V4L2 capture buffer and copies it into a normal NV12 frame; `SDL_UpdateNVTexture` uploads that to an NV12 texture. The CPU never decodes, but it does copy the picture once. That is already the bulk of the win on an RK3566.
2. **Not implemented (zero-copy).** The DRM PRIME descriptor (`AVDRMFrameDescriptor`) carries the dmabuf; on this chip it is linear `DRM_FORMAT_NV12` (`DRM_FORMAT_MOD_LINEAR`), so the modifier is simply linear. It can be imported with `EGL_EXT_image_dma_buf_import` (`EGL_LINUX_DMA_BUF_EXT`, plane 0/1 FD, offset and pitch, `EGL_DMA_BUF_PLANE0_MODIFIER_LO/HI_EXT`), attached to an `SDL_PIXELFORMAT_EXTERNAL_OES` texture with `SDL_GL_BindTexture` plus `glEGLImageTargetTexture2DOES`. The pieces exist: SDL's GLES2 renderer has the `samplerExternalOES` shader and creates the OES texture without `glTexImage2D`; Mesa lists `GL_OES_EGL_image_external` for all drivers; Panfrost handles linear NV12 dmabufs. It still has to be verified on this exact KMSDRM/Panfrost stack, so it is not on by default.

The v1 path is deliberately conservative: one static FFmpeg for both the H700 and the RK3566, with the hardware decoder only when the device provides it.

## 5. How to verify the decoder actually in use

On the handheld (ROCKNIX or another mainline kernel):

```sh
# The kernel side: Hantro registered, video and media nodes present.
dmesg | grep -i -E 'hantro|vpu|v4l2'
cat /sys/class/video4linux/*/name
ls -l /dev/media* /dev/video*

# The stateless H.264 output and the NV12 capture queue.
v4l2-ctl --list-devices
# Use the Hantro node from the list above (there may be camera nodes too):
v4l2-ctl -d /dev/videoN --list-formats-out
v4l2-ctl -d /dev/videoN --list-formats
```

In `lunaone/data/runtime.log`:

- `video_device` lines name every video node and its driver;
- `media_devices` lists the media controller nodes (`/dev/media*`);
- `decoder_request` shows the setting, the `LUNAONE_HWDEC` override, and whether the renderer takes NV12 textures;
- `hwdec_unavailable` means the hardware was not used: `ffmpeg_without_v4l2request` for an archive built without the patch, `no_media_device` when there is no media controller node (the H700), or `hwaccel_init_failed` when the driver could not initialise on the first frame;
- `ffmpeg_info` contains FFmpeg's `Using V4L2 media driver <driver>` once it has found and opened the stateless video node — this is the proof that the VPU, not a fallback path, is behind the decoder;
- `decoder` says `backend=v4l2request pix_fmt=drm_prime`. On its own this line only means `avcodec_open2` succeeded; the driver is initialised on the first frame, and if FFmpeg cannot initialise it there, FFmpeg silently retries in software inside the same context. The player checks the first frame's pixel format: a frame that is not DRM PRIME logs `hwdec_unavailable hwaccel_init_failed` and makes `backend=software` from then on, and the swap to the threaded software decoder happens at the next key frame so the pictures never stop;
- `stream_metrics` ends the game with `backend=... decoded=N shown=N`. `backend=v4l2request` with `decoded` growing means DRM PRIME frames came back from the VPU. Any `hwdec_fallback` line means the software decoder took over for the rest of the game.

So the verification is: `ffmpeg_info Using V4L2 media driver`, then `stream_metrics backend=v4l2request decoded>0`, with no `hwdec_fallback` and no `hwdec_unavailable hwaccel_init_failed`. If `backend=v4l2request` appears but `decoded` stays at zero, the stream is not reaching the decoder; check `v4l2-ctl --list-formats-out` and the `hantro` messages.

### Measured on the RGB30

ROCKNIX 20261206 (kernel 7.3.5), 720p60 H.264 streams in a 1280 × 720 window on the 720 × 1280 panel. `stream_metrics` is written every 10 seconds while the game runs, so two consecutive lines give the rates:

- **Goat Simulator 3**, 5.1 Mbps: `decoder backend=v4l2request pix_fmt=drm_prime`, then `shown` 575, 559 and 580 against `decoded` 576, 561 and 581. That is 56 to 58 pictures presented and decoded per second: the VPU fed the screen at the stream's rate;
- **Bowling chaotique**, 1 to 2 Mbps: same backend, 53 to 59 pictures per second;
- `ffmpeg_info Using V4L2 media driver hantro-vpu (7.3.5) for S264` came before the first frame in both cases, and no `hwdec_*` line appeared.

One earlier session presented about 36 fps (`shown` 355 for `decoded` 595 in 10 s) with the hardware decoder, and the same 36 fps with `LUNAONE_HWDEC=off`. The cap was therefore not in the decoder; replaying the same game later reached 53 to 59 fps, so it did not come back.


To force one path while testing, start the game with:

```sh
LUNAONE_HWDEC=off ./LunaONE.sh          # software
LUNAONE_HWDEC=v4l2request ./LunaONE.sh  # hardware, or a logged fallback
```

The two runs should show the same picture; the hardware one keeps the RK3566 CPU mostly idle while software decoding shows several cores busy (`top`, or the game's technical overlay).

## Implementation map

- `app/knulli/player.cpp`: chooses the decoder (`settings.decoder`, `LUNAONE_HWDEC`), opens `v4l2request` through `av_hwdevice_find_type_by_name`, transfers DRM PRIME NV12 frames, renders NV12 with `SDL_UpdateNVTexture`, verifies the first frame really came from the VPU, falls back to software on failure, and logs the device nodes, FFmpeg messages and the backend.
- `app/knulli/main.cpp`: offers the **Décodage vidéo** setting on KNULLI.
- `app/src/ui/library_scene.*`: the per-player setting row.
- `CMakeLists.txt`: links `libdrm` and `libudev` when they are present (required by the static FFmpeg with V4L2 Request).
- `scripts/build_ffmpeg_knulli.sh`: reproducible FFmpeg 9.0 + ROCKNIX v4l2-request build.
