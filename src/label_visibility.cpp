#include "label_visibility.hpp"
#include "stream_pairs.hpp"

#include <Server/Components/TextLabels/textlabels.hpp>
#include <packet.hpp>
#include <NetCode/textlabel.hpp>

#include <vector>

namespace
{
template <typename Labels>
std::vector<int> attachedIds(Labels& labels, int targetId)
{
    std::vector<int> ids;
    for (auto* label : labels)
    {
        if (label->getAttachmentData().playerID == targetId)
        {
            ids.push_back(label->getID());
        }
    }
    return ids;
}

// Only change the client's view. open.mp owns membership of each label's
// stream set, even when a previous PlayerShowTextLabel was suppressed.
void sendLabel(IPlayer& viewer, ITextLabelBase& label, bool personal, bool hidden)
{
    if (hidden)
    {
        NetCode::RPC::PlayerHideTextLabel hide;
        hide.PlayerTextLabel = personal;
        hide.TextLabelID = label.getID();
        PacketHelper::send(hide, viewer);
        return;
    }

    const auto& attachment = label.getAttachmentData();
    NetCode::RPC::PlayerShowTextLabel show;
    show.PlayerTextLabel = personal;
    show.TextLabelID = label.getID();
    show.Col = label.getColour();
    show.Position = label.getPosition();
    show.DrawDistance = label.getDrawDistance();
    show.LOS = label.getTestLOS();
    show.PlayerAttachID = attachment.playerID;
    show.VehicleAttachID = attachment.vehicleID;
    show.Text = label.getText();
    PacketHelper::send(show, viewer);
}
}

namespace invis
{
bool readPlayerLabelAttachment(NetworkBitStream& source, std::uint16_t& playerId)
{
    NetworkBitStream reader(source.GetData(), source.GetNumberOfBytesUsed(), false);
    reader.SetWriteOffset(source.GetNumberOfBitsUsed());
    reader.resetReadPointer();

    std::uint16_t labelId {};
    std::uint32_t colour {};
    Vector3 position {};
    float drawDistance {};
    std::uint8_t lineOfSight {};
    std::uint16_t vehicleId {};

    return reader.readUINT16(labelId) && reader.readUINT32(colour)
        && reader.readVEC3(position) && reader.readFLOAT(drawDistance)
        && reader.readUINT8(lineOfSight) && reader.readUINT16(playerId)
        && (playerId == INVALID_PLAYER_ID || playerId < VisibilityPolicy::kPlayerCapacity)
        && reader.readUINT16(vehicleId);
}

void refreshAttachedLabels(IPlayerPool& players, ITextLabelsComponent& labels,
    const PlayerSessions& sessions, std::uint16_t targetId, bool hidden)
{
    const auto owner = sessions.capture(targetId);
    const auto global = attachedIds(labels, targetId);
    std::vector<PlayerSessions::Ref> viewers;
    for (auto* player : players.players())
    {
        if (player->getID() != targetId)
        {
            viewers.push_back(sessions.capture(player->getID()));
        }
    }

    // Player-specific labels can exist outside the target's current stream.
    // Outgoing RPC callbacks may change either pool while we send.
    for (const auto ref : viewers)
    {
        for (const int id : global)
        {
            auto* viewer = sessions.resolve(players, ref);
            auto* label = labels.get(id);
            if (viewer && sessions.resolve(players, owner) && label
                && label->getAttachmentData().playerID == targetId
                && label->isStreamedInForPlayer(*viewer))
            {
                sendLabel(*viewer, *label, false, hidden);
            }
        }

        auto* viewer = sessions.resolve(players, ref);
        auto* personal = viewer ? queryExtension<IPlayerTextLabelData>(*viewer) : nullptr;
        if (!personal)
        {
            continue;
        }

        for (const int id : attachedIds(*personal, targetId))
        {
            viewer = sessions.resolve(players, ref);
            personal = viewer ? queryExtension<IPlayerTextLabelData>(*viewer) : nullptr;
            auto* label = personal ? personal->get(id) : nullptr;
            if (label && sessions.resolve(players, owner) && label->getAttachmentData().playerID == targetId)
            {
                sendLabel(*viewer, *label, true, hidden);
            }
        }
    }
}
}
