// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string.h>

enum class DebugCommand : uint8_t {
    Status,
    Nodes,
    Send,
    RestoreCn470Defaults,
    EnterBridge,
    EnterFlashBridge,
    EnterWifiBridge,
    CycleU184,
    Unknown,
};

inline DebugCommand parseDebugCommand(const char *command)
{
    if (command == nullptr) {
        return DebugCommand::Unknown;
    }
    if (strcmp(command, "status") == 0) {
        return DebugCommand::Status;
    }
    if (strcmp(command, "nodes") == 0) {
        return DebugCommand::Nodes;
    }
    if (strcmp(command, "send") == 0) {
        return DebugCommand::Send;
    }
    if (strcmp(command, "restore-cn470-defaults") == 0) {
        return DebugCommand::RestoreCn470Defaults;
    }
    if (strcmp(command, "bridge") == 0) {
        return DebugCommand::EnterBridge;
    }
    if (strcmp(command, "flash-bridge") == 0) {
        return DebugCommand::EnterFlashBridge;
    }
    if (strcmp(command, "wifi-bridge") == 0) {
        return DebugCommand::EnterWifiBridge;
    }
    if (strcmp(command, "cycle-u184") == 0) {
        return DebugCommand::CycleU184;
    }
    return DebugCommand::Unknown;
}
