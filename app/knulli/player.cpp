// SPDX-License-Identifier: GPL-3.0-only
#include "player.hpp"

#include "system.hpp"

#include "power_clocks.hpp"

#include "../desktop/sdl_controllers.hpp"
#include "core/http_client.hpp"
#include "core/i18n.hpp"
#include "core/playback_preferences.hpp"
#include "core/runtime_journal.hpp"
#include "input/controller_labels.hpp"
#include "stream/DecodeQueuePolicy.hpp"
#include "stream/audio/AudioLatencyPolicy.hpp"
#include "stream/audio/OpusRecovery.hpp"
#include "stream/audio/PcmBuffer.hpp"
#include "stream/launch_status.hpp"
#include "stream/performance_overlay.hpp"
#include "webrtc/luna_stream_session.hpp"

#include <opus.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_drm.h>
#include <libswscale/swscale.h>
}

#include <dlfcn.h>
#include <glob.h>
#include <pthread.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace lunaone::knulli
{
std::atomic<bool> Terminating {false};

namespace
{
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

class FramePool;

// A decoded picture, held until the renderer has copied it into the video
// texture. The software decoder's frame is only referenced; the VPU's DRM
// PRIME frame is copied once into a reusable NV12 buffer, because reading the
// dma-buf from the CPU is very slow (uncached memory): uploading straight
// from it costs more than the copy. SDL then uploads the planes as they are.
struct Picture
{
    AVFrame* frame = nullptr;
    FramePool* pool = nullptr;
    // The size to show (the codec's visible size: the VPU pads 1080p to 1088).
    int width = 0, height = 0;
    // The size of the buffer behind the texture: equal to width/height, except
    // for a DRM PRIME frame, where the texture covers the coded size and the
    // render crops to the visible size.
    int texture_width = 0, texture_height = 0;
    bool nv12 = false;
    // Still in the VPU's DRM PRIME buffer: the renderer imports the dma-buf
    // into a GL external texture instead of uploading pixels.
    bool drm = false;
};

// Destinations for av_hwframe_transfer_data. Reusing a few frames keeps the
// copy out of freshly mapped pages, which would otherwise cost more than the
// copy itself at sixty frames per second.
class FramePool
{
  public:
    ~FramePool()
    {
        for (auto& entry : frames_) av_frame_free(&entry.frame);
    }

    AVFrame* Acquire(int width, int height)
    {
        std::unique_lock lock(mutex_);
        for (;;)
        {
            for (auto& entry : frames_)
                if (!entry.busy && entry.frame->width == width && entry.frame->height == height)
                {
                    entry.busy = true;
                    return entry.frame;
                }
            if (frames_.size() < kMaximum)
            {
                Entry entry;
                entry.frame = av_frame_alloc();
                if (!entry.frame) return nullptr;
                entry.frame->format = AV_PIX_FMT_NV12;
                entry.frame->width = width;
                entry.frame->height = height;
                if (av_frame_get_buffer(entry.frame, 0) < 0)
                {
                    av_frame_free(&entry.frame);
                    return nullptr;
                }
                entry.busy = true;
                frames_.push_back(entry);
                return entry.frame;
            }
            released_.wait(lock);
        }
    }

    void Release(AVFrame* frame)
    {
        {
            std::lock_guard lock(mutex_);
            for (auto& entry : frames_)
                if (entry.frame == frame) entry.busy = false;
        }
        released_.notify_one();
    }

  private:
    struct Entry
    {
        AVFrame* frame = nullptr;
        bool busy = false;
    };
    static constexpr std::size_t kMaximum = 4;
    std::mutex mutex_;
    std::condition_variable released_;
    std::vector<Entry> frames_;
};

// The EGL types and constants this file needs, declared here so the build
// does not depend on EGL development headers (the same source also builds for
// the H700, where the hardware path is never opened).
using EglDisplay = void*;
using EglContext = void*;
using EglImage = void*;
using EglClientBuffer = void*;
using EglInt = int;
using EglEnum = unsigned int;
using EglBoolean = unsigned int;

constexpr EglDisplay kNoEglDisplay = nullptr;
constexpr EglImage kNoEglImage = nullptr;
constexpr EglInt kEglWidth = 0x3057;
constexpr EglInt kEglHeight = 0x3056;
constexpr EglInt kEglExtensions = 0x3055;
constexpr EglInt kEglNone = 0x3038;
constexpr EglInt kEglLinuxDmaBuf = 0x3270;
constexpr EglInt kEglLinuxDrmFourcc = 0x3271;
constexpr EglInt kEglPlane0Fd = 0x3272;
constexpr EglInt kEglPlane0Offset = 0x3273;
constexpr EglInt kEglPlane0Pitch = 0x3274;
constexpr EglInt kEglPlane1Fd = 0x3275;
constexpr EglInt kEglPlane1Offset = 0x3276;
constexpr EglInt kEglPlane1Pitch = 0x3277;
constexpr EglInt kEglPlane0ModifierLo = 0x3443;
constexpr EglInt kEglPlane0ModifierHi = 0x3444;
constexpr EglInt kEglPlane1ModifierLo = 0x3445;
constexpr EglInt kEglPlane1ModifierHi = 0x3446;
// The YUV conversion the external sampler must use. SDL's NV12 shader converts
// with the BT.601 matrix on the limited (video) range, so ask for exactly that:
// Mali's default is not BT.601, and the two paths would otherwise show
// different colours (measured with build/colortest.c, mean error 7.2 -> 0.01).
constexpr EglInt kEglYuvColorSpaceHint = 0x327B;
constexpr EglInt kEglSampleRangeHint = 0x327C;
constexpr EglInt kEglItuRec601 = 0x327F;
constexpr EglInt kEglYuvNarrowRange = 0x3283;
// GL_TEXTURE_EXTERNAL_OES, for GL_OES_EGL_image_external.
constexpr unsigned kGlTextureExternalOes = 0x8D65;
// DRM_FORMAT_NV12, from the fourcc.
constexpr std::uint32_t kDrmFormatNv12 = 0x3231564E;

bool ExtensionListed(const char* list, const char* name)
{
    return list && std::strstr(list, name) != nullptr;
}

// Imports the VPU's NV12 dma-buf into an EGLImage and attaches it to SDL's
// external texture: no pixel is copied on the CPU. The image is rebuilt for
// every picture: the Hantro recycles its capture buffers, and a cached image
// could keep pointing at a buffer the VPU has since refilled.
class DmaBufImporter
{
  public:
    ~DmaBufImporter() { Clear(); }

    bool Initialize(SDL_Renderer* renderer)
    {
        SDL_RendererInfo info {};
        if (SDL_GetRendererInfo(renderer, &info) != 0 || !info.name ||
            std::strcmp(info.name, "opengles2") != 0)
            return false;
        bool external = false;
        for (Uint32 i = 0; i < info.num_texture_formats; ++i)
            if (info.texture_formats[i] == SDL_PIXELFORMAT_EXTERNAL_OES) external = true;
        if (!external) return false;

        library_ = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!library_) library_ = dlopen("libEGL.so", RTLD_NOW | RTLD_LOCAL);
        if (!library_) return false;
        get_display_ = reinterpret_cast<decltype(get_display_)>(dlsym(library_, "eglGetCurrentDisplay"));
        query_string_ = reinterpret_cast<decltype(query_string_)>(dlsym(library_, "eglQueryString"));
        get_proc_ = reinterpret_cast<decltype(get_proc_)>(dlsym(library_, "eglGetProcAddress"));
        create_image_ = reinterpret_cast<decltype(create_image_)>(dlsym(library_, "eglCreateImageKHR"));
        destroy_image_ = reinterpret_cast<decltype(destroy_image_)>(dlsym(library_, "eglDestroyImageKHR"));
        if (get_proc_)
        {
            if (!create_image_)
                create_image_ = reinterpret_cast<decltype(create_image_)>(get_proc_("eglCreateImageKHR"));
            if (!destroy_image_)
                destroy_image_ = reinterpret_cast<decltype(destroy_image_)>(get_proc_("eglDestroyImageKHR"));
        }
        if (!get_display_ || !query_string_ || !create_image_ || !destroy_image_) return false;
        display_ = get_display_();
        if (display_ == kNoEglDisplay) return false;
        const char* extensions = query_string_(display_, kEglExtensions);
        if (!ExtensionListed(extensions, "EGL_EXT_image_dma_buf_import")) return false;
        modifiers_ = ExtensionListed(extensions, "EGL_EXT_image_dma_buf_import_modifiers");
        gl_image_ = reinterpret_cast<decltype(gl_image_)>(SDL_GL_GetProcAddress("glEGLImageTargetTexture2DOES"));
        if (!gl_image_) return false;
        const auto get_string =
            reinterpret_cast<const unsigned char* (*)(unsigned)>(SDL_GL_GetProcAddress("glGetString"));
        const char* gl = get_string ? reinterpret_cast<const char*>(get_string(0x1F03)) : nullptr;
        if (!ExtensionListed(gl, "GL_OES_EGL_image_external")) return false;
        ready_ = true;
        return true;
    }

    bool Ready() const { return ready_; }

    // Binds the SDL external texture and points it at the frame's dma-buf.
    // Must run on the render thread.
    bool Attach(SDL_Texture* texture, const AVFrame* frame, int width, int height)
    {
        if (!ready_ || !texture || !frame || !frame->data[0]) return false;
        const auto* description = reinterpret_cast<const AVDRMFrameDescriptor*>(frame->data[0]);
        if (!description || description->nb_layers < 1) return false;
        const auto& layer = description->layers[0];
        if (layer.format != kDrmFormatNv12 || layer.nb_planes < 2) return false;
        const auto& first = layer.planes[0];
        const auto& second = layer.planes[1];
        if (first.object_index >= description->nb_objects || second.object_index >= description->nb_objects)
            return false;
        const auto& first_object = description->objects[first.object_index];
        const auto& second_object = description->objects[second.object_index];
        if (!modifiers_ && (first_object.format_modifier != 0 || second_object.format_modifier != 0)) return false;

        float texture_width = 1.0f, texture_height = 1.0f;
        if (SDL_GL_BindTexture(texture, &texture_width, &texture_height) != 0)
        {
            lunanx::LogRuntimeEvent("knulli", "hwdec_zerocopy", std::string("bind_failed ") + SDL_GetError());
            return false;
        }
        std::vector<EglInt> attributes {
            kEglWidth, width, kEglHeight, height, kEglLinuxDrmFourcc, static_cast<EglInt>(kDrmFormatNv12),
            kEglPlane0Fd, first_object.fd, kEglPlane0Offset, static_cast<EglInt>(first.offset),
            kEglPlane0Pitch, static_cast<EglInt>(first.pitch),
            kEglPlane1Fd, second_object.fd, kEglPlane1Offset, static_cast<EglInt>(second.offset),
            kEglPlane1Pitch, static_cast<EglInt>(second.pitch)};
        if (modifiers_)
        {
            attributes.push_back(kEglPlane0ModifierLo);
            attributes.push_back(static_cast<EglInt>(first_object.format_modifier & 0xFFFFFFFFu));
            attributes.push_back(kEglPlane0ModifierHi);
            attributes.push_back(static_cast<EglInt>(first_object.format_modifier >> 32));
            attributes.push_back(kEglPlane1ModifierLo);
            attributes.push_back(static_cast<EglInt>(second_object.format_modifier & 0xFFFFFFFFu));
            attributes.push_back(kEglPlane1ModifierHi);
            attributes.push_back(static_cast<EglInt>(second_object.format_modifier >> 32));
        }
        // Convert like SDL's NV12 shader: BT.601, limited range. Without this,
        // Mali's external sampler gives visibly different colours.
        attributes.push_back(kEglYuvColorSpaceHint);
        attributes.push_back(kEglItuRec601);
        attributes.push_back(kEglSampleRangeHint);
        attributes.push_back(kEglYuvNarrowRange);
        attributes.push_back(kEglNone);
        const EglImage image =
            create_image_(display_, kNoEglDisplay, kEglLinuxDmaBuf, kNoEglDisplay, attributes.data());
        if (image == kNoEglImage)
        {
            SDL_GL_UnbindTexture(texture);
            lunanx::LogRuntimeEvent("knulli", "hwdec_zerocopy", "eglCreateImageKHR failed");
            return false;
        }
        // The GL texture keeps its own reference to the image, so it can be
        // destroyed as soon as it is attached; the dma-buf itself stays alive
        // through the picture's AVFrame.
        gl_image_(kGlTextureExternalOes, image);
        destroy_image_(display_, image);
        SDL_GL_UnbindTexture(texture);
        return true;
    }

    void Clear()
    {
        // Every image is destroyed right after use; kept for symmetry with
        // the ready_ check in the destructor path.
    }

  private:
    void* library_ = nullptr;
    EglDisplay display_ = kNoEglDisplay;
    bool ready_ = false;
    bool modifiers_ = false;
    EglDisplay (*get_display_)() = nullptr;
    const char* (*query_string_)(EglDisplay, EglInt) = nullptr;
    void* (*get_proc_)(const char*) = nullptr;
    EglImage (*create_image_)(EglDisplay, EglContext, EglEnum, EglClientBuffer, const EglInt*) = nullptr;
    EglBoolean (*destroy_image_)(EglDisplay, EglImage) = nullptr;
    void (*gl_image_)(unsigned, void*) = nullptr;
};

int EnvironmentNumber(const char* name, int fallback)
{
    const char* value = std::getenv(name);
    return value && *value ? std::atoi(value) : fallback;
}

// The first line of a small text file, trimmed; empty when it cannot be read.
std::string FirstLine(const std::string& path)
{
    std::ifstream file(path);
    std::string line;
    if (!std::getline(file, line)) return {};
    const auto begin = line.find_first_not_of(" \t");
    if (begin == std::string::npos) return {};
    const auto end = line.find_last_not_of(" \t\r");
    return line.substr(begin, end - begin + 1);
}

// The video nodes the kernel exposes, in the journal: they name the decoder
// the device uses (hantro, rkvdec, ...) and the media controller node the
// V4L2 Request API decoders are driven through.
void LogVideoDevices()
{
    glob_t videos {};
    if (glob("/sys/class/video4linux/video*", 0, nullptr, &videos) == 0)
    {
        for (std::size_t i = 0; i < videos.gl_pathc; ++i)
        {
            const std::string node = videos.gl_pathv[i];
            std::error_code error;
            const auto driver = std::filesystem::read_symlink(node + "/device/driver", error);
            lunanx::LogRuntimeEvent("knulli", "video_device",
                                    std::filesystem::path(node).filename().string() + " name=" +
                                        FirstLine(node + "/name") + " dev=" + FirstLine(node + "/dev") +
                                        " driver=" + (error ? std::string("?") : driver.filename().string()));
        }
        globfree(&videos);
    }
    else
        lunanx::LogRuntimeEvent("knulli", "video_device", "none");

    glob_t media {};
    if (glob("/dev/media*", 0, nullptr, &media) == 0)
    {
        std::string nodes;
        for (std::size_t i = 0; i < media.gl_pathc; ++i)
            nodes += (nodes.empty() ? "" : " ") + std::string(media.gl_pathv[i]);
        lunanx::LogRuntimeEvent("knulli", "media_devices", nodes);
        globfree(&media);
    }
    else
        lunanx::LogRuntimeEvent("knulli", "media_devices", "none");
}

std::string ErrorText(int error)
{
    char text[AV_ERROR_MAX_STRING_SIZE] {};
    av_strerror(error, text, sizeof(text));
    return text;
}

// FFmpeg's own messages go to the runtime journal, above all the V4L2 media
// driver and video node it chose. Debug and trace stay out of it, and a
// corrupt stream cannot flood the journal: the first messages only.
void FFmpegLog(void*, int level, const char* format, va_list arguments)
{
    if (level > AV_LOG_INFO) return;
    constexpr int kMaximumMessages = 300;
    static std::atomic<int> forwarded {0};
    const int index = forwarded.fetch_add(1, std::memory_order_relaxed);
    if (index > kMaximumMessages) return;
    if (index == kMaximumMessages)
    {
        lunanx::LogRuntimeEvent("knulli", "ffmpeg_info", "further FFmpeg messages suppressed");
        return;
    }
    char text[512];
    std::vsnprintf(text, sizeof(text), format, arguments);
    std::string message(text);
    while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) message.pop_back();
    if (message.empty()) return;
    lunanx::LogRuntimeEvent("knulli",
                            level <= AV_LOG_ERROR ? "ffmpeg_error"
                            : level <= AV_LOG_WARNING ? "ffmpeg_warning"
                                                      : "ffmpeg_info",
                            message);
}

