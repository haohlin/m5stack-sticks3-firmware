// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Compact, versioned data written directly to StickS3 NVS. It deliberately
// stores Meshtastic's resolved names with the node number, so a saved favourite
// is still recognisable when U184 no longer returns it in NodeDB.
struct FavoriteNode {
    uint32_t nodeNum = 0;
    char longName[37] = {};
    char shortName[5] = {};
};

class FavoriteNodes {
  public:
    static constexpr uint8_t kMaxNodes = 10;

    FavoriteNodes() { reset(); }

    uint8_t count() const { return count_; }
    const FavoriteNode *at(uint8_t index) const { return index < count_ ? &nodes_[index] : nullptr; }
    const FavoriteNode *find(uint32_t nodeNum) const
    {
        const uint8_t index = indexFor(nodeNum);
        return index < count_ ? &nodes_[index] : nullptr;
    }

    bool contains(uint32_t nodeNum) const { return indexFor(nodeNum) < count_; }

    // Adding an existing node refreshes its resolved Meshtastic names. A full
    // favourites list never silently evicts an earlier user choice.
    bool add(uint32_t nodeNum, const char *longName, const char *shortName)
    {
        if (nodeNum == 0) {
            return false;
        }
        uint8_t index = indexFor(nodeNum);
        if (index == count_) {
            if (count_ == kMaxNodes) {
                return false;
            }
            ++count_;
        }
        FavoriteNode &node = nodes_[index];
        node.nodeNum = nodeNum;
        copyName(node.longName, sizeof(node.longName), longName);
        copyName(node.shortName, sizeof(node.shortName), shortName);
        if (node.longName[0] == '\0') {
            copyName(node.longName, sizeof(node.longName), node.shortName);
        }
        if (node.longName[0] == '\0') {
            copyName(node.longName, sizeof(node.longName), "Unknown node");
        }
        return true;
    }

    bool remove(uint32_t nodeNum)
    {
        const uint8_t index = indexFor(nodeNum);
        if (index == count_) {
            return false;
        }
        for (uint8_t i = index + 1; i < count_; ++i) {
            nodes_[i - 1] = nodes_[i];
        }
        --count_;
        memset(&nodes_[count_], 0, sizeof(nodes_[count_]));
        return true;
    }

    bool update(uint32_t nodeNum, const char *longName, const char *shortName)
    {
        const uint8_t index = indexFor(nodeNum);
        if (index == count_) {
            return false;
        }
        FavoriteNode &node = nodes_[index];
        char nextLongName[sizeof(node.longName)] = {};
        char nextShortName[sizeof(node.shortName)] = {};
        copyName(nextLongName, sizeof(nextLongName), longName != nullptr && longName[0] != '\0' ? longName : node.longName);
        copyName(nextShortName, sizeof(nextShortName),
                 shortName != nullptr && shortName[0] != '\0' ? shortName : node.shortName);
        if (strcmp(node.longName, nextLongName) == 0 && strcmp(node.shortName, nextShortName) == 0) {
            return false;
        }
        copyName(node.longName, sizeof(node.longName), nextLongName);
        copyName(node.shortName, sizeof(node.shortName), nextShortName);
        return true;
    }

    void reset()
    {
        magic_ = kMagic;
        count_ = 0;
        memset(nodes_, 0, sizeof(nodes_));
    }

    // Returns false after malformed or incompatible NVS data is reset.
    bool normalize()
    {
        if (magic_ != kMagic || count_ > kMaxNodes) {
            reset();
            return false;
        }
        uint8_t write = 0;
        for (uint8_t read = 0; read < count_; ++read) {
            FavoriteNode node = nodes_[read];
            node.longName[sizeof(node.longName) - 1] = '\0';
            node.shortName[sizeof(node.shortName) - 1] = '\0';
            if (node.nodeNum == 0 || containsBefore(node.nodeNum, write)) {
                continue;
            }
            if (node.longName[0] == '\0') {
                copyName(node.longName, sizeof(node.longName), node.shortName);
            }
            if (node.longName[0] == '\0') {
                copyName(node.longName, sizeof(node.longName), "Unknown node");
            }
            nodes_[write++] = node;
        }
        const bool unchanged = write == count_;
        count_ = write;
        for (uint8_t i = count_; i < kMaxNodes; ++i) {
            memset(&nodes_[i], 0, sizeof(nodes_[i]));
        }
        return unchanged;
    }

    static constexpr size_t storageSize() { return sizeof(FavoriteNodes); }

  private:
    static constexpr uint32_t kMagic = 0x46564E31UL; // FVN1

    uint8_t indexFor(uint32_t nodeNum) const
    {
        for (uint8_t i = 0; i < count_; ++i) {
            if (nodes_[i].nodeNum == nodeNum) {
                return i;
            }
        }
        return count_;
    }

    bool containsBefore(uint32_t nodeNum, uint8_t count) const
    {
        for (uint8_t i = 0; i < count; ++i) {
            if (nodes_[i].nodeNum == nodeNum) {
                return true;
            }
        }
        return false;
    }

    static void copyName(char *destination, size_t destinationSize, const char *source)
    {
        snprintf(destination, destinationSize, "%s", source == nullptr ? "" : source);
    }

    uint32_t magic_ = kMagic;
    uint8_t count_ = 0;
    FavoriteNode nodes_[kMaxNodes] = {};
};
