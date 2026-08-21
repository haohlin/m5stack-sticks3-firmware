// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

// Root pages are quick information tabs. ChatList is one scrollable list:
// primary channel at index zero followed by remote nodes.
enum class UiPage : uint8_t { Chats, Mesh, Radio };

enum class UiLevel : uint8_t { Root, ChatList, Conversation, ReplyComposer };

enum class UiAction : uint8_t {
    None,
    OpenChatList,
    OpenConversation,
    OpenReplyComposer,
    SendSelectedTemplate,
    RefreshNodes,
    OpenUsbBridge,
};

class UiModel {
  public:
    UiPage page() const { return page_; }
    UiLevel level() const { return level_; }
    uint8_t targetIndex() const { return targetIndex_; }
    uint8_t templateIndex() const { return templateIndex_; }
    uint8_t messageIndex() const { return messageIndex_; }

    void setTargetCount(uint8_t value)
    {
        targetCount_ = value == 0 ? 1 : value;
        if (targetIndex_ >= targetCount_) {
            targetIndex_ = 0;
        }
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
            page_ = static_cast<UiPage>((static_cast<uint8_t>(page_) + 1) % 3);
            return UiAction::None;
        }
        if (level_ == UiLevel::ChatList) {
            level_ = UiLevel::Conversation;
            messageIndex_ = 0;
            return UiAction::OpenConversation;
        }
        if (level_ == UiLevel::Conversation) {
            enterReply(UiLevel::Conversation);
            return UiAction::OpenReplyComposer;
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
            return page_ == UiPage::Mesh ? UiAction::RefreshNodes : UiAction::None;
        }
        if (level_ == UiLevel::ChatList) {
            targetIndex_ = static_cast<uint8_t>((targetIndex_ + 1) % targetCount_);
        } else if (level_ == UiLevel::Conversation && selectedMessageCount_ > 0) {
            messageIndex_ = static_cast<uint8_t>((messageIndex_ + 1) % selectedMessageCount_);
        } else if (level_ == UiLevel::ReplyComposer) {
            templateIndex_ = static_cast<uint8_t>((templateIndex_ + 1) % kTemplateCount);
        }
        return UiAction::None;
    }

    // B hold is contextual shortcut: direct reply from a row or transcript,
    // and alternative send confirmation in the composer.
    UiAction holdB()
    {
        if (level_ == UiLevel::ChatList) {
            enterReply(UiLevel::ChatList);
            return UiAction::OpenReplyComposer;
        }
        if (level_ == UiLevel::Conversation) {
            enterReply(UiLevel::Conversation);
            return UiAction::OpenReplyComposer;
        }
        return level_ == UiLevel::ReplyComposer ? UiAction::SendSelectedTemplate : UiAction::None;
    }

    UiAction holdA()
    {
        if (level_ == UiLevel::Root) {
            return UiAction::OpenUsbBridge;
        }
        if (level_ == UiLevel::ReplyComposer) {
            level_ = replyReturnLevel_;
        } else if (level_ == UiLevel::Conversation) {
            level_ = UiLevel::ChatList;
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

  private:
    void enterReply(UiLevel returnLevel)
    {
        replyReturnLevel_ = returnLevel;
        level_ = UiLevel::ReplyComposer;
        templateIndex_ = 0;
    }

    static constexpr uint8_t kTemplateCount = 6;
    UiPage page_ = UiPage::Chats;
    UiLevel level_ = UiLevel::Root;
    UiLevel replyReturnLevel_ = UiLevel::Conversation;
    uint8_t targetCount_ = 1;
    uint8_t selectedMessageCount_ = 0;
    uint8_t targetIndex_ = 0;
    uint8_t templateIndex_ = 0;
    uint8_t messageIndex_ = 0;
};
