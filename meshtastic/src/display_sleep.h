// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

enum class DisplaySleepState : uint8_t {
    Awake,
    Dimmed,
    Off,
};

enum class DisplaySleepAction : uint8_t {
    None,
    Dim,
    Off,
    Wake,
};

class DisplaySleepController {
  public:
    static constexpr uint32_t kDimAfterMs = 10000;
    static constexpr uint32_t kOffAfterDimMs = 5000;
    static constexpr uint8_t kDimBrightnessPercent = 5;

    DisplaySleepState state() const { return state_; }

    uint8_t effectiveBrightnessPercent(uint8_t selectedBrightnessPercent) const
    {
        if (state_ == DisplaySleepState::Off) {
            return 0;
        }
        return state_ == DisplaySleepState::Dimmed ? kDimBrightnessPercent : selectedBrightnessPercent;
    }

    DisplaySleepAction noteUserInput(bool inputActive, uint32_t now)
    {
        if (!inputActive) {
            return DisplaySleepAction::None;
        }
        lastInputMs_ = now;
        if (state_ == DisplaySleepState::Awake) {
            return DisplaySleepAction::None;
        }
        state_ = DisplaySleepState::Awake;
        consumeWakeInput_ = true;
        return DisplaySleepAction::Wake;
    }

    // Includes release iteration, so M5's wasClicked event from wake press
    // cannot become a navigation or radio action.
    bool consumeWakeInput(bool inputActive)
    {
        const bool consume = consumeWakeInput_;
        if (!inputActive) {
            consumeWakeInput_ = false;
        }
        return consume;
    }

    DisplaySleepAction update(uint32_t now)
    {
        const uint32_t idleMs = static_cast<uint32_t>(now - lastInputMs_);
        if (state_ == DisplaySleepState::Awake && idleMs >= kDimAfterMs) {
            state_ = DisplaySleepState::Dimmed;
            return DisplaySleepAction::Dim;
        }
        if (state_ == DisplaySleepState::Dimmed && idleMs >= kDimAfterMs + kOffAfterDimMs) {
            state_ = DisplaySleepState::Off;
            return DisplaySleepAction::Off;
        }
        return DisplaySleepAction::None;
    }

  private:
    DisplaySleepState state_ = DisplaySleepState::Awake;
    uint32_t lastInputMs_ = 0;
    bool consumeWakeInput_ = false;
};