void ForwardFFmpegLog()
{
    static std::once_flag once;
    std::call_once(once, [] {
        av_log_set_level(AV_LOG_INFO);
        av_log_set_callback(FFmpegLog);
    });
}

// LUNAONE_HWDEC=auto follows the "Video decoding" setting, =off keeps the
// software decoder, =v4l2request tries the hardware one whatever the setting.
enum class HardwareMode { Automatic, Off, On };

HardwareMode HardwareDecodeMode()
{
    const char* value = std::getenv("LUNAONE_HWDEC");
    if (!value || !*value) return HardwareMode::Automatic;
    std::string mode(value);
    std::transform(mode.begin(), mode.end(), mode.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    if (mode == "off" || mode == "0" || mode == "software") return HardwareMode::Off;
    if (mode == "v4l2request" || mode == "on" || mode == "1" || mode == "hardware") return HardwareMode::On;
    return HardwareMode::Automatic;
}

const char* DecoderPreferenceName(lunanx::PlaybackDecoder decoder)
{
    switch (decoder)
    {
    case lunanx::PlaybackDecoder::Hardware: return "hardware";
    case lunanx::PlaybackDecoder::Software: return "software";
    default: return "automatic";
    }
}

const char* HardwareModeName(HardwareMode mode)
{
    switch (mode)
    {
    case HardwareMode::Off: return "off";
    case HardwareMode::On: return "v4l2request";
    default: return "auto";
    }
}

// H.264 on the handheld. On an RK3566, mainline Linux exposes the Hantro VPU
// through the V4L2 Request API and a patched FFmpeg decodes there, without
// using the CPU; the frames come back as NV12. Everywhere else, and when the
// hardware cannot open, the same static FFmpeg decodes in software on the
// handheld's four cores. Settings › Advanced settings › Video optimization,
// both on by default since V1.5: the deblocking filter (no block artifacts,
// which build up until the next keyframe without it) and the low latency mode
// (slice threads only, each picture out as soon as it is decoded); turned off,
// the filter is skipped, its cost being high on these cores, and pictures are
// decoded on frame threads. The hardware decoder ignores both. LUNAONE_DEBLOCK,
// LUNAONE_LOW_DELAY and LUNAONE_HWDEC, when set, take precedence over the
// settings.
class Decoder
{
  public:
    Decoder(int fps, bool deblocking, bool low_delay, lunanx::PlaybackDecoder preference, bool nv12_textures,
            bool zero_copy)
        : queue_limit_(lunanx::video::MaximumBurstAccessUnits(fps)), nv12_textures_(nv12_textures),
          zero_copy_(zero_copy)
    {
        ForwardFFmpegLog();
        deblocking_ = EnvironmentNumber("LUNAONE_DEBLOCK", deblocking) != 0;
        low_delay_ = EnvironmentNumber("LUNAONE_LOW_DELAY", low_delay) != 0;
        threads_ = std::clamp(EnvironmentNumber("LUNAONE_DECODE_THREADS", 3), 1, 8);
        const auto mode = HardwareDecodeMode();
        LogVideoDevices();
        lunanx::LogRuntimeEvent("knulli", "decoder_request",
                                std::string("preference=") + DecoderPreferenceName(preference) +
                                    " env=" + HardwareModeName(mode) + " nv12_textures=" +
                                    (nv12_textures_ ? "1" : "0") + " zero_copy=" + (zero_copy_ ? "1" : "0"));
        const bool hardware = mode == HardwareMode::On ||
                              (mode == HardwareMode::Automatic && preference != lunanx::PlaybackDecoder::Software);
        bool opened = hardware && OpenHardware();
        if (!opened) opened = OpenSoftware(hardware);
        if (!opened || !frame_ || !packet_)
        {
            Release();
            throw std::runtime_error("H.264 decoder unavailable.");
        }
        try { worker_ = std::thread([this] { Run(); }); }
        catch (...) { Release(); throw; }
    }

    ~Decoder()
    {
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        wake_.notify_one();
        worker_.join();
        Release();
    }

    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    bool Submit(std::span<const std::uint8_t> bytes)
    {
        const auto now = Clock::now();
        std::lock_guard lock(mutex_);
        if (queue_.size() >= queue_limit_ || bytes.size() > lunanx::video::MaximumBurstQueueBytes - queued_bytes_ ||
            (!queue_.empty() && now - queue_.front().arrival >
                                    std::chrono::milliseconds(lunanx::video::MaximumBurstQueueDelayMs)))
            ResetQueue();
        if (bytes.size() > lunanx::video::MaximumBurstQueueBytes || (needs_idr_ && !lunanx::video::IsH264Keyframe(bytes)))
            return false;
        queue_.push_back({{bytes.begin(), bytes.end()}, now, generation_, needs_idr_});
        queued_bytes_ += bytes.size();
        needs_idr_ = false;
        wake_.notify_one();
        return true;
    }

    std::shared_ptr<Picture> Take()
    {
        std::lock_guard lock(mutex_);
        return std::exchange(latest_, {});
    }

    std::uint64_t Decoded() const { return decoded_.load(); }
    std::uint64_t Dropped() const { return dropped_.load(); }
    // Time spent copying VPU frames out of their DMA buffers, and how many:
    // the CPU cost of the hardware path.
    std::uint64_t CopyMicroseconds() const { return copy_us_.load(); }
    std::uint64_t Copies() const { return copies_.load(); }
    const char* Backend() const { return hardware_ ? "v4l2request" : "software"; }
    // Zero-copy is on while the renderer imports the VPU's dma-buf; it is
    // turned off for good the first time an import fails, and the frames are
    // then copied out of the dma-buf as before.
    bool ZeroCopy() const { return zero_copy_.load(); }
    void DisableZeroCopy() { zero_copy_ = false; }

  private:
    struct Unit
    {
        std::vector<std::uint8_t> bytes;
        Clock::time_point arrival;
        std::uint64_t generation;
        bool reset;
    };

    void ApplySoftwareOptions()
    {
        context_->thread_count = threads_;
        if (low_delay_)
        {
            context_->thread_type = FF_THREAD_SLICE;
            context_->flags |= AV_CODEC_FLAG_LOW_DELAY;
        }
        else
        {
            context_->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
        }
        context_->flags2 |= AV_CODEC_FLAG2_FAST;
        if (!deblocking_) context_->skip_loop_filter = AVDISCARD_ALL;
    }

    // The V4L2 Request API decoder: the Hantro (or another stateless) VPU
    // decodes, and FFmpeg hands back DRM PRIME frames in the driver's NV12.
    // Without a media controller node (the H700) it is not even tried, and
    // the software decoder takes over.
    bool OpenHardware()
    {
        const AVHWDeviceType type = av_hwdevice_find_type_by_name("v4l2request");
        if (type == AV_HWDEVICE_TYPE_NONE)
        {
            lunanx::LogRuntimeEvent("knulli", "hwdec_unavailable", "ffmpeg_without_v4l2request");
            return false;
        }
        // Stateless decoders live behind a media controller device. Without
        // one (the H700), do not even try: the decoder would only fail on the
        // first packet.
        glob_t media {};
        if (glob("/dev/media*", 0, nullptr, &media) != 0)
        {
            lunanx::LogRuntimeEvent("knulli", "hwdec_unavailable", "no_media_device");
            return false;
        }
        globfree(&media);
        int error = av_hwdevice_ctx_create(&hw_device_, type, nullptr, nullptr, 0);
        if (error < 0)
        {
            lunanx::LogRuntimeEvent("knulli", "hwdec_unavailable", "device_create " + ErrorText(error));
            hw_device_ = nullptr;
            return false;
        }
        AVCodecContext* context = avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_H264));
        if (!context)
        {
            av_buffer_unref(&hw_device_);
            return false;
        }
        context->hw_device_ctx = av_buffer_ref(hw_device_);
        if (!context->hw_device_ctx)
        {
            avcodec_free_context(&context);
            av_buffer_unref(&hw_device_);
            return false;
        }
        // The stateless decoder keeps the decode order and its CAPTURE queue:
        // one picture at a time, not frame threads.
        context->thread_count = 1;
        context->flags2 |= AV_CODEC_FLAG2_FAST;
        context->extra_hw_frames = 4;
        error = avcodec_open2(context, nullptr, nullptr);
        if (error < 0)
        {
            lunanx::LogRuntimeEvent("knulli", "hwdec_unavailable", "open " + ErrorText(error));
            avcodec_free_context(&context);
            av_buffer_unref(&hw_device_);
            return false;
        }
        context_ = context;
        hardware_ = true;
        lunanx::LogRuntimeEvent("knulli", "decoder", "backend=v4l2request pix_fmt=drm_prime");
        return true;
    }

    bool OpenSoftware(bool after_hardware)
    {
        AVCodecContext* context = avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_H264));
        if (!context) return false;
        context_ = context;
        ApplySoftwareOptions();
        const int error = avcodec_open2(context, nullptr, nullptr);
        if (error < 0)
        {
            lunanx::LogRuntimeEvent("knulli", "decoder_error", "software_open " + ErrorText(error));
            avcodec_free_context(&context_);
            return false;
        }
        hardware_ = false;
        lunanx::LogRuntimeEvent("knulli", "decoder",
                                std::string("backend=software") + (after_hardware ? " reason=fallback" : "") +
                                    " deblocking=" + (deblocking_ ? "1" : "0") + " low_delay=" +
                                    (low_delay_ ? "1" : "0") + " threads=" + std::to_string(threads_));
        return true;
    }

    // One decode failure waits for the next key frame; three in a row mean
    // this stream does not fit the hardware (a profile or a size it cannot
    // take) and the software decoder takes over for the rest of the game. A
    // failure before the first decoded picture is fatal at once: the hardware
    // does not work with this stream at all.
    void HardwareFailed(const std::string& reason, bool fatal = false)
    {
        if (!hardware_) return;
        if (!fatal && decoded_.load() > 0 && ++hardware_failures_ < 3) return;
        lunanx::LogRuntimeEvent("knulli", "hwdec_fallback", reason);
        ReopenSoftware();
    }

    // Opens the software decoder in place of the current one, keeping the old
    // context until the new one is ready. The next packet must be a key frame.
    bool ReopenSoftware()
    {
        AVCodecContext* previous = context_;
        context_ = nullptr;
        if (!OpenSoftware(true))
        {
            context_ = previous;
            return false;
        }
        avcodec_free_context(&previous);
        av_buffer_unref(&hw_device_);
        av_frame_unref(frame_);
        return true;
    }

    void ResetQueue()
    {
        queue_.clear();
        queued_bytes_ = 0;
        ++generation_;
        needs_idr_ = true;
    }

    void Run()
    {
        // Name the thread so top and the per-thread counters show where the
        // decoding and the DMA copies go.
        pthread_setname_np(pthread_self(), "luna-decode");
        for (;;)
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_) return;
            auto unit = std::move(queue_.front());
            queue_.pop_front();
            queued_bytes_ -= unit.bytes.size();
            lock.unlock();
            // The hardware was dropped silently at the first packet (see
            // DecodeUnit): take the software options on a key frame, so the
            // pictures never stop and the rest of the game gets the threads.
            if (reopen_software_ && lunanx::video::IsH264Keyframe(unit.bytes) && ReopenSoftware())
                reopen_software_ = false;
            if (unit.reset) avcodec_flush_buffers(context_);
            bool decoded = false;
            try { decoded = DecodeUnit(unit); }
            catch (const std::exception&) {}
            if (!decoded)
            {
                lock.lock();
                if (unit.generation == generation_) ResetQueue();
            }
        }
    }

    // Wraps a decoded frame. By default the VPU's DRM PRIME frame is copied
    // once into a reused, cached NV12 frame: reading the dma-buf from the CPU
    // is very slow (uncached memory), so uploading straight from it costs more
    // than the copy. With zero-copy the frame is kept in the VPU's buffer and
    // the render thread imports its dma-buf into a GL external texture. The
    // software decoder's frames are only referenced.
    std::shared_ptr<Picture> MakePicture(AVFrame* decoded)
    {
        AVFrame* owned = nullptr;
        FramePool* pool = nullptr;
        const bool hardware_frame = static_cast<AVPixelFormat>(decoded->format) == AV_PIX_FMT_DRM_PRIME;
        // Zero-copy: keep the frame in the VPU's buffer (only a reference is
        // taken, so the dma-buf stays alive) and let the render thread import
        // it. The texture then covers the coded size; the render crops to the
        // visible one.
        if (hardware_frame && zero_copy_.load())
        {
            owned = av_frame_alloc();
            if (!owned) return nullptr;
            if (av_frame_ref(owned, decoded) < 0)
            {
                av_frame_free(&owned);
                return nullptr;
            }
            int visible_width = decoded->width, visible_height = decoded->height;
            if (context_->width > 0) visible_width = std::min(visible_width, context_->width);
            if (context_->height > 0) visible_height = std::min(visible_height, context_->height);
            // NV12 samples chroma in pairs: even columns and lines only.
            visible_width &= ~1;
            visible_height &= ~1;
            if (visible_width < 2 || visible_height < 2)
            {
                av_frame_free(&owned);
                return nullptr;
            }
            auto picture = std::shared_ptr<Picture>(new Picture, [](Picture* picture) {
                av_frame_free(&picture->frame);
                delete picture;
            });
            picture->frame = owned;
            picture->width = visible_width;
            picture->height = visible_height;
            picture->texture_width = decoded->width;
            picture->texture_height = decoded->height;
            picture->drm = true;
            return picture;
        }
        int visible_width = decoded->width, visible_height = decoded->height;
        if (hardware_frame)
        {
            // Transfer into the coded size: the copy compares dimensions with
            // the source, and cropping to the visible size is only done when
            // the texture is uploaded.
            owned = pool_.Acquire(decoded->width, decoded->height);
            if (!owned) return nullptr;
            pool = &pool_;
            const auto copy_started = Clock::now();
            const int error = av_hwframe_transfer_data(owned, decoded, 0);
            copy_us_ += std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - copy_started)
                            .count();
            ++copies_;
            if (error < 0)
            {
                pool_.Release(owned);
                lunanx::LogRuntimeEvent("knulli", "hwdec_transfer_failed", ErrorText(error));
                return nullptr;
            }
            // The capture buffer is the coded size (1088 lines for a 1080p
            // stream); the codec's visible size is the one to show.
            if (context_->width > 0) visible_width = std::min(visible_width, context_->width);
            if (context_->height > 0) visible_height = std::min(visible_height, context_->height);
        }
        else
        {
            owned = av_frame_alloc();
            if (!owned) return nullptr;
            if (av_frame_ref(owned, decoded) < 0)
            {
                av_frame_free(&owned);
                return nullptr;
            }
        }
        const auto format = static_cast<AVPixelFormat>(owned->format);
        int width = std::min(owned->width, visible_width);
        int height = std::min(owned->height, visible_height);
        if (width < 2 || height < 2 || width > 4096 || height > 2304)
        {
            if (pool) pool->Release(owned); else av_frame_free(&owned);
            return nullptr;
        }
        bool nv12 = format == AV_PIX_FMT_NV12;
        if (nv12)
        {
            // An NV12 texture has one sample per chroma pair: whole columns
            // and lines only, as the Hantro VPU produces even sizes.
            width &= ~1;
            height &= ~1;
        }
        if (nv12 ? !nv12_textures_ : (format != AV_PIX_FMT_YUV420P && format != AV_PIX_FMT_YUVJ420P))
        {
            // A software SDL renderer takes IYUV only, and a rare 4:2:2 or
            // 4:4:4 stream has to become 4:2:0: one conversion, then the
            // planes go to SDL as they are.
            AVFrame* converted = ConvertToIYUV(owned, width, height);
            if (pool) pool->Release(owned); else av_frame_free(&owned);
            if (!converted) return nullptr;
            owned = converted;
            pool = nullptr;
            nv12 = false;
        }
        auto picture = std::shared_ptr<Picture>(new Picture, [](Picture* picture) {
            // The pooled NV12 frame goes back to the pool; anything else is
            // freed normally.
            if (picture->pool) picture->pool->Release(picture->frame);
            else av_frame_free(&picture->frame);
            delete picture;
        });
        picture->frame = owned;
        picture->pool = pool;
        picture->width = width;
        picture->height = height;
        picture->texture_width = width;
        picture->texture_height = height;
        picture->nv12 = nv12;
        return picture;
    }

    AVFrame* ConvertToIYUV(AVFrame* source, int width, int height)
    {
        AVFrame* converted = av_frame_alloc();
        if (!converted) return nullptr;
        converted->format = AV_PIX_FMT_YUV420P;
        converted->width = width;
        converted->height = height;
        if (av_frame_get_buffer(converted, 0) < 0)
        {
            av_frame_free(&converted);
            return nullptr;
        }
        scale_ = sws_getCachedContext(scale_, source->width, source->height,
                                      static_cast<AVPixelFormat>(source->format), width, height,
                                      AV_PIX_FMT_YUV420P, SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
        if (!scale_)
        {
            av_frame_free(&converted);
            return nullptr;
        }
        sws_scale(scale_, source->data, source->linesize, 0, source->height, converted->data,
                  converted->linesize);
        return converted;
    }

    bool DecodeUnit(const Unit& unit)
    {
        av_packet_unref(packet_);
        if (av_new_packet(packet_, static_cast<int>(unit.bytes.size())) < 0) return false;
        std::memcpy(packet_->data, unit.bytes.data(), unit.bytes.size());
        int error = avcodec_send_packet(context_, packet_);
        if (error < 0)
        {
            HardwareFailed("send_packet " + ErrorText(error));
            return false;
        }
        for (;;)
        {
            error = avcodec_receive_frame(context_, frame_);
            if (error == AVERROR(EAGAIN) || error == AVERROR_EOF) break;
            if (error < 0)
            {
                HardwareFailed("receive_frame " + ErrorText(error));
                return false;
            }
            // FFmpeg's get_format() retries without the hwaccel when its init
            // fails, and then decodes in software in this very context. The
            // backend would be a lie, and the fallback policy would never run:
            // say it, and let Run() take the software options at the next key
            // frame while the current pictures keep coming.
            if (hardware_ && static_cast<AVPixelFormat>(frame_->format) != AV_PIX_FMT_DRM_PRIME)
            {
                lunanx::LogRuntimeEvent("knulli", "hwdec_unavailable", "hwaccel_init_failed");
                hardware_ = false;
                reopen_software_ = true;
            }
            auto picture = MakePicture(frame_);
            if (!picture)
            {
                HardwareFailed("transfer_failed", true);
                return false;
            }
            hardware_failures_ = 0;
            ++decoded_;
            std::lock_guard lock(mutex_);
            if (unit.generation == generation_)
            {
                // The renderer only takes the newest picture, so one that is
                // still waiting here when the next arrives is a skipped
                // picture: count it rather than hide it.
                if (latest_) ++dropped_;
                latest_ = std::move(picture);
            }
        }
        return true;
    }

    void Release()
    {
        if (scale_) sws_freeContext(scale_);
        scale_ = nullptr;
        av_packet_free(&packet_);
        av_frame_free(&frame_);
        avcodec_free_context(&context_);
        av_buffer_unref(&hw_device_);
    }

    AVCodecContext* context_ {};
    AVFrame* frame_ = av_frame_alloc();
    AVPacket* packet_ = av_packet_alloc();
    SwsContext* scale_ {};
    FramePool pool_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Unit> queue_;
    const std::size_t queue_limit_;
    std::size_t queued_bytes_ = 0;
    std::uint64_t generation_ = 0;
    bool needs_idr_ = true, stopping_ = false;
    std::shared_ptr<Picture> latest_;
    std::atomic<std::uint64_t> decoded_ {0};
    std::atomic<std::uint64_t> dropped_ {0};
    std::atomic<std::uint64_t> copy_us_ {0};
    std::atomic<std::uint64_t> copies_ {0};
    std::thread worker_;
    const bool nv12_textures_;
    std::atomic<bool> zero_copy_ {false};
    bool deblocking_ = false, low_delay_ = false;
    int threads_ = 3;
    std::atomic<bool> hardware_ {false};
    int hardware_failures_ = 0;
    bool reopen_software_ = false;
    AVBufferRef* hw_device_ {};
};

