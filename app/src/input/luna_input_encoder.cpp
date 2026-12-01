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

std::vector<std::uint8_t> LunaInputEncoder::EncodeGamepad(const GamepadState& state)
{
    const std::uint64_t now = WallClockMilliseconds();
    ProtoWriter timing;
    timing.Varint(1, now).Varint(3, 4).Varint(8, now);

    ProtoWriter pad;
    pad.Varint(2, ++sequence_)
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
