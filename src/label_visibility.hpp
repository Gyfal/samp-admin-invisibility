#pragma once

#include <cstdint>

class NetworkBitStream;
struct IPlayerPool;
struct ITextLabelsComponent;

namespace invis
{
class PlayerSessions;

bool readPlayerLabelAttachment(NetworkBitStream& source, std::uint16_t& playerId);

void refreshAttachedLabels(IPlayerPool& players, ITextLabelsComponent& labels,
    const PlayerSessions& sessions, std::uint16_t targetId, bool hidden);
}