// Opus to SDL's audio output, with the same buffer as the Linux player.
class Audio
{
  public:
    explicit Audio(const lunanx::PlaybackPreferences& settings)
        : volume_(settings.volume), buffer_(settings.buffer_ms)
    {
        if (!settings.audio || !decoder_) return;
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        {
            lunanx::LogRuntimeEvent("knulli", "audio_unavailable", SDL_GetError());
            return;
        }
        initialized_ = true;
        SDL_AudioSpec requested {};
        requested.freq = 48'000;
        requested.format = AUDIO_S16SYS;
        requested.channels = 2;
        requested.samples = 512;
        requested.callback = Render;
        requested.userdata = this;
        device_ = SDL_OpenAudioDevice(nullptr, 0, &requested, nullptr, 0);
        if (!device_) lunanx::LogRuntimeEvent("knulli", "audio_unavailable", SDL_GetError());
    }

    ~Audio()
    {
        if (device_) SDL_CloseAudioDevice(device_);
        if (decoder_) opus_decoder_destroy(decoder_);
        if (initialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }

    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    void Submit(std::span<const std::uint8_t> packet, std::uint16_t sequence)
    {
        if (!device_) return;
        const int samples = recovery_.Decode(decoder_, packet, sequence, pcm_);
        if (samples <= 0) return;
        lunanx::audio::ApplyVolume({pcm_.data(), static_cast<std::size_t>(samples) * 2}, volume_);
        const auto queued = buffer_.Submit({pcm_.data(), static_cast<std::size_t>(samples) * 2});
        if (!playing_ && queued >= buffer_.Target())
        {
            SDL_PauseAudioDevice(device_, 0);
            playing_ = true;
        }
    }

  private:
    static void Render(void* data, Uint8* bytes, int length)
    {
        auto& self = *static_cast<Audio*>(data);
        self.buffer_.Render({reinterpret_cast<std::int16_t*>(bytes), static_cast<std::size_t>(length) / 2});
    }

    const int volume_;
    lunanx::audio::PcmBuffer buffer_;
    OpusDecoder* decoder_ = opus_decoder_create(48000, 2, nullptr);
    std::array<std::int16_t, 5760 * 2> pcm_ {};
    lunanx::audio::OpusRecovery recovery_;
    SDL_AudioDeviceID device_ = 0;
    bool initialized_ = false, playing_ = false;
};

SDL_GameController* OpenController()
{
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i))
            if (auto* controller = SDL_GameControllerOpen(i)) return controller;
    return nullptr;
}

