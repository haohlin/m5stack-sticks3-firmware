#pragma once

#include <stdint.h>

enum class UiPage : uint8_t { Inbox, Targets, Radio };

enum class UiLevel : uint8_t { Root, TargetActions, Conversation, MessageDetail, CannedMessages };

enum class TargetAction : uint8_t { ViewMessages, SendMessage };

enum class UiAction : uint8_t {
    None,
    OpenTarget,
    OpenConversation,
    OpenMessage,
    OpenCannedMessages,
    SendSelectedTemplate,
    OpenUsbBridge,
};

class UiModel {
  public:
    UiPage page() const { return page_; }
    UiLevel level() const { return level_; }
    TargetAction targetAction() const { return targetAction_; }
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

    void setMessageCount(uint8_t value)
    {
        messageCount_ = value;
        if (messageCount_ == 0 || messageIndex_ >= messageCount_) {
            messageIndex_ = 0;
        }
    }

    UiAction tapA()
    {
        if (level_ != UiLevel::Root) {
            return goBack();
        }
        page_ = static_cast<UiPage>((static_cast<uint8_t>(page_) + 1) % 3);
        return UiAction::None;
    }

    UiAction tapB()
    {
        if (level_ == UiLevel::Root) {
            if (page_ == UiPage::Targets) {
                targetIndex_ = static_cast<uint8_t>((targetIndex_ + 1) % targetCount_);
            } else if (page_ == UiPage::Inbox && messageCount_ > 0) {
                messageIndex_ = static_cast<uint8_t>((messageIndex_ + 1) % messageCount_);
            }
            return UiAction::None;
        }
        if (level_ == UiLevel::TargetActions) {
            targetAction_ = targetAction_ == TargetAction::ViewMessages ? TargetAction::SendMessage : TargetAction::ViewMessages;
        } else if (level_ == UiLevel::Conversation && messageCount_ > 0) {
            messageIndex_ = static_cast<uint8_t>((messageIndex_ + 1) % messageCount_);
        } else if (level_ == UiLevel::CannedMessages) {
            templateIndex_ = static_cast<uint8_t>((templateIndex_ + 1) % kTemplateCount);
        }
        return UiAction::None;
    }

    UiAction holdB()
    {
        if (level_ == UiLevel::Root) {
            if (page_ == UiPage::Targets) {
                level_ = UiLevel::TargetActions;
                targetAction_ = TargetAction::ViewMessages;
                return UiAction::OpenTarget;
            }
            if (page_ == UiPage::Inbox && messageCount_ > 0) {
                level_ = UiLevel::MessageDetail;
                return UiAction::OpenMessage;
            }
            return UiAction::None;
        }
        if (level_ == UiLevel::TargetActions) {
            if (targetAction_ == TargetAction::ViewMessages) {
                level_ = UiLevel::Conversation;
                messageIndex_ = 0;
                return UiAction::OpenConversation;
            }
            level_ = UiLevel::CannedMessages;
            templateIndex_ = 0;
            return UiAction::OpenCannedMessages;
        }
        if (level_ == UiLevel::Conversation && messageCount_ > 0) {
            level_ = UiLevel::MessageDetail;
            return UiAction::OpenMessage;
        }
        if (level_ == UiLevel::CannedMessages) {
            return UiAction::SendSelectedTemplate;
        }
        return UiAction::None;
    }

    UiAction holdA() { return UiAction::OpenUsbBridge; }

  private:
    UiAction goBack()
    {
        if (level_ == UiLevel::MessageDetail) {
            level_ = page_ == UiPage::Inbox ? UiLevel::Root : UiLevel::Conversation;
        } else if (level_ == UiLevel::Conversation || level_ == UiLevel::CannedMessages) {
            level_ = UiLevel::TargetActions;
        } else {
            level_ = UiLevel::Root;
        }
        return UiAction::None;
    }

    static constexpr uint8_t kTemplateCount = 6;
    UiPage page_ = UiPage::Inbox;
    UiLevel level_ = UiLevel::Root;
    TargetAction targetAction_ = TargetAction::ViewMessages;
    uint8_t targetCount_ = 1;
    uint8_t messageCount_ = 0;
    uint8_t targetIndex_ = 0;
    uint8_t templateIndex_ = 0;
    uint8_t messageIndex_ = 0;
};
