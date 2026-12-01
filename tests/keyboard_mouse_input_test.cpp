// SPDX-License-Identifier: GPL-3.0-only
// Keyboard and mouse messages in the layout of the Luna web client
// (proto.dcv.input.ClientMessage), and the server's pointer mode.
#include "input/luna_input_encoder.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{
using Bytes = std::vector<std::uint8_t>;

struct Field
{
    std::uint64_t varint = 0;
    Bytes bytes;
    std::uint64_t fixed64 = 0;
};

std::uint64_t ReadVarint(const Bytes& data, std::size_t& pos)
{
    std::uint64_t value = 0;
    for (int shift = 0; pos < data.size(); shift += 7)
    {
        const auto byte = data[pos++];
        value |= static_cast<std::uint64_t>(byte & 0x7f) << shift;
        if (!(byte & 0x80)) return value;
    }
    assert(false && "truncated varint");
    return 0;
}

// Top-level fields of a message, by number; each number appears once here.
std::map<std::uint32_t, Field> Parse(const Bytes& data)
{
    std::map<std::uint32_t, Field> fields;
    std::size_t pos = 0;
    while (pos < data.size())
    {
        const auto key = ReadVarint(data, pos);
        Field field;
        switch (key & 7)
        {
        case 0: field.varint = ReadVarint(data, pos); break;
        case 1:
            for (int i = 0; i < 8; ++i) field.fixed64 |= static_cast<std::uint64_t>(data[pos + i]) << (8 * i);
            pos += 8;
            break;
        case 2:
        {
            const auto size = ReadVarint(data, pos);
            field.bytes.assign(data.begin() + static_cast<long>(pos), data.begin() + static_cast<long>(pos + size));
            pos += size;
            break;
        }
        default: assert(false && "unexpected wire type");
        }
        const auto number = static_cast<std::uint32_t>(key >> 3);
        assert(!fields.count(number));
        fields[number] = std::move(field);
    }
    return fields;
}

// The single event of a ClientMessage, checked to sit in field `expected`.
std::map<std::uint32_t, Field> Event(const Bytes& message, std::uint32_t expected)
{
    const auto outer = Parse(message);
    assert(outer.size() == 1 && outer.count(expected));
    return Parse(outer.at(expected).bytes);
}

double AsDouble(std::uint64_t bits)
{
    double value = 0;
    std::memcpy(&value, &bits, sizeof value);
    return value;
}

Bytes ServerMessage(const Bytes& protobuf)
{
    Bytes message(16, 0);
    const auto size = static_cast<std::uint32_t>(protobuf.size());
    for (int i = 0; i < 4; ++i) message[8 + i] = static_cast<std::uint8_t>(size >> (8 * i));
    message.insert(message.end(), protobuf.begin(), protobuf.end());
    // Cursor images follow the protobuf in real messages.
    message.insert(message.end(), {0xff, 0x91, 0x46, 0xff});
    return message;
}
} // namespace

int main()
{
    using namespace lunanx::input;

    // Keys: the browser's KeyboardEvent.key, the location, and the keyboard timing.
    auto key = Event(LunaInputEncoder::EncodeKey("a", KeyLocation::Standard, true), 100);
    assert(std::string(key.at(1).bytes.begin(), key.at(1).bytes.end()) == "a");
    assert(!key.count(2) && !key.count(3));
    auto timing = Parse(key.at(8).bytes);
    assert(timing.at(1).varint > 0 && timing.at(8).varint == timing.at(1).varint);
    assert(timing.at(3).varint == 2 && !timing.count(4));

    key = Event(LunaInputEncoder::EncodeKey("Shift", KeyLocation::Left, false), 101);
    assert(std::string(key.at(1).bytes.begin(), key.at(1).bytes.end()) == "Shift");
    assert(key.at(2).varint == 1);
    timing = Parse(key.at(8).bytes);
    assert(timing.at(3).varint == 2 && timing.at(4).varint == 1);

    key = Event(LunaInputEncoder::EncodeKey("Enter", KeyLocation::Numpad, true), 100);
    assert(key.at(2).varint == 3);

    // Buttons: 1 left, 2 middle, 3 right.
    auto button = Event(LunaInputEncoder::EncodeMouseButton(kMouseRight, true), 50);
    assert(button.at(1).varint == 3 && Parse(button.at(8).bytes).at(3).varint == 1);
    button = Event(LunaInputEncoder::EncodeMouseButton(kMouseLeft, false), 51);
    assert(button.at(1).varint == 1 && Parse(button.at(8).bytes).at(4).varint == 1);

    // Motion: signed relative pixels, position in percent of the picture.
    auto motion = Event(LunaInputEncoder::EncodeMouseMotion(-5, 7, 50.0, 25.5), 35);
    assert(static_cast<std::int32_t>(static_cast<std::int64_t>(motion.at(3).varint)) == -5);
    assert(motion.at(4).varint == 7);
    assert(AsDouble(motion.at(5).fixed64) == 50.0 && AsDouble(motion.at(6).fixed64) == 25.5);
    assert(Parse(motion.at(8).bytes).at(4).varint == 2);
    motion = Event(LunaInputEncoder::EncodeMouseMotion(0, 0, 150.0, -3.0), 35);
    assert(AsDouble(motion.at(5).fixed64) == 100.0 && !motion.count(6));

    // Wheel: one notch down on the vertical axis; the horizontal axis is 0.
    auto wheel = Event(LunaInputEncoder::EncodeMouseWheel(1, kWheelNotch), 60);
    assert(wheel.at(1).varint == 1 && wheel.at(2).varint == 120);
    wheel = Event(LunaInputEncoder::EncodeMouseWheel(0, -kWheelNotch), 60);
    assert(!wheel.count(1) && static_cast<std::int32_t>(static_cast<std::int64_t>(wheel.at(2).varint)) == -120);

    assert(LunaInputEncoder::EncodePointerModeAck() == Bytes({0xa2, 0x02, 0x00}));

    // Pointer mode from the server: a marker (field 2) then field 35 { 1: relative, 10: ack }.
    PointerMode mode;
    assert(ParsePointerMode(ServerMessage({0x10, 0x07, 0x9a, 0x02, 0x04, 0x08, 0x01, 0x50, 0x01}).data(), 29, mode));
    assert(mode.relative && mode.request_ack);
    assert(ParsePointerMode(ServerMessage({0x9a, 0x02, 0x00}).data(), 23, mode));
    assert(!mode.relative && !mode.request_ack);
    // Cursor images (field 40) and rumble (field 60) carry no pointer mode.
    assert(!ParsePointerMode(ServerMessage({0xc2, 0x02, 0x02, 0x08, 0x05}).data(), 25, mode));
    assert(!ParsePointerMode(ServerMessage({0xe2, 0x03, 0x00}).data(), 23, mode));
    assert(!ParsePointerMode(nullptr, 0, mode));
    assert(!ParsePointerMode(ServerMessage({0x9a, 0x02, 0x7f}).data(), 23, mode));
    return 0;
}