// The game's cover for the launch screen, from Amazon's image hosts.
Bitmap DownloadCover(const std::string& address)
{
    try
    {
        if (!address.starts_with("https://")) return {};
        const auto host = address.substr(8, address.find('/', 8) - 8);
        if (!host.ends_with(".media-amazon.com") && !host.ends_with(".images-amazon.com")) return {};
        const auto response = lunanx::HttpClient {}.Get(address, "LunaONE", {}, 3, 8);
        if (response.status_code != 200 || response.body.size() > 8 * 1024 * 1024) return {};
        return DecodeImage(response.body);
    }
    catch (const std::exception&)
    {
        return {};
    }
}

// The launch screen: cover, title, progress, and how to cancel.
void DrawLaunch(Canvas& canvas, Fonts& fonts, const Bitmap& cover, const std::string& title, const std::string& status,
                int pulse)
{
    const float w = static_cast<float>(canvas.Width()), h = static_cast<float>(canvas.Height());
    const float unit = std::min(w / 640, h / 480);
    canvas.Clear(0xff0c0820);
    canvas.Backdrop({0, 0, w, h});
    const float cover_w = 120 * unit, cover_h = 160 * unit, top = h / 2 - 150 * unit;
    const lunanx::ui::Box cover_box {(w - cover_w) / 2, top, cover_w, cover_h};
    if (cover.width > 0) canvas.Image(cover, cover_box, 10 * unit, 1, false);
    else canvas.FillRoundRect(cover_box, 10 * unit, 0xff201739);
    const auto line = [&](const std::string& text, float y, float size, lunanx::ui::Font font, std::uint32_t color) {
        const auto shown = fonts.Ellipsize(text, size, font, w - 40 * unit);
        fonts.Draw(canvas, shown, (w - fonts.Width(shown, size, font)) / 2, y, size, font, color, 1);
    };
    line(title, top + cover_h + 12 * unit, 20 * unit, lunanx::ui::Font::Bold, 0xffffffff);
    line(status, top + cover_h + 42 * unit, 15 * unit, lunanx::ui::Font::Regular, 0xffc9c2e0);
    for (int i = 0; i < 3; ++i)
    {
        const float x = w / 2 - 22 * unit + i * 17 * unit;
        canvas.FillRoundRect({x, top + cover_h + 72 * unit, 10 * unit, 10 * unit}, 2 * unit,
                             i == pulse ? 0xffffffff : 0x55ffffff);
    }
    line("B : " + lunanx::Tr("Annuler le lancement du jeu"), h - 40 * unit, 14 * unit, lunanx::ui::Font::Regular,
         0xffc9c2e0);
}

