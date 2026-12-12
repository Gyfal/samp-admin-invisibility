#include "label_visibility.hpp"
#include "marker_packet_filter.hpp"
#include "stream_pairs.hpp"
#include "visibility_policy.hpp"

#include <Server/Components/Objects/objects.hpp>
#include <Server/Components/Pawn/pawn.hpp>
#include <Server/Components/TextLabels/textlabels.hpp>
#include <bitstream.hpp>
#include <sdk.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace
{
constexpr UID kAdminInvisibilityComponentUid = UID(0x5AE7E5CF8D3B4A21ULL);
static_assert(PLAYER_POOL_SIZE == invis::VisibilityPolicy::kPlayerCapacity);
constexpr int kMaxPlayerId = PLAYER_POOL_SIZE - 1;

constexpr int kRpcPlayerStreamIn = 32;
constexpr int kRpcPlayerShowTextLabel = 36;
constexpr int kRpcCreateObject = 44;
constexpr int kRpcDestroyObject = 47;
constexpr int kRpcSetPlayerChatBubble = 59;
constexpr int kRpcAttachObjectToPlayer = 75;
constexpr int kRpcShowPlayerNameTag = 80;
constexpr int kRpcPlayerChatMessage = 101;
constexpr int kRpcSetPlayerAttachedObject = 113;

constexpr int kPacketPlayerAimSync = 203;
constexpr int kPacketPlayerBulletSync = 206;
constexpr int kPacketPlayerFootSync = 207;
constexpr int kPacketPlayerMarkersSync = 208;

bool toPlayerId(int value, std::uint16_t& playerId)
{
    if (value < 0 || value > kMaxPlayerId)
    {
        return false;
    }

    playerId = static_cast<std::uint16_t>(value);
    return true;
}

bool readRpcId(NetworkBitStream& source, std::uint16_t& id)
{
    NetworkBitStream reader(source.GetData(), source.GetNumberOfBytesUsed(), false);
    reader.SetWriteOffset(source.GetNumberOfBitsUsed());
    reader.resetReadPointer();
    return reader.readUINT16(id);
}

bool readPacketPlayerId(NetworkBitStream& source, int expectedPacketId, std::uint16_t& playerId)
{
    NetworkBitStream reader(source.GetData(), source.GetNumberOfBytesUsed(), false);
    reader.SetWriteOffset(source.GetNumberOfBitsUsed());
    reader.resetReadPointer();

    std::uint8_t packetId {};
    return reader.readUINT8(packetId) && packetId == expectedPacketId
        && reader.readUINT16(playerId) && playerId <= kMaxPlayerId;
}

bool readNameTagReveal(NetworkBitStream& source, std::uint16_t& playerId, bool& reveal)
{
    NetworkBitStream reader(source.GetData(), source.GetNumberOfBytesUsed(), false);
    reader.SetWriteOffset(source.GetNumberOfBitsUsed());
    reader.resetReadPointer();

    std::uint8_t show {};
    if (!reader.readUINT16(playerId) || !reader.readUINT8(show))
    {
        return false;
    }

    reveal = show != 0;
    return playerId <= kMaxPlayerId;
}

bool readPlayerAttachedObjectCreate(NetworkBitStream& source, std::uint16_t& playerId, bool& create)
{
    NetworkBitStream reader(source.GetData(), source.GetNumberOfBytesUsed(), false);
    reader.SetWriteOffset(source.GetNumberOfBitsUsed());
    reader.resetReadPointer();

    std::uint32_t index {};
    return reader.readUINT16(playerId) && playerId <= kMaxPlayerId
        && reader.readUINT32(index) && reader.readBIT(create);
}

bool readWorldObjectAttachment(NetworkBitStream& source, std::uint16_t& playerId)
{
    NetworkBitStream reader(source.GetData(), source.GetNumberOfBytesUsed(), false);
    reader.SetWriteOffset(source.GetNumberOfBitsUsed());
    reader.resetReadPointer();

    std::uint16_t objectId {};
    return reader.readUINT16(objectId) && reader.readUINT16(playerId)
        && playerId <= kMaxPlayerId;
}
}

