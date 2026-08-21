#pragma once

#include <stdint.h>

#include "message_store.h"

constexpr uint32_t kMeshBroadcastNode = 0xffffffffUL;

inline uint32_t meshDestinationForTarget(uint32_t target)
{
    return target == MessageStore::kPrimaryTarget ? kMeshBroadcastNode : target;
}

inline bool targetWantsAcknowledgement(uint32_t target)
{
    return target != MessageStore::kPrimaryTarget;
}

inline uint32_t messageTargetForIncoming(uint32_t packetTo, uint32_t packetFrom)
{
    return packetTo == kMeshBroadcastNode ? MessageStore::kPrimaryTarget : packetFrom;
}