// ui::PaintGameKeyboard's canvas: the keyboard's panel only, drawn opaque
// and shown slightly translucent over the picture (offset: the panel's corner).
class KeyboardCanvas
{
  public:
    KeyboardCanvas(Canvas& canvas, Fonts& fonts, float dx, float dy) : canvas_(canvas), fonts_(fonts), dx_(dx), dy_(dy) {}

    void RoundRect(float left, float top, float width, float height, float radius, std::uint32_t fill,
                   std::uint32_t stroke, float line)
    {
        const lunanx::ui::Box box {left - dx_, top - dy_, width, height};
        if (fill >> 24) canvas_.FillRoundRect(box, radius, fill, 1);
        if ((stroke >> 24) && line > 0) canvas_.StrokeRoundRect(box, radius, line, stroke, 1);
    }
    void Polygon(const std::vector<float>& points, std::uint32_t fill, std::uint32_t stroke, float line)
    {
        std::vector<float> moved(points);
        for (std::size_t i = 0; i + 1 < moved.size(); i += 2)
        {
            moved[i] -= dx_;
            moved[i + 1] -= dy_;
        }
        if (fill >> 24) canvas_.FillPolygon(moved, fill);
        if ((stroke >> 24) && line > 0)
            for (std::size_t i = 0, corners = moved.size() / 2; i < corners; ++i)
            {
                const std::size_t j = (i + 1) % corners;
                canvas_.Line(moved[i * 2], moved[i * 2 + 1], moved[j * 2], moved[j * 2 + 1], line, stroke);
            }
    }
    void Line(float x1, float y1, float x2, float y2, std::uint32_t color, float line)
    {
        if ((color >> 24) && line > 0) canvas_.Line(x1 - dx_, y1 - dy_, x2 - dx_, y2 - dy_, line, color);
    }
    float TextWidth(const std::string& text, float size) { return fonts_.Width(text, size, lunanx::ui::Font::Bold); }
    void Text(const std::string& text, float x, float y, float size, std::uint32_t color)
    {
        const float top = y - fonts_.LineHeight(size, lunanx::ui::Font::Bold) / 2;
        fonts_.Draw(canvas_, text, x - TextWidth(text, size) / 2 - dx_, top - dy_, size, lunanx::ui::Font::Bold,
                    color | 0xff000000u, ((color >> 24) & 255) / 255.0f);
    }

  private:
    Canvas& canvas_;
    Fonts& fonts_;
    float dx_, dy_;
};

// A texture showing a canvas.
struct CanvasTexture
{
    SDL_Texture* texture = nullptr;
    int width = 0, height = 0;

    ~CanvasTexture()
    {
        if (texture) SDL_DestroyTexture(texture);
    }

