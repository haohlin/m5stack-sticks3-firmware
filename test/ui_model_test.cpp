#include "ui_model.h"
#include "channel_diagnostics.h"

#include <assert.h>

int main()
{
    const uint8_t testPsk[] = {'h', 'e', 'l', 'l', 'o'};
    char channelName[13] = {};
    char fingerprint[9] = {};
    describeChannel("mesh-HZW", testPsk, sizeof(testPsk), channelName, sizeof(channelName), fingerprint, sizeof(fingerprint));
    assert(strcmp(channelName, "mesh-HZW") == 0);
    assert(strcmp(fingerprint, "4f9f2cab") == 0);
    assert(strlen(fingerprint) == 8);

    describeChannel("", testPsk, sizeof(testPsk), channelName, sizeof(channelName), fingerprint, sizeof(fingerprint));
    assert(strcmp(channelName, "default") == 0);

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
