// SPDX-License-Identifier: GPL-3.0-only
#include "player.hpp"

#include "system.hpp"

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
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace lunaone::knulli
{
namespace
{
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

// A decoded picture in YUV 4:2:0, as SDL's IYUV textures take it.
struct Picture
{
    int width = 0, height = 0;
    std::vector<std::uint8_t> y, u, v;
};

int EnvironmentNumber(const char* name, int fallback)
{
    const char* value = std::getenv(name);
    return value && *value ? std::atoi(value) : fallback;
}

// H.264 in software on the handheld's four cores. By default the deblocking
// filter is skipped, its cost being high on these cores, and pictures are
// decoded on frame threads. Settings › Advanced settings › Video optimization
// keeps the filter (no block artifacts, which build up until the next
// keyframe without it) and turns on the low latency mode (slice threads only,
// each picture out as soon as it is decoded). LUNAONE_DEBLOCK and
// LUNAONE_LOW_DELAY, when set, take precedence over the settings.
class Decoder
{
  public:
    Decoder(int fps, bool deblocking, bool low_delay) : queue_limit_(lunanx::video::MaximumBurstAccessUnits(fps))
    {
        deblocking = EnvironmentNumber("LUNAONE_DEBLOCK", deblocking) != 0;
        low_delay = EnvironmentNumber("LUNAONE_LOW_DELAY", low_delay) != 0;
        lunanx::LogRuntimeEvent("knulli", "decoder", std::string("deblocking=") + (deblocking ? "1" : "0") +
                                                         " low_delay=" + (low_delay ? "1" : "0"));
        context_ = avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_H264));
        if (context_)
        {
            context_->thread_count = std::clamp(EnvironmentNumber("LUNAONE_DECODE_THREADS", 3), 1, 8);
            if (low_delay)
            {
                context_->thread_type = FF_THREAD_SLICE;
                context_->flags |= AV_CODEC_FLAG_LOW_DELAY;
            }
            else
            {
                context_->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
            }
            context_->flags2 |= AV_CODEC_FLAG2_FAST;
            if (!deblocking) context_->skip_loop_filter = AVDISCARD_ALL;
        }
        if (!context_ || !frame_ || !packet_ || avcodec_open2(context_, nullptr, nullptr) < 0)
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

  private:
    struct Unit
    {
        std::vector<std::uint8_t> bytes;
        Clock::time_point arrival;
        std::uint64_t generation;
        bool reset;
    };

    void ResetQueue()
    {
        queue_.clear();
        queued_bytes_ = 0;
        ++generation_;
        needs_idr_ = true;
    }

    void Run()
    {
        for (;;)
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_) return;
            auto unit = std::move(queue_.front());
            queue_.pop_front();
            queued_bytes_ -= unit.bytes.size();
            lock.unlock();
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

    bool DecodeUnit(const Unit& unit)
    {
        av_packet_unref(packet_);
        if (av_new_packet(packet_, static_cast<int>(unit.bytes.size())) < 0) return false;
        std::memcpy(packet_->data, unit.bytes.data(), unit.bytes.size());
        if (avcodec_send_packet(context_, packet_) < 0) return false;
        while (avcodec_receive_frame(context_, frame_) >= 0)
        {
            const int width = frame_->width, height = frame_->height;
            if (width < 2 || height < 2 || width > 4096 || height > 2304) return false;
            auto picture = std::make_shared<Picture>();
            picture->width = width;
            picture->height = height;
            const int chroma_width = (width + 1) / 2, chroma_height = (height + 1) / 2;
            picture->y.resize(static_cast<std::size_t>(width) * height);
            picture->u.resize(static_cast<std::size_t>(chroma_width) * chroma_height);
            picture->v.resize(picture->u.size());
            const auto format = static_cast<AVPixelFormat>(frame_->format);
            if (format == AV_PIX_FMT_YUV420P || format == AV_PIX_FMT_YUVJ420P)
            {
                for (int row = 0; row < height; ++row)
                    std::memcpy(picture->y.data() + static_cast<std::size_t>(row) * width,
                                frame_->data[0] + static_cast<std::ptrdiff_t>(row) * frame_->linesize[0], width);
                for (int row = 0; row < chroma_height; ++row)
                {
                    std::memcpy(picture->u.data() + static_cast<std::size_t>(row) * chroma_width,
                                frame_->data[1] + static_cast<std::ptrdiff_t>(row) * frame_->linesize[1], chroma_width);
                    std::memcpy(picture->v.data() + static_cast<std::size_t>(row) * chroma_width,
                                frame_->data[2] + static_cast<std::ptrdiff_t>(row) * frame_->linesize[2], chroma_width);
                }
            }
            else
            {
                scale_ = sws_getCachedContext(scale_, width, height, format, width, height, AV_PIX_FMT_YUV420P,
                                              SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
                if (!scale_) return false;
                std::uint8_t* planes[] = {picture->y.data(), picture->u.data(), picture->v.data()};
                const int strides[] = {width, chroma_width, chroma_width};
                sws_scale(scale_, frame_->data, frame_->linesize, 0, height, planes, strides);
            }
            ++decoded_;
            std::lock_guard lock(mutex_);
            if (unit.generation == generation_) latest_ = std::move(picture);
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
    }

    AVCodecContext* context_ {};
    AVFrame* frame_ = av_frame_alloc();
    AVPacket* packet_ = av_packet_alloc();
    SwsContext* scale_ {};
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Unit> queue_;
    const std::size_t queue_limit_;
    std::size_t queued_bytes_ = 0;
    std::uint64_t generation_ = 0;
    bool needs_idr_ = true, stopping_ = false;
    std::shared_ptr<Picture> latest_;
    std::atomic<std::uint64_t> decoded_ {0};
    std::thread worker_;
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
        holding_ = false;
        fired_ = false;
    }
    if (menu_pressed) return true;
    if (holding_ && !fired_ && now - held_since_ >= 1s)
    {
        fired_ = true;
        return true;
    }
    return false;
}

void LeaveButtons::Reset()
{
    holding_ = menu_was_down_ = fired_ = false;
}

void Play(Screen& screen, const lunanx::luna::LunaClient& client, const lunanx::luna::Game& game)
{
    const auto settings = lunanx::LoadPlaybackPreferences();
    const auto resolved = lunanx::ResolvedPlaybackPreferences(settings);
    Decoder decoder(resolved.fps, settings.deblocking, settings.low_delay);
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
    int video_width = 0, video_height = 0;
    SDL_GameController* controller = OpenController();
    lunanx::PerformanceOverlay overlay(settings.diagnostics);
    LeaveButtons leave;
    std::uint64_t shown = 0;
    bool launching = true, leaving = false, cancel_was_down = true;
    auto began = Clock::now(), next_launch_frame = Clock::now(), next_hud = Clock::now();
    std::string hud;
    session.Start();

    while (!leaving && !session.Finished())
    {
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_QUIT) leaving = true;
            else if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE) leaving = true;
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
        const auto state = controller ? lunaone::desktop::ReadControllerState(controller) : lunanx::input::GamepadState {};
        if (leave.Update(controller, state) || lunanx::input::ExitStreamChord(state)) leaving = true;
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
        // The on-screen keyboard (L1 + L2 + R1 + R2): drawn again when it changes.
        if (const auto revision = session.KeyboardRevision(); revision != keyboard_revision)
        {
            keyboard_revision = revision;
            const auto keyboard = session.Keyboard();
            keyboard_shown = false;
            if (keyboard)
            {
                const auto layout = lunanx::ui::LayoutGameKeyboard(keyboard->rows, static_cast<float>(width),
                                                                   static_cast<float>(height));
                keyboard_place = {static_cast<int>(layout.left), static_cast<int>(layout.top),
                                  static_cast<int>(std::ceil(layout.width)), static_cast<int>(std::ceil(layout.height))};
                if (keyboard_place.w > 0 && keyboard_place.h > 0)
                {
                    Canvas panel(keyboard_place.w, keyboard_place.h);
                    panel.Clear(lunanx::ui::keyboard_paint::kPanel | 0xff000000u);
                    KeyboardCanvas paint(panel, screen.fonts, static_cast<float>(keyboard_place.x),
                                         static_cast<float>(keyboard_place.y));
                    lunanx::ui::PaintGameKeyboard(paint, *keyboard, static_cast<float>(width), static_cast<float>(height));
                    keyboard_shown = keyboard_texture.Upload(screen.renderer, panel);
                    if (keyboard_shown) SDL_SetTextureAlphaMod(keyboard_texture.texture, 235);
                }
            }
        }

        bool drawn = false;
        if (auto picture = decoder.Take())
        {
            if (!video || video_width != picture->width || video_height != picture->height)
            {
                if (video) SDL_DestroyTexture(video);
                video = SDL_CreateTexture(screen.renderer, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING,
                                          picture->width, picture->height);
                video_width = picture->width;
                video_height = picture->height;
                if (!video) throw std::runtime_error(std::string("SDL: ") + SDL_GetError());
            }
            SDL_UpdateYUVTexture(video, nullptr, picture->y.data(), picture->width, picture->u.data(),
                                 (picture->width + 1) / 2, picture->v.data(), (picture->width + 1) / 2);
            launching = false;
            SDL_SetRenderDrawColor(screen.renderer, 0, 0, 0, 255);
            SDL_RenderClear(screen.renderer);
            // The picture as large as the screen allows, in its own shape.
            const double scale = std::min(static_cast<double>(width) / video_width, static_cast<double>(height) / video_height);
            const int shown_w = static_cast<int>(video_width * scale), shown_h = static_cast<int>(video_height * scale);
            const SDL_Rect target {(width - shown_w) / 2, (height - shown_h) / 2, shown_w, shown_h};
            SDL_RenderCopy(screen.renderer, video, nullptr, &target);
            ++shown;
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

    // Back to the library: a last black screen while the session closes.
    SDL_SetRenderDrawColor(screen.renderer, 0, 0, 0, 255);
    SDL_RenderClear(screen.renderer);
    SDL_RenderPresent(screen.renderer);
    session.Stop(true);
    if (video) SDL_DestroyTexture(video);
    if (controller) SDL_GameControllerClose(controller);
    if (cover_download.valid()) cover_download.wait();
    const auto counters = session.Stats();
    lunanx::LogRuntimeEvent("knulli", "stream_metrics",
                            "shown=" + std::to_string(shown) + " decoded=" + std::to_string(decoder.Decoded()) +
                                " video_units=" + std::to_string(counters.video_units) +
                                " audio_packets=" + std::to_string(counters.audio_packets) +
                                " gamepad_changes=" + std::to_string(counters.gamepad_changes));
    if (const auto error = session.Error(); !error.empty()) throw std::runtime_error(error);
}
} // namespace lunaone::knulli
