// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

#include "device_settings.h"

enum class NotificationTone : uint8_t {
    IncomingMessage,
    MessageQueued,
    DirectMessageDelivered,
};

struct ToneNote {
    uint16_t frequencyHz;
    uint16_t durationMs;
};

struct ToneSequence {
    const ToneNote *notes;
    uint8_t noteCount;
};

static constexpr ToneNote kIncomingMessageNotes[] = {
    {784, 50},
    {1047, 55},
    {1319, 90},
};

static constexpr ToneNote kMessageQueuedNotes[] = {
    {1047, 45},
};

static constexpr ToneNote kDirectMessageDeliveredNotes[] = {
    {1319, 45},
    {1760, 65},
};

static constexpr ToneNote kPulseIncomingMessageNotes[] = {
    {988, 45},
    {1319, 70},
};

static constexpr ToneNote kPulseMessageQueuedNotes[] = {
    {880, 35},
};

static constexpr ToneNote kPulseDirectMessageDeliveredNotes[] = {
    {1175, 35},
    {1568, 55},
};

static constexpr ToneNote kChimeIncomingMessageNotes[] = {
    {659, 45},
    {988, 45},
    {1319, 70},
};

static constexpr ToneNote kChimeMessageQueuedNotes[] = {
    {1319, 40},
};

static constexpr ToneNote kChimeDirectMessageDeliveredNotes[] = {
    {1047, 35},
    {1319, 35},
    {1568, 55},
};

inline const ToneSequence &notificationTone(NotificationTone event, RingTone selectedTone)
{
    static constexpr ToneSequence incoming = {kIncomingMessageNotes,
                                              static_cast<uint8_t>(sizeof(kIncomingMessageNotes) / sizeof(kIncomingMessageNotes[0]))};
    static constexpr ToneSequence queued = {kMessageQueuedNotes,
                                            static_cast<uint8_t>(sizeof(kMessageQueuedNotes) / sizeof(kMessageQueuedNotes[0]))};
    static constexpr ToneSequence delivered = {
        kDirectMessageDeliveredNotes,
        static_cast<uint8_t>(sizeof(kDirectMessageDeliveredNotes) / sizeof(kDirectMessageDeliveredNotes[0]))};
    static constexpr ToneSequence pulseIncoming = {
        kPulseIncomingMessageNotes,
        static_cast<uint8_t>(sizeof(kPulseIncomingMessageNotes) / sizeof(kPulseIncomingMessageNotes[0]))};
    static constexpr ToneSequence pulseQueued = {
        kPulseMessageQueuedNotes,
        static_cast<uint8_t>(sizeof(kPulseMessageQueuedNotes) / sizeof(kPulseMessageQueuedNotes[0]))};
    static constexpr ToneSequence pulseDelivered = {
        kPulseDirectMessageDeliveredNotes,
        static_cast<uint8_t>(sizeof(kPulseDirectMessageDeliveredNotes) / sizeof(kPulseDirectMessageDeliveredNotes[0]))};
    static constexpr ToneSequence chimeIncoming = {
        kChimeIncomingMessageNotes,
        static_cast<uint8_t>(sizeof(kChimeIncomingMessageNotes) / sizeof(kChimeIncomingMessageNotes[0]))};
    static constexpr ToneSequence chimeQueued = {
        kChimeMessageQueuedNotes,
        static_cast<uint8_t>(sizeof(kChimeMessageQueuedNotes) / sizeof(kChimeMessageQueuedNotes[0]))};
    static constexpr ToneSequence chimeDelivered = {
        kChimeDirectMessageDeliveredNotes,
        static_cast<uint8_t>(sizeof(kChimeDirectMessageDeliveredNotes) / sizeof(kChimeDirectMessageDeliveredNotes[0]))};

    if (selectedTone == RingTone::Pulse) {
        switch (event) {
        case NotificationTone::IncomingMessage:
            return pulseIncoming;
        case NotificationTone::MessageQueued:
            return pulseQueued;
        case NotificationTone::DirectMessageDelivered:
            return pulseDelivered;
        }
    }
    if (selectedTone == RingTone::Chime) {
        switch (event) {
        case NotificationTone::IncomingMessage:
            return chimeIncoming;
        case NotificationTone::MessageQueued:
            return chimeQueued;
        case NotificationTone::DirectMessageDelivered:
            return chimeDelivered;
        }
    }
    switch (event) {
    case NotificationTone::IncomingMessage:
        return incoming;
    case NotificationTone::MessageQueued:
        return queued;
    case NotificationTone::DirectMessageDelivered:
        return delivered;
    }
    return incoming;
}

inline const ToneSequence &notificationTone(NotificationTone event)
{
    return notificationTone(event, RingTone::Retro);
}

inline constexpr bool isMatchingDirectMessageAck(uint32_t expectedRequestId, uint32_t expectedPeer, uint32_t ourNode,
                                                 uint32_t packetFrom, uint32_t packetTo, uint32_t requestId, bool successful)
{
    return successful && expectedRequestId != 0 && requestId == expectedRequestId && packetFrom == expectedPeer && packetTo == ourNode;
}
