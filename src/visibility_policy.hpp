#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace invis
{
class VisibilityPolicy
{
public:
    static constexpr std::size_t kPlayerCapacity = 1000;

    bool setHidden(std::uint16_t playerId, bool enabled);
    bool isHidden(std::uint16_t playerId) const;
    bool hasHiddenPlayers() const;
    bool blocksViewerFromTarget(std::uint16_t viewerId, std::uint16_t targetId) const;
    void clearPlayer(std::uint16_t playerId);

private:
    static bool isValidPlayerId(std::uint16_t playerId);

    std::array<bool, kPlayerCapacity> hiddenPlayers_{};
    std::size_t hiddenPlayerCount_ {};
};
}
