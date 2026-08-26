#pragma once

#include <stdint.h>
#include <stdio.h>

struct MessageRecord {
    uint32_t packetId = 0;
    uint32_t origin = 0;
    uint32_t target = 0;
    uint32_t peer = 0;
    uint32_t receivedAtMs = 0;
    bool outgoing = false;
    char text[161] = {};
};

class MessageStore {
  public:
    static constexpr uint32_t kPrimaryTarget = 0;

    uint8_t count() const { return count_; }

    // Returns false for a replay or local echo of an already stored packet.
    bool addIncoming(uint32_t packetId, uint32_t peer, uint32_t target, const char *text, uint32_t receivedAtMs)
    {
        return add(packetId, peer, target, peer, text, receivedAtMs, false);
    }

    bool addOutgoing(uint32_t packetId, uint32_t origin, uint32_t target, const char *text, uint32_t sentAtMs)
    {
        return add(packetId, origin, target, target, text, sentAtMs, true);
    }

    uint8_t countForTarget(uint32_t target) const
    {
        uint8_t found = 0;
        for (uint8_t i = 0; i < count_; ++i) {
            const MessageRecord *record = newestAt(i);
            if (record != nullptr && record->target == target) {
                ++found;
            }
        }
        return found;
    }

    const MessageRecord *forTarget(uint32_t target, uint8_t index) const
    {
        uint8_t found = 0;
        for (uint8_t i = 0; i < count_; ++i) {
            const MessageRecord *record = newestAt(i);
            if (record != nullptr && record->target == target && found++ == index) {
                return record;
            }
        }
        return nullptr;
    }

    const MessageRecord *newest() const { return newestAt(0); }

  private:
    // Enough for a useful scrollback on this small host, without writing any
    // private message content to U184 flash or StickS3 storage.
    static constexpr uint8_t kCapacity = 32;

    bool add(uint32_t packetId, uint32_t origin, uint32_t target, uint32_t peer, const char *text, uint32_t receivedAtMs,
             bool outgoing)
    {
        if (packetId != 0 && containsPacket(packetId, origin)) {
            return false;
        }
        MessageRecord &record = records_[next_];
        record.packetId = packetId;
        record.origin = origin;
        record.target = target;
        record.peer = peer;
        record.receivedAtMs = receivedAtMs;
        record.outgoing = outgoing;
        snprintf(record.text, sizeof(record.text), "%s", text == nullptr ? "" : text);
        next_ = static_cast<uint8_t>((next_ + 1) % kCapacity);
        if (count_ < kCapacity) {
            ++count_;
        }
        return true;
    }

    bool containsPacket(uint32_t packetId, uint32_t origin) const
    {
        for (uint8_t i = 0; i < count_; ++i) {
            const MessageRecord *record = newestAt(i);
            if (record != nullptr && record->packetId == packetId && record->origin == origin) {
                return true;
            }
        }
        return false;
    }

    const MessageRecord *newestAt(uint8_t index) const
    {
        if (index >= count_) {
            return nullptr;
        }
        const uint8_t offset = static_cast<uint8_t>((next_ + kCapacity - 1 - index) % kCapacity);
        return &records_[offset];
    }

    MessageRecord records_[kCapacity] = {};
    uint8_t count_ = 0;
    uint8_t next_ = 0;
};
