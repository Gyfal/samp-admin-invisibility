#pragma once

#include "visibility_policy.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace invis
{
// The player pool can construct a new player at the same address and ID.
class PlayerSessions
{
public:
    struct Ref
    {
        int id;
        std::uint32_t generation;
    };

    void invalidate(std::uint16_t id)
    {
        if (id < generations_.size())
        {
            ++generations_[id];
        }
    }

    Ref capture(int id) const
    {
        const auto index = static_cast<std::size_t>(id);
        return { id, index < generations_.size() ? generations_[index] : 0 };
    }

    template <typename Pool>
    auto resolve(Pool& pool, Ref ref) const -> decltype(pool.get(ref.id))
    {
        const auto index = static_cast<std::size_t>(ref.id);
        return index < generations_.size() && generations_[index] == ref.generation
            ? pool.get(ref.id) : nullptr;
    }

private:
    std::array<std::uint32_t, VisibilityPolicy::kPlayerCapacity> generations_ {};
};

template <typename Pool, typename Player>
void recreateStreamPairs(Pool& players, Player& target, const PlayerSessions& sessions)
{
    const auto owner = sessions.capture(target.getID());
    const auto& streamedFor = target.streamedForPlayers();
    std::vector<PlayerSessions::Ref> viewers;
    viewers.reserve(streamedFor.size());
    for (auto* viewer : streamedFor)
    {
        // open.mp inserts the self entry without incrementing numStreamed_.
        if (viewer && viewer != &target)
        {
            viewers.push_back(sessions.capture(viewer->getID()));
        }
    }

    for (const auto ref : viewers)
    {
        auto* current = sessions.resolve(players, owner);
        if (!current)
        {
            return;
        }

        auto* viewer = sessions.resolve(players, ref);
        if (!viewer || !current->isStreamedInForPlayer(*viewer))
        {
            continue;
        }

        current->streamOutForPlayer(*viewer);

        // Both stream callbacks can disconnect a player or recycle a pool slot.
        current = sessions.resolve(players, owner);
        viewer = sessions.resolve(players, ref);
        if (current && viewer)
        {
            current->streamInForPlayer(*viewer);
        }
    }
}
}
