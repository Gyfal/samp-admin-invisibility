#include "marker_packet_filter.hpp"

#include "visibility_policy.hpp"

#include <bitstream.hpp>

#include <cstdint>

namespace
{
constexpr std::uint8_t kPlayerMarkersSyncPacketId = 208;
constexpr auto kMaxMarkerEntries = invis::VisibilityPolicy::kPlayerCapacity - 1;
}

namespace invis
{
MarkerFilterResult replaceHiddenMarkers(
    NetworkBitStream& source,
    std::optional<std::uint16_t> viewerId,
    const VisibilityPolicy& policy,
    NetworkBitStream& replacement)
{
    NetworkBitStream reader(source.GetData(), source.GetNumberOfBytesUsed(), false);
    reader.SetWriteOffset(source.GetNumberOfBitsUsed());
    reader.resetReadPointer();

    replacement.reset();
    const auto malformed = [&replacement]()
    {
        replacement.reset();
        return MarkerFilterResult::Malformed;
    };

    std::uint8_t packetId {};
    std::uint32_t count {};
    if (!reader.readUINT8(packetId) || packetId != kPlayerMarkersSyncPacketId
        || !reader.readUINT32(count) || count > kMaxMarkerEntries)
    {
        return malformed();
    }

    replacement.writeUINT8(kPlayerMarkersSyncPacketId);
    replacement.writeUINT32(count);

    bool changed = false;
    for (std::uint32_t index = 0; index < count; ++index)
    {
        std::uint16_t playerId {};
        bool visible {};
        std::int16_t x {};
        std::int16_t y {};
        std::int16_t z {};
        if (!reader.readUINT16(playerId) || playerId >= VisibilityPolicy::kPlayerCapacity
            || !reader.readBIT(visible))
        {
            return malformed();
        }

        if (visible
            && (!reader.readINT16(x) || !reader.readINT16(y) || !reader.readINT16(z)))
        {
            return malformed();
        }

        const bool blocked = viewerId
            ? policy.blocksViewerFromTarget(*viewerId, playerId)
            : policy.isHidden(playerId);
        const bool outputVisible = visible && !blocked;
        changed = changed || outputVisible != visible;

        replacement.writeUINT16(playerId);
        replacement.writeBIT(outputVisible);
        if (outputVisible)
        {
            replacement.writeINT16(x);
            replacement.writeINT16(y);
            replacement.writeINT16(z);
        }
    }

    if (reader.GetNumberOfUnreadBits() != 0)
    {
        return malformed();
    }

    if (!changed)
    {
        replacement.reset();
        return MarkerFilterResult::Unchanged;
    }

    return MarkerFilterResult::Replaced;
}
}