class AdminInvisibilityComponent final
    : public IComponent
    , public NetworkOutEventHandler
    , public PlayerConnectEventHandler
    , public PlayerChangeEventHandler
    , public PawnEventHandler
{
public:
    PROVIDE_UID(kAdminInvisibilityComponentUid)

    StringView componentName() const override
    {
        return "admin_invisibility";
    }

    SemanticVersion componentVersion() const override
    {
        return SemanticVersion(0, 1, 3, 0);
    }

    void onLoad(ICore* core) override
    {
        if (!core)
        {
            return;
        }

        if (core->getNetworkBitStreamVersion() != NetworkBitStream::Version)
        {
            core->logLn(
                LogLevel::Error,
                "[admin_invisibility] disabled: NetworkBitStream version mismatch (expected %d, got %d).",
                NetworkBitStream::Version,
                core->getNetworkBitStreamVersion());
            return;
        }

        core_ = core;
        compatible_ = true;
        activeInstance_ = this;

        IPlayerPool& players = core_->getPlayers();
        players.getPlayerConnectDispatcher().addEventHandler(this, EventPriority_Highest);
        players.getPlayerChangeDispatcher().addEventHandler(this, EventPriority_Highest);
    }

    void onInit(IComponentList* components) override
    {
        if (!compatible_ || !core_ || !components)
        {
            return;
        }

        labels_ = components->queryComponent<ITextLabelsComponent>();
        pawnComponent_ = components->queryComponent<IPawnComponent>();
        if (pawnComponent_)
        {
            pawnComponent_->getEventDispatcher().addEventHandler(this);
        }

        for (INetwork* network : core_->getNetworks())
        {
            network->getOutEventDispatcher().addEventHandler(this, EventPriority_Highest);
            networks_.push_back(network);
        }
    }

    void onFree(IComponent* component) override
    {
        if (component == labels_)
        {
            labels_ = nullptr;
        }

        if (pawnComponent_ && component == pawnComponent_)
        {
            pawnComponent_->getEventDispatcher().removeEventHandler(this);
            pawnComponent_ = nullptr;
        }

        if (!component || component->componentType() != ComponentType::Network)
        {
            return;
        }

        INetwork* network = static_cast<INetworkComponent*>(component)->getNetwork();
        const auto iterator = std::find(networks_.begin(), networks_.end(), network);
        if (iterator != networks_.end())
        {
            network->getOutEventDispatcher().removeEventHandler(this);
            networks_.erase(iterator);
        }
    }

    void free() override
    {
        if (activeInstance_ == this)
        {
            activeInstance_ = nullptr;
        }
        delete this;
    }

    void reset() override
    {
        // GMX has already sent PlayerClose and resets every stream set next.
        policy_ = invis::VisibilityPolicy {};
        malformedPacketLogged_.fill(false);
        malformedRpcLogged_.fill(false);
    }

    ~AdminInvisibilityComponent()
    {
        if (!core_)
        {
            return;
        }

        // Network components may already be gone. Never emit RPCs on teardown.
        IPlayerPool& players = core_->getPlayers();
        players.getPlayerConnectDispatcher().removeEventHandler(this);
        players.getPlayerChangeDispatcher().removeEventHandler(this);

        if (pawnComponent_)
        {
            pawnComponent_->getEventDispatcher().removeEventHandler(this);
        }

        for (INetwork* network : networks_)
        {
            network->getOutEventDispatcher().removeEventHandler(this);
        }
    }

    void onPlayerConnect(IPlayer& player) override
    {
        std::uint16_t playerId {};
        if (toPlayerId(player.getID(), playerId))
        {
            sessions_.invalidate(playerId);
            policy_.clearPlayer(playerId);
        }
    }

    void onPlayerDisconnect(IPlayer& player, PeerDisconnectReason) override
    {
        std::uint16_t playerId {};
        if (toPlayerId(player.getID(), playerId))
        {
            sessions_.invalidate(playerId);
            policy_.clearPlayer(playerId);
        }
    }

    void onPlayerStateChange(IPlayer& player, PlayerState newState, PlayerState) override
    {
        std::uint16_t playerId {};
        if (toPlayerId(player.getID(), playerId) && policy_.isHidden(playerId)
            && (newState == PlayerState_Driver || newState == PlayerState_Passenger))
        {
            setEnabled(playerId, false);
        }
    }

    bool onSendPacket(IPlayer* viewer, int id, NetworkBitStream& source) override
    {
        if (!policy_.hasHiddenPlayers())
        {
            return true;
        }

        std::uint16_t viewerId {};
        if (viewer && !toPlayerId(viewer->getID(), viewerId))
        {
            return true;
        }

        if (id == kPacketPlayerMarkersSync)
        {
            NetworkBitStream replacement;
            const invis::MarkerFilterResult result =
                invis::replaceHiddenMarkers(source, viewer ? std::optional { viewerId } : std::nullopt,
                    policy_, replacement);
            if (result == invis::MarkerFilterResult::Replaced)
            {
                // A broadcast has no recipient or exclusion list we can replay.
                if (!viewer)
                {
                    return false;
                }

                // Keep the sanitized packet terminal. Redispatching it would allow a
                // lower-priority handler to restore hidden marker coordinates.
                viewer->sendPacket(
                    Span<uint8_t>(replacement.GetData(), replacement.GetNumberOfBitsUsed()),
                    OrderingChannel_SyncPacket,
                    false);
                return false;
            }

            return result == invis::MarkerFilterResult::Malformed
                ? rejectMalformedPacket(id)
                : true;
        }

        if (id != kPacketPlayerFootSync && id != kPacketPlayerAimSync
            && id != kPacketPlayerBulletSync)
        {
            return true;
        }

        std::uint16_t targetId {};
        if (!readPacketPlayerId(source, id, targetId))
        {
            return rejectMalformedPacket(id);
        }

        return !shouldBlockViewer(viewer, viewerId, targetId);
    }

    bool onSendRPC(IPlayer* viewer, int id, NetworkBitStream& source) override
    {
        if (!policy_.hasHiddenPlayers())
        {
            return true;
        }

        std::uint16_t viewerId {};
        if (viewer && !toPlayerId(viewer->getID(), viewerId))
        {
            return true;
        }

        std::uint16_t targetId {};
        switch (id)
        {
        case kRpcPlayerStreamIn:
        case kRpcSetPlayerChatBubble:
        case kRpcPlayerChatMessage:
            if (!readRpcId(source, targetId) || targetId > kMaxPlayerId)
            {
                return rejectMalformedRpc(id);
            }
            return !shouldBlockViewer(viewer, viewerId, targetId);

        case kRpcShowPlayerNameTag:
        {
            bool reveal {};
            if (!readNameTagReveal(source, targetId, reveal))
            {
                return rejectMalformedRpc(id);
            }
            return !reveal || !shouldBlockViewer(viewer, viewerId, targetId);
        }

        case kRpcSetPlayerAttachedObject:
        {
            bool create {};
            if (!readPlayerAttachedObjectCreate(source, targetId, create))
            {
                return rejectMalformedRpc(id);
            }
            return !create || !shouldBlockViewer(viewer, viewerId, targetId);
        }

        case kRpcCreateObject:
            return allowObjectCreation(viewer, viewerId, source);

        case kRpcAttachObjectToPlayer:
            if (!readWorldObjectAttachment(source, targetId))
            {
                return rejectMalformedRpc(id);
            }
            return !shouldBlockViewer(viewer, viewerId, targetId);

        case kRpcPlayerShowTextLabel:
            if (!invis::readPlayerLabelAttachment(source, targetId))
            {
                return rejectMalformedRpc(id);
            }
            return targetId == INVALID_PLAYER_ID || !shouldBlockViewer(viewer, viewerId, targetId);

        default:
            return true;
        }
    }

    void onAmxLoad(IPawnScript& script) override
    {
        script.Register("Invis_SetEnabled", &invisSetEnabled);
        script.Register("Invis_IsEnabled", &invisIsEnabled);
    }

    void onAmxUnload(IPawnScript&) override
    {
    }

private:
    static cell AMX_NATIVE_CALL invisSetEnabled(AMX*, cell const* params)
    {
        std::uint16_t playerId {};
        if (!readNativePlayerId(params, 2, playerId) || !activeInstance_)
        {
            return 0;
        }

        // A stream callback may invoke the same native synchronously.
        auto& component = *activeInstance_;
        const bool enabled = params[2] != 0;
        if (component.toggling_[playerId])
        {
            return component.isEnabled(playerId) == enabled ? 1 : 0;
        }

        component.toggling_[playerId] = true;
        const bool success = component.setEnabled(playerId, enabled);
        component.toggling_[playerId] = false;
        return success ? 1 : 0;
    }

    static cell AMX_NATIVE_CALL invisIsEnabled(AMX*, cell const* params)
    {
        std::uint16_t playerId {};
        if (!readNativePlayerId(params, 1, playerId) || !activeInstance_)
        {
            return 0;
        }

        return activeInstance_->isEnabled(playerId) ? 1 : 0;
    }

    static bool readNativePlayerId(cell const* params, int argumentCount, std::uint16_t& playerId)
    {
        if (!params
            || params[0] != static_cast<cell>(argumentCount * sizeof(cell)))
        {
            return false;
        }

        return toPlayerId(params[1], playerId);
    }

    bool shouldBlockViewer(IPlayer* viewer, std::uint16_t viewerId, std::uint16_t targetId) const
    {
        return viewer
            ? policy_.blocksViewerFromTarget(viewerId, targetId)
            : policy_.isHidden(targetId);
    }

    bool allowObjectCreation(IPlayer* viewer, std::uint16_t viewerId, NetworkBitStream& source)
    {
        auto* objects = viewer ? queryExtension<IPlayerObjectData>(*viewer) : nullptr;
        if (!objects)
        {
            return true;
        }

        std::uint16_t objectId {};
        if (!readRpcId(source, objectId))
        {
            return rejectMalformedRpc(kRpcCreateObject);
        }

        auto* object = objects->get(objectId);
        if (!object)
        {
            return true;
        }

        const auto& attachment = object->getAttachmentData();
        std::uint16_t targetId {};
        if (attachment.type != ObjectAttachmentData::Type::Player
            || !toPlayerId(attachment.ID, targetId)
            || !policy_.blocksViewerFromTarget(viewerId, targetId))
        {
            return true;
        }

        // open.mp creates a player object before attaching it. Remove any
        // earlier unattached copy as well as suppressing the new creation.
        NetworkBitStream remove;
        remove.writeUINT16(objectId);
        viewer->sendRPC(kRpcDestroyObject, Span<uint8_t>(remove.GetData(), remove.GetNumberOfBitsUsed()),
            OrderingChannel_SyncRPC);
        return false;
    }

    bool rejectMalformedPacket(int id)
    {
        logMalformedOnce("packet", id, malformedPacketLogged_);
        return false;
    }

    bool rejectMalformedRpc(int id)
    {
        logMalformedOnce("RPC", id, malformedRpcLogged_);
        return false;
    }

    void logMalformedOnce(
        char const* messageType,
        int id,
        std::array<bool, 256>& loggedIds)
    {
        if (!core_ || id < 0 || static_cast<std::size_t>(id) >= loggedIds.size())
        {
            return;
        }

        const std::size_t index = static_cast<std::size_t>(id);
        if (!loggedIds[index])
        {
            loggedIds[index] = true;
            core_->logLn(
                LogLevel::Error,
                "[admin_invisibility] blocked malformed outgoing %s %d while invisibility is active.",
                messageType,
                id);
        }
    }

    bool isEnabled(std::uint16_t playerId) const
    {
        return core_ && core_->getPlayers().get(playerId) != nullptr && policy_.isHidden(playerId);
    }

    bool setEnabled(std::uint16_t playerId, bool enabled)
    {
        if (!core_)
        {
            return false;
        }

        IPlayer* target = core_->getPlayers().get(playerId);
        if (!target || target->isBot())
        {
            return false;
        }

        if (policy_.isHidden(playerId) == enabled)
        {
            return true;
        }

        if (enabled && target->getState() != PlayerState_OnFoot)
        {
            return false;
        }

        if (!policy_.setHidden(playerId, enabled))
        {
            return false;
        }

        const auto session = sessions_.capture(playerId);
        invis::recreateStreamPairs(core_->getPlayers(), *target, sessions_);
        if (!sessions_.resolve(core_->getPlayers(), session) || policy_.isHidden(playerId) != enabled)
        {
            return false;
        }

        if (labels_)
        {
            invis::refreshAttachedLabels(core_->getPlayers(), *labels_, sessions_, playerId, enabled);
        }
        return sessions_.resolve(core_->getPlayers(), session) && policy_.isHidden(playerId) == enabled;
    }

    ICore* core_ {};
    IPawnComponent* pawnComponent_ {};
    ITextLabelsComponent* labels_ {};
    invis::PlayerSessions sessions_;
    std::array<bool, invis::VisibilityPolicy::kPlayerCapacity> toggling_ {};
    std::vector<INetwork*> networks_;
    invis::VisibilityPolicy policy_;
    std::array<bool, 256> malformedPacketLogged_ {};
    std::array<bool, 256> malformedRpcLogged_ {};
    bool compatible_ {};

    static AdminInvisibilityComponent* activeInstance_;
};

AdminInvisibilityComponent* AdminInvisibilityComponent::activeInstance_ = nullptr;

COMPONENT_ENTRY_POINT()
{
    return new AdminInvisibilityComponent();
}
