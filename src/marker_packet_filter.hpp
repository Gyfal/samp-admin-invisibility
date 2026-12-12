#pragma once

#include <cstdint>
#include <optional>

class NetworkBitStream;

namespace invis
{
class VisibilityPolicy;

enum class MarkerFilterResult : std::uint8_t
{
    Unchanged,
    Replaced,
    Malformed
};

/// Returns a replacement only for a visible hidden marker. A broadcast has
/// no viewer, so it has no self exemption. The input stream is borrowed.
/// Malformed and unchanged packets leave the replacement empty.
MarkerFilterResult replaceHiddenMarkers(
    NetworkBitStream& source,
    std::optional<std::uint16_t> viewerId,
    const VisibilityPolicy& policy,
    NetworkBitStream& replacement);
}
