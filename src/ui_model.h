#pragma once

#include <stdint.h>

enum class UiPage : uint8_t { Inbox, Compose, Mesh, Settings };

enum class UiAction : uint8_t {
    None,
    SendTemplate,
    RequestNodes,
    ArmCardputerProfile,
    ApplyCardputerProfile,
    OpenUsbBridge,
};

class UiModel {
  public:
    UiPage page() const { return page_; }
    uint8_t templateIndex() const { return templateIndex_; }
    bool profileArmed() const { return profileArmed_; }

    UiAction tapA()
    {
        page_ = static_cast<UiPage>((static_cast<uint8_t>(page_) + 1) % 4);
        profileArmed_ = false;
        return UiAction::None;
    }

    UiAction tapB()
    {
        if (page_ == UiPage::Compose) {
            return UiAction::SendTemplate;
        }
        if (page_ == UiPage::Mesh) {
            return UiAction::RequestNodes;
        }
        if (page_ == UiPage::Settings && profileArmed_) {
            profileArmed_ = false;
            return UiAction::ApplyCardputerProfile;
        }
        return UiAction::None;
    }

    UiAction holdB()
    {
        if (page_ == UiPage::Compose) {
            templateIndex_ = static_cast<uint8_t>((templateIndex_ + 1) % kTemplateCount);
            return UiAction::None;
        }
        if (page_ == UiPage::Settings) {
            profileArmed_ = !profileArmed_;
            return profileArmed_ ? UiAction::ArmCardputerProfile : UiAction::None;
        }
        return UiAction::None;
    }

    UiAction holdA() { return UiAction::OpenUsbBridge; }

  private:
    static constexpr uint8_t kTemplateCount = 6;
    UiPage page_ = UiPage::Inbox;
    uint8_t templateIndex_ = 0;
    bool profileArmed_ = false;
};