    bool Upload(SDL_Renderer* renderer, const Canvas& canvas)
    {
        if (!texture || width != canvas.Width() || height != canvas.Height())
        {
            if (texture) SDL_DestroyTexture(texture);
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                        canvas.Width(), canvas.Height());
            width = canvas.Width();
            height = canvas.Height();
            if (!texture) return false;
            SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        }
        return SDL_UpdateTexture(texture, nullptr, canvas.Pixels(), canvas.Width() * 4) == 0;
    }
};

std::string Utf8(std::uint32_t code)
{
    std::string text;
    if (code < 0x80)
        text += static_cast<char>(code);
    else if (code < 0x800)
    {
        text += static_cast<char>(0xc0 | (code >> 6));
        text += static_cast<char>(0x80 | (code & 0x3f));
    }
    else if (code < 0x10000)
    {
        text += static_cast<char>(0xe0 | (code >> 12));
        text += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
        text += static_cast<char>(0x80 | (code & 0x3f));
    }
    return text;
}

// A key of a USB keyboard as a browser's KeyboardEvent.key, and where it
// sits. The W A S D, Q and E places and the number row go by place, as on a
// US keyboard, as games expect; the other letters by their label.
bool LunaKey(const SDL_Keysym& keysym, std::string& key, lunanx::input::KeyLocation& location)
{
    using lunanx::input::KeyLocation;
    location = KeyLocation::Standard;
    switch (keysym.scancode)
    {
    case SDL_SCANCODE_Q: key = "q"; return true;
    case SDL_SCANCODE_W: key = "w"; return true;
    case SDL_SCANCODE_E: key = "e"; return true;
    case SDL_SCANCODE_A: key = "a"; return true;
    case SDL_SCANCODE_S: key = "s"; return true;
    case SDL_SCANCODE_D: key = "d"; return true;
    case SDL_SCANCODE_1: key = "1"; return true;
    case SDL_SCANCODE_2: key = "2"; return true;
    case SDL_SCANCODE_3: key = "3"; return true;
    case SDL_SCANCODE_KP_0: key = "0"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_1: key = "1"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_2: key = "2"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_3: key = "3"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_4: key = "4"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_5: key = "5"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_6: key = "6"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_7: key = "7"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_8: key = "8"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_9: key = "9"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_PERIOD: key = "."; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_PLUS: key = "+"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_MINUS: key = "-"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_MULTIPLY: key = "*"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_DIVIDE: key = "/"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_EQUALS: key = "="; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_KP_ENTER: key = "Enter"; location = KeyLocation::Numpad; return true;
    case SDL_SCANCODE_LSHIFT: key = "Shift"; location = KeyLocation::Left; return true;
    case SDL_SCANCODE_RSHIFT: key = "Shift"; location = KeyLocation::Right; return true;
    case SDL_SCANCODE_LCTRL: key = "Control"; location = KeyLocation::Left; return true;
    case SDL_SCANCODE_RCTRL: key = "Control"; location = KeyLocation::Right; return true;
    case SDL_SCANCODE_LALT: key = "Alt"; location = KeyLocation::Left; return true;
    case SDL_SCANCODE_RALT: key = "Alt"; location = KeyLocation::Right; return true;
    case SDL_SCANCODE_LGUI: key = "Meta"; location = KeyLocation::Left; return true;
    case SDL_SCANCODE_RGUI: key = "Meta"; location = KeyLocation::Right; return true;
    default: break;
    }
    if (keysym.scancode >= SDL_SCANCODE_F1 && keysym.scancode <= SDL_SCANCODE_F12)
    {
        key = "F" + std::to_string(keysym.scancode - SDL_SCANCODE_F1 + 1);
        return true;
    }
    switch (keysym.sym)
    {
    case SDLK_RETURN: key = "Enter"; return true;
    case SDLK_ESCAPE: key = "Escape"; return true;
    case SDLK_BACKSPACE: key = "Backspace"; return true;
    case SDLK_TAB: key = "Tab"; return true;
    case SDLK_SPACE: key = " "; return true;
    case SDLK_DELETE: key = "Delete"; return true;
    case SDLK_INSERT: key = "Insert"; return true;
    case SDLK_HOME: key = "Home"; return true;
    case SDLK_END: key = "End"; return true;
    case SDLK_PAGEUP: key = "PageUp"; return true;
    case SDLK_PAGEDOWN: key = "PageDown"; return true;
    case SDLK_LEFT: key = "ArrowLeft"; return true;
    case SDLK_RIGHT: key = "ArrowRight"; return true;
    case SDLK_UP: key = "ArrowUp"; return true;
    case SDLK_DOWN: key = "ArrowDown"; return true;
    case SDLK_CAPSLOCK: key = "CapsLock"; return true;
    default: break;
    }
    // A character: SDL names it by its code point, in lower case.
    const auto code = static_cast<std::uint32_t>(keysym.sym);
    if (code >= 0x20 && code != 0x7f && code < 0x10000 && !(code >= 0xd800 && code < 0xe000))
    {
        key = Utf8(code >= 'A' && code <= 'Z' ? code - 'A' + 'a' : code);
        return true;
    }
    return false;
}

// The accelerated GLES2 renderer takes NV12 textures directly; the software
// renderer does not, and the decoder then splits the chroma itself.
bool Nv12Textures(SDL_Renderer* renderer)
{
    SDL_RendererInfo info {};
    if (SDL_GetRendererInfo(renderer, &info) != 0) return false;
    for (Uint32 i = 0; i < info.num_texture_formats; ++i)
        if (info.texture_formats[i] == SDL_PIXELFORMAT_NV12) return true;
    return false;
}
} // namespace

bool LeaveButtons::Update(SDL_GameController* controller, const lunanx::input::GamepadState& state)
{
    using namespace lunanx::input;
    const bool select = (state.buttons & kBack) != 0, start = (state.buttons & kStart) != 0;
    // MENU, unless it is SELECT itself (MENU and SELECT then go down together).
    const bool menu = controller && SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_GUIDE) && !select;
    const bool menu_pressed = menu && !menu_was_down_;
    menu_was_down_ = menu;
    const auto now = Clock::now();
    if (select && start)
    {
        if (!holding_)
        {
            holding_ = true;
            held_since_ = now;
        }
    }
    else
    {
        if (holding_ && !fired_) tapped_ = true;
        holding_ = false;
        fired_ = false;
    }
    if (select && start) chord_ = true;
    else if (!select && !start) chord_ = false;
    if (menu_pressed) return true;
    if (holding_ && !fired_ && now - held_since_ >= 1s)
    {
        fired_ = true;
        return true;
    }
    return false;
}

bool LeaveButtons::TakeTap()
{
    const bool tapped = tapped_;
    tapped_ = false;
    return tapped;
}

void LeaveButtons::Reset()
{
    holding_ = menu_was_down_ = fired_ = tapped_ = chord_ = false;
}

