#include "label_visibility.hpp"
#include "marker_packet_filter.hpp"
#include "visibility_policy.hpp"

#include <packet.hpp>
#include <NetCode/textlabel.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
void check(bool ok, int line)
{
    if (!ok)
    {
        std::cerr << "Network check failed on line " << line << '\n';
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(condition) check((condition), __LINE__)

void checkLabels()
{
    for (int id : { INVALID_PLAYER_ID, 0, 999, 1000 })
    {
        for (int vehicle : { INVALID_VEHICLE_ID, 7 })
        {
            NetCode::RPC::PlayerShowTextLabel label {};
            label.Position = Vector3(1.f);
            label.DrawDistance = 20.f;
            label.PlayerAttachID = id;
            label.VehicleAttachID = vehicle;
            label.Text = "sample";
            NetworkBitStream source;
            label.write(source);
            std::uint16_t parsed {};
            REQUIRE(invis::readPlayerLabelAttachment(source, parsed) == (id != 1000));
            REQUIRE(parsed == id);
            REQUIRE(source.GetReadOffset() == 0);
            source.SetWriteOffset(24 * 8);
            REQUIRE(!invis::readPlayerLabelAttachment(source, parsed));
        }
    }
}

void writeMarkers(NetworkBitStream& stream, int count, bool hide)
{
    stream.writeUINT8(208);
    stream.writeUINT32(count);
    for (int id = 0; id < count; ++id)
    {
        stream.writeUINT16(id);
        const bool visible = id % 3 != 0 && !(hide && id == 7);
        stream.writeBIT(visible);
        if (visible)
        {
            stream.writeINT16(-id);
            stream.writeINT16(id * 5);
            stream.writeINT16(-32768);
        }
    }
}

void checkMarkers()
{
    invis::VisibilityPolicy policy;
    policy.setHidden(7, true);
    NetworkBitStream result;
    using Result = invis::MarkerFilterResult;
    for (int count : { 0, 7, 8, 9, 999 })
    {
        NetworkBitStream source;
        NetworkBitStream expected;
        writeMarkers(source, count, false);
        writeMarkers(expected, count, true);
        source.SetReadOffset(8);
        const auto bits = source.GetNumberOfBitsUsed();
        const std::vector<std::uint8_t> original(source.GetData(), source.GetData() + source.GetNumberOfBytesUsed());

        for (auto viewer : { std::optional<std::uint16_t>(999), std::optional<std::uint16_t>() })
        {
            const auto outcome = invis::replaceHiddenMarkers(source, viewer, policy, result);
            REQUIRE(outcome == (count > 7 ? Result::Replaced : Result::Unchanged));
            if (count > 7)
            {
                REQUIRE(result.GetNumberOfBitsUsed() == expected.GetNumberOfBitsUsed());
                REQUIRE(std::equal(expected.GetData(), expected.GetData() + expected.GetNumberOfBytesUsed(), result.GetData()));
            }
        }

        REQUIRE(invis::replaceHiddenMarkers(source, 7, policy, result) == Result::Unchanged);
        REQUIRE(result.GetNumberOfBitsUsed() == 0);
        REQUIRE(source.GetReadOffset() == 8);
        REQUIRE(source.GetNumberOfBitsUsed() == bits);
        REQUIRE(std::equal(original.begin(), original.end(), source.GetData()));

        source.SetWriteOffset(bits - 1);
        REQUIRE(invis::replaceHiddenMarkers(source, 999, policy, result) == Result::Malformed);
        REQUIRE(result.GetNumberOfBitsUsed() == 0);
        source.SetWriteOffset(bits);
        source.writeBIT(true);
        REQUIRE(invis::replaceHiddenMarkers(source, std::nullopt, policy, result) == Result::Malformed);
    }
}
}

int main()
{
    checkLabels();
    checkMarkers();
}
