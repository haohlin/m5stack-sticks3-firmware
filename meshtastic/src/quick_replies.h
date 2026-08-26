// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

static constexpr const char *kQuickReplies[] = {
    "OK",            "Received",       "On my way",     "Need help",      "Please reply", "Range test",
    "Copy that",     "Stand by",       "ETA 5 min",     "All clear",      "Call me",
    "I love you",    "It's done",      "Excuse me",     "Love you too",   "Home soon",     "Miss you",
    "Be safe",       "Dinner soon",    "Call when free", "Thinking of you", "Thank you",     "See you soon",
};

inline constexpr uint8_t quickReplyCount()
{
    return static_cast<uint8_t>(sizeof(kQuickReplies) / sizeof(kQuickReplies[0]));
}

inline const char *quickReplyAt(uint8_t index)
{
    return index < quickReplyCount() ? kQuickReplies[index] : "";
}
