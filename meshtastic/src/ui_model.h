// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

#include "quick_replies.h"

// Root pages are quick information tabs. ChatList is one scrollable list:
// primary channel at index zero followed by remote nodes. NodeList exposes
// per-node hardware and mesh data without mixing it into conversation history.
enum class UiPage : uint8_t { Chats, Mesh, Radio, Wifi };

enum class UiLevel : uint8_t { Root, ChatList, Conversation, ReplyComposer, NodeList, NodeDetails, Setup, WifiMenu };

enum class UiAction : uint8_t {
    None,
    OpenChatList,
    OpenNodeList,
    OpenNodeDetails,
    OpenConversation,
    OpenReplyComposer,
    SendSelectedTemplate,
    ToggleFavorite,
    OpenSetup,
    AdjustSetupSetting,
    OpenWifiMenu,
    ToggleWifiBridge,
    OpenUsbBridge,
};

// Keeps a selected list row visible without duplicating scroll-window math in
// each renderer. `selected` is already clamped by UiModel.
inline uint8_t firstVisibleIndex(uint8_t selected, uint8_t count, uint8_t visibleRows)
{
    if (visibleRows == 0 || count <= visibleRows || selected < visibleRows) {
        return 0;
    }
    const uint8_t first = selected - visibleRows + 1;
    const uint8_t maxFirst = count - visibleRows;
    return first > maxFirst ? maxFirst : first;
}

class UiModel {
  public:
    UiPage page() const { return page_; }
    UiLevel level() const { return level_; }
    uint8_t targetIndex() const { return targetIndex_; }
    uint8_t nodeIndex() const { return nodeIndex_; }
    uint8_t templateIndex() const { return templateIndex_; }
    uint8_t messageIndex() const { return messageIndex_; }
    uint8_t setupIndex() const { return setupIndex_; }
    uint8_t wifiMenuIndex() const { return wifiMenuIndex_; }

    void setTargetCount(uint8_t value)
    {
        targetCount_ = value == 0 ? 1 : value;
        if (targetIndex_ >= targetCount_) {
            targetIndex_ = 0;
        }
    }

    void setNodeCount(uint8_t value)
    {
        nodeCount_ = value;
        if (nodeCount_ == 0 || nodeIndex_ >= nodeCount_) {
            nodeIndex_ = 0;
        }
    }

    void setTargetIndex(uint8_t value)
    {
        targetIndex_ = value < targetCount_ ? value : 0;
        messageIndex_ = 0;
    }

    void setSelectedMessageCount(uint8_t value)
    {
        selectedMessageCount_ = value;
        if (selectedMessageCount_ == 0 || messageIndex_ >= selectedMessageCount_) {
            messageIndex_ = 0;
        }
    }

    // A tap changes root tabs, or performs the visible primary action inside a
    // subpage. A hold always returns one level when a subpage is open.
    UiAction tapA()
    {
        if (level_ == UiLevel::Root) {
            page_ = static_cast<UiPage>((static_cast<uint8_t>(page_) + 1) % 4);
            return UiAction::None;
        }
        if (level_ == UiLevel::ChatList) {
            level_ = UiLevel::Conversation;
            conversationReturnLevel_ = UiLevel::ChatList;
            messageIndex_ = 0;
            return UiAction::OpenConversation;
        }
        if (level_ == UiLevel::NodeList) {
            level_ = UiLevel::NodeDetails;
            return UiAction::OpenNodeDetails;
        }
        if (level_ == UiLevel::NodeDetails) {
            level_ = UiLevel::Conversation;
            conversationReturnLevel_ = UiLevel::NodeDetails;
            messageIndex_ = 0;
            return UiAction::OpenConversation;
        }
        if (level_ == UiLevel::Conversation) {
            enterReply(UiLevel::Conversation);
            return UiAction::OpenReplyComposer;
        }
        if (level_ == UiLevel::Setup) {
            return UiAction::AdjustSetupSetting;
        }
        if (level_ == UiLevel::WifiMenu) {
            if (wifiMenuIndex_ == 0) {
                return UiAction::ToggleWifiBridge;
            }
            level_ = UiLevel::Root;
            return UiAction::None;
        }
        return UiAction::SendSelectedTemplate;
    }

