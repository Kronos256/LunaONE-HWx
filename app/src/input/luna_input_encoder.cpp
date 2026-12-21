// LunaNX-Origin: KazaR-RooT | urn:uuid:57e9877e-564c-4275-ae2a-a70f276bfbed | unit=fec918ce70e83a8d46cc
// Project origin: https://github.com/kazar-root/LunaNX (third-party notices remain applicable).
#include "core/source_origin.hpp"
LUNANX_SOURCE_ORIGIN(ufec918ce70e83a8d46cc, "fec918ce70e83a8d46cc")

#include "luna_input_encoder.hpp"

#include "luna_proto.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace lunanx::input
{
namespace
{

constexpr std::uint32_t kGamepadStateField = 104;
constexpr std::uint32_t kInputReadyField = 36;
constexpr std::uint32_t kKeyDownField = 100, kKeyUpField = 101;
constexpr std::uint32_t kButtonPressField = 50, kButtonReleaseField = 51;
constexpr std::uint32_t kPointerMotionField = 35, kPointerAxisField = 60;
constexpr std::uint32_t kPointerModeAckField = 36;
constexpr std::uint32_t kServerPointerModeField = 35;
constexpr std::uint32_t kServerPointerCursorsField = 40, kServerForgetCursorsField = 41, kServerForgetAllCursorsField = 42;
constexpr std::uint32_t kCursorImageRequestField = 40;
constexpr std::uint64_t kCursorArgb = 1;
// Larger pointer images are refused (Windows allows 256 × 256).
constexpr int kMaxCursorSide = 256;
constexpr std::size_t kServerHeaderSize = 16;

// Hardware classes and event types of the timing message (TempoInputLatency).
constexpr std::uint64_t kClassPointer = 1, kClassKeyboard = 2;
constexpr std::uint64_t kPress = 0, kRelease = 1, kMotion = 2;

ProtoWriter Timing(std::uint64_t hardware_class, std::uint64_t event_type)
{
    const std::uint64_t now = WallClockMilliseconds();
    ProtoWriter timing;
    timing.Varint(1, now).Varint(3, hardware_class).Varint(4, event_type).Varint(8, now);
    return timing;
}

std::vector<std::uint8_t> Wrap(std::uint32_t field, const ProtoWriter& event)
{
    ProtoWriter message;
    message.Message(field, event);
    return message.data();
}

bool ReadKey(const std::uint8_t* data, std::size_t end, std::size_t& pos, std::uint64_t& value)
{
    value = 0;
    for (int shift = 0; pos < end && shift < 64; shift += 7)
    {
        const auto byte = data[pos++];
        value |= static_cast<std::uint64_t>(byte & 0x7f) << shift;
        if (!(byte & 0x80))
            return true;
    }
    return false;
}

// Skips a field of the given wire type; false when it runs past `end`.
bool Skip(const std::uint8_t* data, std::size_t end, std::size_t& pos, std::uint64_t wire_type)
{
    std::uint64_t value = 0;
    switch (wire_type)
    {
    case 0: return ReadKey(data, end, pos, value);
    case 1: pos += 8; return pos <= end;
    case 2:
        if (!ReadKey(data, end, pos, value) || value > end - pos) return false;
        pos += static_cast<std::size_t>(value);
        return true;
    case 5: pos += 4; return pos <= end;
    default: return false;
    }
}

// XInput [-32768, 32767] → échelle Luna [0, 65534], 32767 au repos.
std::uint64_t AxisToLuna(int value)
{
    return static_cast<std::uint64_t>(std::clamp(value + 32767, 0, 65534));
}

std::uint64_t TriggerToLuna(std::uint8_t value)
{
    return static_cast<std::uint64_t>(value) * 65534u / 255u;
}

} // namespace

std::int16_t AxisToXInput(float value)
{
    const float clamped = std::clamp(value, -1.0f, 1.0f);
    return static_cast<std::int16_t>(std::lround(clamped * 32767.0f));
}

std::uint64_t WallClockMilliseconds()
{
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}

std::vector<std::uint8_t> LunaInputEncoder::EncodeGamepad(const GamepadState& state, std::size_t slot)
{
    const std::uint64_t now = WallClockMilliseconds();
    ProtoWriter timing;
    timing.Varint(1, now).Varint(3, 4).Varint(8, now);

    ProtoWriter pad;
    if (slot != 0) pad.Varint(1, slot);
    pad.Varint(2, ++sequences_.at(slot))
        .Varint(3, state.buttons)
        .Varint(4, TriggerToLuna(state.left_trigger))
        .Varint(5, TriggerToLuna(state.right_trigger))
        .Varint(6, AxisToLuna(state.left_x))
        .Varint(7, AxisToLuna(state.left_y))
        .Varint(8, AxisToLuna(state.right_x))
        .Varint(9, AxisToLuna(state.right_y))
        .Message(12, timing);

    ProtoWriter message;
    message.Message(kGamepadStateField, pad);
    return message.data();
}

// DCV GamePadConnectionEvent (field 105): device id, status (0 attached,
// 1 detached), with the default X360 device type.
std::vector<std::uint8_t> LunaInputEncoder::EncodeGamepadConnection(std::size_t slot, bool connected)
{
    ProtoWriter event;
    if (slot != 0) event.Varint(1, slot);
    if (!connected) event.Varint(2, 1);
    return Wrap(105, event);
}

std::vector<std::uint8_t> LunaInputEncoder::EncodeKey(const std::string& key, KeyLocation location, bool down)
{
    ProtoWriter event;
    event.String(1, key).Varint(2, static_cast<std::uint64_t>(location))
        .Message(8, Timing(kClassKeyboard, down ? kPress : kRelease));
    return Wrap(down ? kKeyDownField : kKeyUpField, event);
}

std::vector<std::uint8_t> LunaInputEncoder::EncodeMouseButton(int button, bool down)
{
    ProtoWriter event;
    event.Varint(1, static_cast<std::uint64_t>(std::max(button, 0)))
        .Message(8, Timing(kClassPointer, down ? kPress : kRelease));
    return Wrap(down ? kButtonPressField : kButtonReleaseField, event);
}

std::vector<std::uint8_t> LunaInputEncoder::EncodeMouseMotion(int dx, int dy, double x_percent, double y_percent)
{
    ProtoWriter event;
    event.Int32(3, dx).Int32(4, dy)
        .Double(5, std::clamp(x_percent, 0.0, 100.0)).Double(6, std::clamp(y_percent, 0.0, 100.0))
        .Message(8, Timing(kClassPointer, kMotion));
    return Wrap(kPointerMotionField, event);
}

std::vector<std::uint8_t> LunaInputEncoder::EncodeMouseWheel(int axis, int value)
{
    ProtoWriter event;
    event.Varint(1, static_cast<std::uint64_t>(axis == 0 ? 0 : 1)).Int32(2, value)
        .Message(8, Timing(kClassPointer, kMotion));
    return Wrap(kPointerAxisField, event);
}

std::vector<std::uint8_t> LunaInputEncoder::EncodePointerModeAck()
{
    return Wrap(kPointerModeAckField, ProtoWriter());
}

std::vector<std::uint8_t> LunaInputEncoder::EncodeCursorImageRequest(std::uint64_t id)
{
    // ids is a packed repeated uint64: one varint here.
    std::vector<std::uint8_t> packed;
    for (std::uint64_t value = id;; value >>= 7)
    {
        if (value < 0x80)
        {
            packed.push_back(static_cast<std::uint8_t>(value));
            break;
        }
        packed.push_back(static_cast<std::uint8_t>((value & 0x7f) | 0x80));
    }
    ProtoWriter request;
    request.Bytes(1, packed.data(), packed.size()).Varint(10, kCursorArgb);
    return Wrap(kCursorImageRequestField, request);
}

namespace
{
std::uint32_t LittleEndian32(const std::uint8_t* data)
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

// Reads the varint fields of one message between pos and end; calls `value`
// for each, `message` for each length-delimited field.
template <typename Value, typename Inner>
bool ReadFields(const std::uint8_t* data, std::size_t end, std::size_t pos, Value value, Inner message)
{
    while (pos < end)
    {
        std::uint64_t key = 0;
        if (!ReadKey(data, end, pos, key))
            return false;
        const auto field = static_cast<std::uint32_t>(key >> 3);
        if ((key & 7) == 0)
        {
            std::uint64_t number = 0;
            if (!ReadKey(data, end, pos, number))
                return false;
            value(field, number);
        }
        else if ((key & 7) == 2)
        {
            std::uint64_t length = 0;
            if (!ReadKey(data, end, pos, length) || length > end - pos)
                return false;
            if (!message(field, pos, pos + static_cast<std::size_t>(length)))
                return false;
            pos += static_cast<std::size_t>(length);
        }
        else if (!Skip(data, end, pos, key & 7))
            return false;
    }
    return true;
}
} // namespace

bool ParsePointerCursors(const std::uint8_t* data, std::size_t size, PointerCursors& out)
{
    if (!data || size <= kServerHeaderSize)
        return false;
    const std::uint32_t length = LittleEndian32(data + 8);
    const std::uint32_t trailing = LittleEndian32(data + 12);
    if (length > size - kServerHeaderSize)
        return false;
    const std::size_t end = kServerHeaderSize + length;
    out = PointerCursors {};
    bool found = false;
    std::optional<CursorImage> image;
    const auto ignore = [](std::uint32_t, std::uint64_t) {};
    const bool read = ReadFields(data, end, kServerHeaderSize, ignore, [&](std::uint32_t field, std::size_t from, std::size_t to) {
        if (field == kServerForgetAllCursorsField)
        {
            found = true;
            out.forget_all = true;
            return true;
        }
        if (field == kServerForgetCursorsField)
        {
            found = true;
            return ReadFields(data, to, from, [&](std::uint32_t inner, std::uint64_t id) {
                if (inner == 1) out.forget.push_back(id);
            }, [&](std::uint32_t inner, std::size_t at, std::size_t stop) {
                // Packed ids.
                while (inner == 1 && at < stop)
                {
                    std::uint64_t id = 0;
                    if (!ReadKey(data, stop, at, id)) return false;
                    out.forget.push_back(id);
                }
                return true;
            });
        }
        if (field != kServerPointerCursorsField)
            return true;
        found = true;
        return ReadFields(data, to, from, [&](std::uint32_t inner, std::uint64_t value) {
            if (inner == 1) out.current_id = value;
        }, [&](std::uint32_t inner, std::size_t at, std::size_t stop) {
            // Only the first image counts, as in the web client.
            if (inner != 10 || image) return true;
            CursorImage cursor;
            std::uint64_t format = kCursorArgb;
            if (!ReadFields(data, stop, at, [&](std::uint32_t key, std::uint64_t value) {
                    const int number = static_cast<int>(std::min<std::uint64_t>(value, 1u << 20));
                    if (key == 1) cursor.id = value;
                    else if (key == 10) cursor.width = number;
                    else if (key == 11) cursor.height = number;
                    else if (key == 20) cursor.hotspot_x = number;
                    else if (key == 21) cursor.hotspot_y = number;
                    else if (key == 30) format = value;
                }, [](std::uint32_t, std::size_t, std::size_t) { return true; }))
                return false;
            if (format == kCursorArgb) image = std::move(cursor);
            return true;
        });
    });
    if (!read || !found)
        return false;
    // The pixels, after the message padded to 8 bytes.
    if (image && trailing > 0 && image->width > 0 && image->height > 0 && image->width <= kMaxCursorSide &&
        image->height <= kMaxCursorSide)
    {
        const std::size_t offset = end + (8 - length % 8) % 8;
        const std::size_t bytes = static_cast<std::size_t>(image->width) * image->height * 4;
        if (trailing >= bytes && offset <= size && size - offset >= bytes)
        {
            image->rgba.resize(bytes);
            for (std::size_t i = 0; i < bytes; i += 4)
            {
                // A R G B → R G B A.
                image->rgba[i] = data[offset + i + 1];
                image->rgba[i + 1] = data[offset + i + 2];
                image->rgba[i + 2] = data[offset + i + 3];
                image->rgba[i + 3] = data[offset + i];
                if (data[offset + i]) image->transparent = false;
            }
            image->hotspot_x = std::clamp(image->hotspot_x, 0, image->width - 1);
            image->hotspot_y = std::clamp(image->hotspot_y, 0, image->height - 1);
            if (!image->id) image->id = out.current_id;
            if (!out.current_id) out.current_id = image->id;
            out.image = std::move(image);
        }
    }
    return true;
}

bool ParsePointerMode(const std::uint8_t* data, std::size_t size, PointerMode& out)
{
    if (!data || size <= kServerHeaderSize)
        return false;
    const std::uint32_t length = static_cast<std::uint32_t>(data[8]) | (static_cast<std::uint32_t>(data[9]) << 8) |
                                 (static_cast<std::uint32_t>(data[10]) << 16) |
                                 (static_cast<std::uint32_t>(data[11]) << 24);
    const std::size_t end = kServerHeaderSize + std::min<std::size_t>(length, size - kServerHeaderSize);
    std::size_t pos = kServerHeaderSize;
    while (pos < end)
    {
        std::uint64_t key = 0;
        if (!ReadKey(data, end, pos, key))
            return false;
        if ((key >> 3) != kServerPointerModeField || (key & 7) != 2)
        {
            if (!Skip(data, end, pos, key & 7))
                return false;
            continue;
        }
        std::uint64_t inner_size = 0;
        if (!ReadKey(data, end, pos, inner_size) || inner_size > end - pos)
            return false;
        const std::size_t inner_end = pos + static_cast<std::size_t>(inner_size);
        out = PointerMode {};
        while (pos < inner_end)
        {
            std::uint64_t field = 0, value = 0;
            if (!ReadKey(data, inner_end, pos, field))
                return false;
            if ((field & 7) != 0)
            {
                if (!Skip(data, inner_end, pos, field & 7))
                    return false;
                continue;
            }
            if (!ReadKey(data, inner_end, pos, value))
                return false;
            if ((field >> 3) == 1) out.relative = value != 0;
            else if ((field >> 3) == 10) out.request_ack = value != 0;
        }
        return true;
    }
    return false;
}

std::vector<std::uint8_t> LunaInputEncoder::EncodeInputReady()
{
    ProtoWriter message;
    message.Message(kInputReadyField, ProtoWriter());
    return message.data();
}

const std::string& LunaInputEncoder::InputChannelLabel()
{
    static const std::string label = "inputChannel";
    return label;
}

const std::string& LunaInputEncoder::ClientMessageChannelLabel()
{
    static const std::string label = "clientMessageChannel";
    return label;
}

const std::vector<std::string>& LunaInputEncoder::RequestedChannels()
{
    // « display » est confirmé par la capture ; les trois autres noms restent à confirmer.
    static const std::vector<std::string> channels = {"display", "input", "audio", "control"};
    return channels;
}

} // namespace lunanx::input
