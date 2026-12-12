#include "visibility_policy.hpp"

namespace invis
{
bool VisibilityPolicy::setHidden(std::uint16_t playerId, bool enabled)
{
    if (!isValidPlayerId(playerId))
    {
        return false;
    }

    if (hiddenPlayers_[playerId] != enabled)
    {
        hiddenPlayers_[playerId] = enabled;
        if (enabled)
        {
            ++hiddenPlayerCount_;
        }
        else
        {
            --hiddenPlayerCount_;
        }
    }
    return true;
}

bool VisibilityPolicy::isHidden(std::uint16_t playerId) const
{
    return isValidPlayerId(playerId) && hiddenPlayers_[playerId];
}

bool VisibilityPolicy::hasHiddenPlayers() const
{
    return hiddenPlayerCount_ != 0;
}

bool VisibilityPolicy::blocksViewerFromTarget(
    std::uint16_t viewerId, std::uint16_t targetId) const
{
    if (!isValidPlayerId(viewerId) || !isValidPlayerId(targetId))
    {
        return false;
    }

    // A hidden target remains invisible to every other viewer, including a
    // second administrator who is also invisible.
    return viewerId != targetId && hiddenPlayers_[targetId];
}

void VisibilityPolicy::clearPlayer(std::uint16_t playerId)
{
    setHidden(playerId, false);
}

bool VisibilityPolicy::isValidPlayerId(std::uint16_t playerId)
{
    return playerId < kPlayerCapacity;
}
}
