// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

enum class DualButtonBridgeAction : uint8_t { None, OpenUsbBridge, OpenRecoveryBridge };

// Separates short A+B USB entry from guarded three-second recovery entry.
class DualButtonBridgeGesture {
  public:
    DualButtonBridgeAction update(bool bothButtonsActive, bool recoveryHoldReached)
    {
        if (bothButtonsActive) {
            chordActive_ = true;
            if (recoveryHoldReached) {
                chordActive_ = false;
                return DualButtonBridgeAction::OpenRecoveryBridge;
            }
            return DualButtonBridgeAction::None;
        }
        if (!chordActive_) {
            return DualButtonBridgeAction::None;
        }
        chordActive_ = false;
        return DualButtonBridgeAction::OpenUsbBridge;
    }

  private:
    bool chordActive_ = false;
};
