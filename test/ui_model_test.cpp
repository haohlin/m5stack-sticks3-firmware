#include "ui_model.h"

#include <assert.h>

int main()
{
    UiModel model;

    assert(model.page() == UiPage::Inbox);
    assert(model.tapA() == UiAction::None);
    assert(model.page() == UiPage::Compose);
    assert(model.holdB() == UiAction::None);
    assert(model.templateIndex() == 1);
    assert(model.tapB() == UiAction::SendTemplate);

    assert(model.tapA() == UiAction::None);
    assert(model.page() == UiPage::Mesh);
    assert(model.tapB() == UiAction::RequestNodes);

    assert(model.tapA() == UiAction::None);
    assert(model.page() == UiPage::Settings);
    assert(model.tapB() == UiAction::None);
    assert(model.holdB() == UiAction::ArmCardputerProfile);
    assert(model.profileArmed());
    assert(model.tapB() == UiAction::ApplyCardputerProfile);
    assert(!model.profileArmed());

    assert(model.holdA() == UiAction::OpenUsbBridge);
}
