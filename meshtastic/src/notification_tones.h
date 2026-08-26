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

// Original mobile-style alert patterns. They are deliberately new patterns,
// not copies of any handset's signature ringtone.
static constexpr ToneNote kRetroIncomingNotes[] = {
    {659, 170}, {784, 170}, {988, 170}, {784, 170}, {659, 170},
    {784, 170}, {988, 170}, {1319, 170}, {988, 170}, {784, 170}, {659, 200},
};
static constexpr ToneNote kRetroQueuedNotes[] = {{784, 120}, {988, 120}, {1319, 180}};
static constexpr ToneNote kRetroDeliveredNotes[] = {{988, 110}, {1319, 110}, {1568, 170}};

static constexpr ToneNote kPulseIncomingNotes[] = {
    {988, 180}, {1319, 180}, {988, 180}, {1319, 180}, {988, 180},
    {1319, 180}, {988, 180}, {1319, 180}, {988, 180}, {1319, 180},
};
static constexpr ToneNote kPulseQueuedNotes[] = {{880, 110}, {1175, 110}, {880, 140}};
static constexpr ToneNote kPulseDeliveredNotes[] = {{1175, 110}, {1568, 110}, {1175, 140}};

static constexpr ToneNote kChimeIncomingNotes[] = {
    {659, 195}, {784, 195}, {988, 195}, {1319, 195}, {988, 195},
    {784, 195}, {659, 195}, {988, 195}, {1319, 195}, {1568, 195},
};
static constexpr ToneNote kChimeQueuedNotes[] = {{1047, 110}, {1319, 110}, {1568, 160}};
static constexpr ToneNote kChimeDeliveredNotes[] = {{1319, 100}, {1568, 100}, {1976, 180}};

static constexpr ToneNote kOrbitIncomingNotes[] = {
    {523, 190}, {659, 190}, {784, 190}, {1047, 190}, {1319, 190},
    {1047, 190}, {784, 190}, {659, 190}, {784, 190}, {1047, 190},
};
static constexpr ToneNote kOrbitQueuedNotes[] = {{659, 100}, {1047, 120}, {1319, 170}};
static constexpr ToneNote kOrbitDeliveredNotes[] = {{1047, 100}, {1319, 100}, {1760, 180}};

static constexpr ToneNote kCascadeIncomingNotes[] = {
    {1568, 185}, {1319, 185}, {1047, 185}, {784, 185}, {659, 185},
    {784, 185}, {988, 185}, {784, 185}, {659, 185}, {523, 185},
};
static constexpr ToneNote kCascadeQueuedNotes[] = {{1319, 100}, {1047, 120}, {784, 170}};
static constexpr ToneNote kCascadeDeliveredNotes[] = {{1760, 100}, {1319, 100}, {1047, 180}};

inline uint16_t toneDurationMs(const ToneSequence &sequence)
{
    uint16_t duration = 0;
    for (uint8_t index = 0; index < sequence.noteCount; ++index) {
        duration = static_cast<uint16_t>(duration + sequence.notes[index].durationMs);
    }
    return duration;
}

inline const ToneSequence &notificationTone(NotificationTone event, RingTone selectedTone)
{
    static constexpr ToneSequence retro[] = {
        {kRetroIncomingNotes, static_cast<uint8_t>(sizeof(kRetroIncomingNotes) / sizeof(kRetroIncomingNotes[0]))},
        {kRetroQueuedNotes, static_cast<uint8_t>(sizeof(kRetroQueuedNotes) / sizeof(kRetroQueuedNotes[0]))},
        {kRetroDeliveredNotes, static_cast<uint8_t>(sizeof(kRetroDeliveredNotes) / sizeof(kRetroDeliveredNotes[0]))},
    };
    static constexpr ToneSequence pulse[] = {
        {kPulseIncomingNotes, static_cast<uint8_t>(sizeof(kPulseIncomingNotes) / sizeof(kPulseIncomingNotes[0]))},
        {kPulseQueuedNotes, static_cast<uint8_t>(sizeof(kPulseQueuedNotes) / sizeof(kPulseQueuedNotes[0]))},
        {kPulseDeliveredNotes, static_cast<uint8_t>(sizeof(kPulseDeliveredNotes) / sizeof(kPulseDeliveredNotes[0]))},
    };
    static constexpr ToneSequence chime[] = {
        {kChimeIncomingNotes, static_cast<uint8_t>(sizeof(kChimeIncomingNotes) / sizeof(kChimeIncomingNotes[0]))},
        {kChimeQueuedNotes, static_cast<uint8_t>(sizeof(kChimeQueuedNotes) / sizeof(kChimeQueuedNotes[0]))},
        {kChimeDeliveredNotes, static_cast<uint8_t>(sizeof(kChimeDeliveredNotes) / sizeof(kChimeDeliveredNotes[0]))},
    };
    static constexpr ToneSequence orbit[] = {
        {kOrbitIncomingNotes, static_cast<uint8_t>(sizeof(kOrbitIncomingNotes) / sizeof(kOrbitIncomingNotes[0]))},
        {kOrbitQueuedNotes, static_cast<uint8_t>(sizeof(kOrbitQueuedNotes) / sizeof(kOrbitQueuedNotes[0]))},
        {kOrbitDeliveredNotes, static_cast<uint8_t>(sizeof(kOrbitDeliveredNotes) / sizeof(kOrbitDeliveredNotes[0]))},
    };
    static constexpr ToneSequence cascade[] = {
        {kCascadeIncomingNotes, static_cast<uint8_t>(sizeof(kCascadeIncomingNotes) / sizeof(kCascadeIncomingNotes[0]))},
        {kCascadeQueuedNotes, static_cast<uint8_t>(sizeof(kCascadeQueuedNotes) / sizeof(kCascadeQueuedNotes[0]))},
        {kCascadeDeliveredNotes, static_cast<uint8_t>(sizeof(kCascadeDeliveredNotes) / sizeof(kCascadeDeliveredNotes[0]))},
    };

    const uint8_t eventIndex = static_cast<uint8_t>(event);
    switch (selectedTone) {
    case RingTone::Pulse:
        return pulse[eventIndex];
    case RingTone::Chime:
        return chime[eventIndex];
    case RingTone::Orbit:
        return orbit[eventIndex];
    case RingTone::Cascade:
        return cascade[eventIndex];
    case RingTone::Retro:
        return retro[eventIndex];
    }
    return retro[eventIndex];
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