    // B taps scroll or move the visible selection. From root it opens the
    // current tab's contextual action.
    UiAction tapB()
    {
        if (level_ == UiLevel::Root) {
            if (page_ == UiPage::Chats) {
                level_ = UiLevel::ChatList;
                return UiAction::OpenChatList;
            }
            if (page_ == UiPage::Mesh) {
                level_ = UiLevel::NodeList;
                return UiAction::OpenNodeList;
            }
            if (page_ == UiPage::Wifi) {
                level_ = UiLevel::WifiMenu;
                wifiMenuIndex_ = 0;
                return UiAction::OpenWifiMenu;
            }
            level_ = UiLevel::Setup;
            setupIndex_ = 0;
            return UiAction::OpenSetup;
        }
        if (level_ == UiLevel::ChatList) {
            targetIndex_ = static_cast<uint8_t>((targetIndex_ + 1) % targetCount_);
        } else if (level_ == UiLevel::NodeDetails) {
            return UiAction::ToggleFavorite;
        } else if (level_ == UiLevel::Conversation && selectedMessageCount_ > 0) {
            messageIndex_ = static_cast<uint8_t>((messageIndex_ + 1) % selectedMessageCount_);
        } else if (level_ == UiLevel::ReplyComposer) {
            templateIndex_ = static_cast<uint8_t>((templateIndex_ + 1) % kTemplateCount);
        } else if (level_ == UiLevel::NodeList && nodeCount_ > 0) {
            nodeIndex_ = static_cast<uint8_t>((nodeIndex_ + 1) % nodeCount_);
        } else if (level_ == UiLevel::Setup) {
            setupIndex_ = static_cast<uint8_t>((setupIndex_ + 1) % kSetupSettingCount);
        } else if (level_ == UiLevel::WifiMenu) {
            wifiMenuIndex_ = static_cast<uint8_t>((wifiMenuIndex_ + 1) % kWifiMenuItemCount);
        }
        return UiAction::None;
    }

    // B hold stays in the current list and repeatedly calls this method. It
    // never sends or enters a page, so a held button cannot cause an accidental
    // radio message.
    UiAction fastScroll()
    {
        if (level_ == UiLevel::ChatList || level_ == UiLevel::Conversation || level_ == UiLevel::ReplyComposer ||
            level_ == UiLevel::NodeList || level_ == UiLevel::Setup || level_ == UiLevel::WifiMenu) {
            return tapB();
        }
        return UiAction::None;
    }

    UiAction holdA()
    {
        if (level_ == UiLevel::Root) {
            return UiAction::None;
        }
        if (level_ == UiLevel::ReplyComposer) {
            level_ = replyReturnLevel_;
        } else if (level_ == UiLevel::Conversation) {
            level_ = conversationReturnLevel_;
        } else if (level_ == UiLevel::NodeDetails) {
            level_ = UiLevel::NodeList;
        } else {
            level_ = UiLevel::Root;
        }
        return UiAction::None;
    }

    void finishReply()
    {
        if (level_ == UiLevel::ReplyComposer) {
            // After a successful direct reply, show its transcript.
            level_ = UiLevel::Conversation;
            messageIndex_ = 0;
        }
    }

    // A newly arrived message should replace an older transcript view only
    // when that exact chat is currently open.
    bool revealLatestIncoming(uint32_t activeTarget, uint32_t incomingTarget)
    {
        if (level_ != UiLevel::Conversation || activeTarget != incomingTarget) {
            return false;
        }
        messageIndex_ = 0;
        return true;
    }

  private:
    void enterReply(UiLevel returnLevel)
    {
        replyReturnLevel_ = returnLevel;
        level_ = UiLevel::ReplyComposer;
        templateIndex_ = 0;
    }

    static constexpr uint8_t kTemplateCount = quickReplyCount();
    static constexpr uint8_t kSetupSettingCount = 5;
    static constexpr uint8_t kWifiMenuItemCount = 2;
    UiPage page_ = UiPage::Chats;
    UiLevel level_ = UiLevel::Root;
    UiLevel replyReturnLevel_ = UiLevel::Conversation;
    UiLevel conversationReturnLevel_ = UiLevel::ChatList;
    uint8_t targetCount_ = 1;
    uint8_t nodeCount_ = 0;
    uint8_t selectedMessageCount_ = 0;
    uint8_t targetIndex_ = 0;
    uint8_t nodeIndex_ = 0;
    uint8_t templateIndex_ = 0;
    uint8_t messageIndex_ = 0;
    uint8_t setupIndex_ = 0;
    uint8_t wifiMenuIndex_ = 0;
};