void Play(Screen& screen, const lunanx::luna::LunaClient& client, const lunanx::luna::Game& game)
{
    // Which game is being launched, in the journal: the support log must say
    // it, and the stream session's create_request only carries the identifier.
    lunanx::LogRuntimeEvent("knulli", "play", "game_id=" + game.game_id + " asin=" + game.asin + " title=" + game.title);
    const auto settings = lunanx::LoadPlaybackPreferences();
    // Apply the journal setting in case it changed since the app started.
    lunanx::SetRuntimeJournalVerbose(settings.detailed_logs);
    const auto resolved = lunanx::ResolvedPlaybackPreferences(settings);
    // RK3566: hold the CPU and the GPU to the chosen frequencies for this game.
    // The guard puts the system's own values back when Play returns; a game
    // killed outright has them restored at the next start-up.
    PowerClocks clocks(settings.cpu_max_mhz, settings.gpu_max_mhz);
    // Zero-copy is on by default: import the VPU's dma-buf into a GL external
    // texture instead of copying it out, which saves about 0.7 of one core on
    // the RK3566. When the renderer or the Mali/EGL stack cannot do it,
    // Initialize fails and the frames are copied as before; LUNAONE_HWDEC_ZEROCOPY=0
    // forces the copy.
    DmaBufImporter importer;
    const bool zero_copy = EnvironmentNumber("LUNAONE_HWDEC_ZEROCOPY", settings.zero_copy ? 1 : 0) != 0 &&
                           importer.Initialize(screen.renderer);
    if (zero_copy) lunanx::LogRuntimeEvent("knulli", "hwdec_zerocopy", "enabled");
    Decoder decoder(resolved.fps, settings.deblocking, settings.low_delay, settings.decoder,
                    Nv12Textures(screen.renderer), zero_copy);
    Audio audio(settings);
    std::mutex status_mutex;
    std::string status = lunanx::LaunchStatusText({}, 1);
    int stage = 1;
    lunanx::LunaStreamSession session(client, game, {
        [&](auto bytes, auto) { return decoder.Submit(bytes); },
        [&](auto bytes, auto sequence) { audio.Submit(bytes, sequence); },
        [&](const std::string& text) {
            lunanx::LogRuntimeEvent("knulli", "stream_status", text);
            std::lock_guard lock(status_mutex);
            const int next = lunanx::LaunchStage(text);
            if (next < stage) return;
            stage = next;
            status = lunanx::LaunchStatusText(text, next);
        }});
    auto cover_download = std::async(std::launch::async, DownloadCover,
                                     game.image_portrait.empty() ? game.image_landscape : game.image_portrait);
    Bitmap cover;

    int width = 0, height = 0;
    SDL_GetRendererOutputSize(screen.renderer, &width, &height);
    Canvas launch(width, height);
    CanvasTexture launch_texture, hud_texture, keyboard_texture;
    SDL_Rect keyboard_place {};
    std::uint64_t keyboard_revision = 0;
    bool keyboard_shown = false;
    SDL_GameController* named = nullptr;
    SDL_Texture* video = nullptr;
    Uint32 video_format = 0;
    int video_width = 0, video_height = 0;
    SDL_GameController* controller = OpenController();
    lunanx::PerformanceOverlay overlay(settings.diagnostics);
    LeaveButtons leave;
    std::uint64_t shown = 0;
    bool launching = true, leaving = false, cancel_was_down = true;
    auto began = Clock::now(), next_launch_frame = Clock::now(), next_hud = Clock::now(), next_metrics = Clock::now();
    // Presentation statistics, reset at each metrics line: the longest wait
    // between two pictures (a visible stutter) and the average time SDL spent
    // uploading a picture to the GPU.
    auto last_picture = Clock::now();
    int gap_max_ms = 0;
    long long upload_us = 0;
    int uploads = 0;
    std::string hud;
    const auto metrics_text = [&] {
        const auto counters = session.Stats();
        const auto copies = decoder.Copies();
        char copy_text[16];
        std::snprintf(copy_text, sizeof copy_text, "%.2f",
                      copies > 0 ? decoder.CopyMicroseconds() / 1000.0 / copies : 0.0);
        return std::string("backend=") + decoder.Backend() + " zero_copy=" + (decoder.ZeroCopy() ? "1" : "0") +
               " shown=" + std::to_string(shown) +
               " decoded=" + std::to_string(decoder.Decoded()) +
               " dropped=" + std::to_string(decoder.Dropped()) +
               " copy_ms=" + copy_text +
               " gap_max_ms=" + std::to_string(gap_max_ms) +
               " upload_ms=" + std::to_string(uploads > 0 ? upload_us / uploads / 1000 : 0) +
               " video=" + std::to_string(video_width) + "x" + std::to_string(video_height) +
               " video_units=" + std::to_string(counters.video_units) +
               " audio_packets=" + std::to_string(counters.audio_packets) +
               " gamepad_changes=" + std::to_string(counters.gamepad_changes);
    };
    // A USB mouse: its pointer shows once it moves, hidden and captured
    // (movements only) while the game asks; Ctrl+Alt+Shift+Z frees it until
    // the next click. The picture's place gives the pointer's in percent.
    bool mouse_seen = false, mouse_freed = false, relative_mode = false, cursor_shown = false;
    // The game's pointer, as Luna sends it (null: SDL's arrow until it comes),
    // the revision it was made for, and whether the game hides its pointer.
    SDL_Cursor* game_cursor = nullptr;
    std::uint64_t cursor_revision = 0;
    bool game_hides_cursor = false;
    SDL_Rect picture_place {0, 0, width, height};
    const auto percent = [&](int x, int y) {
        const double px = picture_place.w > 0 ? (x - picture_place.x) * 100.0 / picture_place.w : 50;
        const double py = picture_place.h > 0 ? (y - picture_place.y) * 100.0 / picture_place.h : 50;
        return std::pair {std::clamp(px, 0.0, 100.0), std::clamp(py, 0.0, 100.0)};
    };
    session.Start();

    // Terminating is set by the SIGTERM handler (ROCKNIX's exit hotkey): leave
    // the game so the clock caps and the rest are put back before the SIGKILL.
    while (!leaving && !Terminating.load() && !session.Finished())
    {
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_QUIT) leaving = true;
            else if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP)
            {
                const bool down = event.type == SDL_KEYDOWN;
                // Escape leaves the launch screen; in the game it is the game's.
                if (launching)
                {
                    if (down && event.key.keysym.sym == SDLK_ESCAPE) leaving = true;
                    continue;
                }
                if (event.key.repeat) continue;
                // Ctrl+Alt+Shift+Q leaves, Ctrl+Alt+Shift+Z frees the mouse,
                // as on a computer.
                const auto mods = SDL_GetModState();
                if (down && (mods & KMOD_CTRL) && (mods & KMOD_ALT) && (mods & KMOD_SHIFT))
                {
                    if (event.key.keysym.sym == SDLK_q) { leaving = true; continue; }
                    if (event.key.keysym.sym == SDLK_z)
                    {
                        mouse_freed = true;
                        session.ReleaseKeyboardMouse();
                        continue;
                    }
                }
                std::string key;
                lunanx::input::KeyLocation location {};
                // Space + Escape leaves too.
                if (LunaKey(event.key.keysym, key, location) && session.SendKey(key, location, down)) leaving = true;
            }
            else if (event.type == SDL_MOUSEMOTION && event.motion.which != SDL_TOUCH_MOUSEID && !launching)
            {
                mouse_seen = true;
                const auto [x, y] = percent(event.motion.x, event.motion.y);
                session.SendMouseMotion(event.motion.xrel, event.motion.yrel, x, y);
            }
            else if ((event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) &&
                     event.button.which != SDL_TOUCH_MOUSEID && !launching)
            {
                mouse_seen = true;
                const bool down = event.type == SDL_MOUSEBUTTONDOWN;
                // A game with a captured mouse takes it back with the click.
                if (down && mouse_freed && session.PointerRelative())
                {
                    mouse_freed = false;
                    continue;
                }
                // SDL numbers the buttons as the web client: 1 left, 2 middle,
                // 3 right, 4 back, 5 forward.
                session.SendMouseButton(event.button.button, down);
            }
            else if (event.type == SDL_MOUSEWHEEL && event.wheel.which != SDL_TOUCH_MOUSEID && !launching)
            {
                const int flip = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
                // SDL counts up away from the user; the game 120 a notch, down positive.
                session.SendMouseWheel(event.wheel.x * flip * lunanx::input::kWheelNotch,
                                       -event.wheel.y * flip * lunanx::input::kWheelNotch);
            }
            else if (event.type == SDL_CONTROLLERDEVICEADDED || event.type == SDL_CONTROLLERDEVICEREMOVED)
            {
                if (controller && !SDL_GameControllerGetAttached(controller))
                {
                    SDL_GameControllerClose(controller);
                    controller = nullptr;
                }
                if (!controller) controller = OpenController();
            }
        }
        auto state = controller ? lunaone::desktop::ReadControllerState(controller) : lunanx::input::GamepadState {};
        if (leave.Update(controller, state) || lunanx::input::ExitStreamChord(state)) leaving = true;
        // SELECT + START: the technical info on or off, the game left out.
        if (leave.TakeTap() && !launching) overlay.Toggle();
        if (leave.Chord())
            state.buttons &= static_cast<std::uint16_t>(~(lunanx::input::kBack | lunanx::input::kStart));
        const auto now = Clock::now();
        if (launching)
        {
            // B on the launch screen goes back to the library.
            const bool cancel = (state.buttons & lunanx::input::kB) != 0;
            if (cancel && !cancel_was_down) leaving = true;
            cancel_was_down = cancel;
            session.SetGamepad({});
        }
        else
        {
            if (controller != named && (named = controller))
                session.SetControllerFamily(lunaone::desktop::ControllerFamilyOf(controller));
            session.SetControllerConnected(controller != nullptr);
            session.SetGamepad(overlay.Update(state));
        }
        // The mouse captured while the game wants its movements only, its
        // pointer shown otherwise once it has moved, unless a controller is
        // in hand (the built-in controls count): the mouse works either way.
        if (const auto revision = session.CursorRevision(); revision != cursor_revision)
        {
            cursor_revision = revision;
            const auto image = session.GameCursor();
            SDL_Cursor* made = nullptr;
            if (image && !image->transparent)
                if (auto* surface = SDL_CreateRGBSurfaceWithFormatFrom(const_cast<std::uint8_t*>(image->rgba.data()),
                                                                      image->width, image->height, 32, image->width * 4,
                                                                      SDL_PIXELFORMAT_RGBA32))
                {
                    made = SDL_CreateColorCursor(surface, image->hotspot_x, image->hotspot_y);
                    SDL_FreeSurface(surface);
                }
            SDL_SetCursor(made ? made : SDL_GetDefaultCursor());
            if (game_cursor) SDL_FreeCursor(game_cursor);
            game_cursor = made;
            game_hides_cursor = image && image->transparent;
        }
        {
            const bool wanted = session.PointerRelative();
            if (!wanted) mouse_freed = false;
            const bool relative = !launching && mouse_seen && wanted && !mouse_freed;
            if (relative != relative_mode)
            {
                relative_mode = relative;
                SDL_SetRelativeMouseMode(relative ? SDL_TRUE : SDL_FALSE);
            }
            const bool cursor = !launching && mouse_seen && !relative && !controller && !game_hides_cursor;
            if (cursor != cursor_shown)
            {
                cursor_shown = cursor;
                SDL_ShowCursor(cursor ? SDL_ENABLE : SDL_DISABLE);
            }
        }
        // The on-screen keyboard (L1 + L2 + R1 + R2): drawn again when it changes.
        if (const auto revision = session.KeyboardRevision(); revision != keyboard_revision)
        {
            keyboard_revision = revision;
            const auto keyboard = session.Keyboard();
            keyboard_shown = false;
            if (keyboard)
            {
                // Drawn solid on its own texture, which the opacity setting
                // then fades as a whole; its letters a little less.
                auto solid = *keyboard;
                solid.opacity = 1;
                const auto layout = lunanx::ui::LayoutGameKeyboard(keyboard->rows, static_cast<float>(width),
                                                                   static_cast<float>(height), 76, keyboard->scale,
                                                                   keyboard->place);
                keyboard_place = {static_cast<int>(layout.left), static_cast<int>(layout.top),
                                  static_cast<int>(std::ceil(layout.width)), static_cast<int>(std::ceil(layout.height))};
                if (keyboard_place.w > 0 && keyboard_place.h > 0)
                {
                    Canvas panel(keyboard_place.w, keyboard_place.h);
                    panel.Clear(lunanx::ui::keyboard_paint::kPanel | 0xff000000u);
                    KeyboardCanvas paint(panel, screen.fonts, static_cast<float>(keyboard_place.x),
                                         static_cast<float>(keyboard_place.y));
                    lunanx::ui::PaintGameKeyboard(paint, solid, static_cast<float>(width), static_cast<float>(height));
                    keyboard_shown = keyboard_texture.Upload(screen.renderer, panel);
                    const float fade = 0.3f + 0.7f * std::clamp(keyboard->opacity, 0.0f, 1.0f);
                    if (keyboard_shown)
                        SDL_SetTextureAlphaMod(keyboard_texture.texture,
                                               static_cast<Uint8>(std::lround(235 * fade)));
                }
            }
        }

        bool drawn = false;
        if (auto picture = decoder.Take())
        {
            // A DRM PRIME picture is imported into a GL external texture; any
            // other picture keeps its planes and goes into an NV12 or IYUV
            // texture. The texture covers the picture's buffer size, which is
            // the coded size for a DRM PRIME frame and the visible size for the
            // others.
            Uint32 wanted_format = SDL_PIXELFORMAT_IYUV;
            if (picture->drm)
                wanted_format = SDL_PIXELFORMAT_EXTERNAL_OES;
            else if (picture->nv12)
                wanted_format = SDL_PIXELFORMAT_NV12;
            if (!video || video_width != picture->texture_width || video_height != picture->texture_height ||
                video_format != wanted_format)
            {
                if (video) SDL_DestroyTexture(video);
                video = SDL_CreateTexture(screen.renderer, wanted_format,
                                          picture->drm ? SDL_TEXTUREACCESS_STATIC : SDL_TEXTUREACCESS_STREAMING,
                                          picture->texture_width, picture->texture_height);
                video_width = picture->texture_width;
                video_height = picture->texture_height;
                video_format = wanted_format;
                if (!video) throw std::runtime_error(std::string("SDL: ") + SDL_GetError());
            }
            const auto upload_started = Clock::now();
            if (picture->drm)
            {
                // Point the external texture at the VPU's dma-buf: no pixel is
                // copied. When the EGL/Mali stack refuses it, drop zero-copy
                // for good and let the decoder copy the frames again.
                if (!importer.Attach(video, picture->frame, picture->texture_width, picture->texture_height))
                {
                    decoder.DisableZeroCopy();
                    lunanx::LogRuntimeEvent("knulli", "hwdec_zerocopy", "attach_failed falling_back");
                    continue;
                }
            }
            // The other frames hold their planes as decoded: NV12 straight from
            // the VPU's mapped buffer, or the software decoder's 4:2:0 planes.
            else if (picture->nv12)
                SDL_UpdateNVTexture(video, nullptr, picture->frame->data[0], picture->frame->linesize[0],
                                    picture->frame->data[1], picture->frame->linesize[1]);
            else
                SDL_UpdateYUVTexture(video, nullptr, picture->frame->data[0], picture->frame->linesize[0],
                                     picture->frame->data[1], picture->frame->linesize[1],
                                     picture->frame->data[2], picture->frame->linesize[2]);
            upload_us +=
                std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - upload_started).count();
            ++uploads;
            launching = false;
            SDL_SetRenderDrawColor(screen.renderer, 0, 0, 0, 255);
            SDL_RenderClear(screen.renderer);
            // The picture as large as the screen allows, in its own shape.
            const double scale = std::min(static_cast<double>(width) / picture->width, static_cast<double>(height) / picture->height);
            const int shown_w = static_cast<int>(picture->width * scale), shown_h = static_cast<int>(picture->height * scale);
            const SDL_Rect target {(width - shown_w) / 2, (height - shown_h) / 2, shown_w, shown_h};
            picture_place = target;
            // A DRM PRIME texture covers the coded size; show the visible part.
            const SDL_Rect source {0, 0, picture->width, picture->height};
            SDL_RenderCopy(screen.renderer, video, picture->drm ? &source : nullptr, &target);
            ++shown;
            if (shown > 1)
                gap_max_ms = std::max(gap_max_ms,
                                      static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          now - last_picture).count()));
            last_picture = now;
            // The counters also go to the journal while the game runs, so a
            // game that is killed or crashes still leaves proof of the decoder
            // that produced the pictures. `backend` alone only says which
            // decoder was opened; `decoded` and `shown` say it delivered.
            if (now >= next_metrics)
            {
                lunanx::LogRuntimeEvent("knulli", "stream_metrics", metrics_text());
                next_metrics = now + 10s;
                gap_max_ms = 0;
                upload_us = 0;
                uploads = 0;
            }
            overlay.Sample({session.Stats().received_bytes, shown});
            if (overlay.Visible())
            {
                if (hud.empty() || now >= next_hud)
                {
                    hud = overlay.Format(NetworkLabel(), BatteryPercent(), video_height);
                    next_hud = now + 1s;
                    const float size = std::max(11.0f, height / 32.0f);
                    Canvas line(width, static_cast<int>(size * 1.8f));
                    line.Clear(0xff000000);
                    screen.fonts.Draw(line, screen.fonts.Ellipsize(hud, size, lunanx::ui::Font::Mono, width - 16.0f), 8,
                                      size * 0.35f, size, lunanx::ui::Font::Mono, 0xffffffff, 1);
                    hud_texture.Upload(screen.renderer, line);
                }
                if (hud_texture.texture)
                {
                    const SDL_Rect place {0, 0, hud_texture.width, hud_texture.height};
                    SDL_RenderCopy(screen.renderer, hud_texture.texture, nullptr, &place);
                }
            }
            if (keyboard_shown && keyboard_texture.texture)
                SDL_RenderCopy(screen.renderer, keyboard_texture.texture, nullptr, &keyboard_place);
            SDL_RenderPresent(screen.renderer);
            drawn = true;
        }
        else if (launching && now >= next_launch_frame)
        {
            if (cover_download.valid() && cover_download.wait_for(0s) == std::future_status::ready)
                cover = cover_download.get();
            std::string text;
            {
                std::lock_guard lock(status_mutex);
                text = status;
            }
            DrawLaunch(launch, screen.fonts, cover, game.title, text, lunanx::LaunchPulseIndex(now - began));
            if (launch_texture.Upload(screen.renderer, launch))
            {
                SDL_RenderClear(screen.renderer);
                SDL_RenderCopy(screen.renderer, launch_texture.texture, nullptr, nullptr);
                SDL_RenderPresent(screen.renderer);
            }
            next_launch_frame = now + 100ms;
            drawn = true;
        }
        if (!drawn) SDL_Delay(2);
    }

    // Back to the library: the mouse freed and its pointer hidden, then a
    // last black screen while the session closes.
    session.ReleaseKeyboardMouse();
    if (relative_mode) SDL_SetRelativeMouseMode(SDL_FALSE);
    if (cursor_shown) SDL_ShowCursor(SDL_DISABLE);
    SDL_SetCursor(SDL_GetDefaultCursor());
    if (game_cursor) SDL_FreeCursor(game_cursor);
    SDL_SetRenderDrawColor(screen.renderer, 0, 0, 0, 255);
    SDL_RenderClear(screen.renderer);
    SDL_RenderPresent(screen.renderer);
    session.Stop(true);
    if (video) SDL_DestroyTexture(video);
    if (controller) SDL_GameControllerClose(controller);
    if (cover_download.valid()) cover_download.wait();
    lunanx::LogRuntimeEvent("knulli", "stream_metrics", metrics_text());
    if (const auto error = session.Error(); !error.empty()) throw std::runtime_error(error);
}
} // namespace lunaone::knulli
