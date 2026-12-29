// SPDX-License-Identifier: GPL-3.0-or-later
// (TotK NS2E, issue 21) Which graphics stages are held to 32 lanes (vk_draw.cpp pin_graphics).
//
// The translated programs assume the guest's warp, 32 lanes, so every stage the GPU can hold to that is held to it. A
// fragment program that cannot tell its lanes computes the same at any lane count: 42,591 of TotK's 44,013 fragment
// programs have no subgroup operation at all, and for them the pin only takes the choice from the driver. AMD's Windows
// driver says 64 lanes is its own size on RDNA 3 and 4, and on an RX 9070 XT (26.11.2) it compiles a plain fragment
// shader for 64 when left to it. TotK Recomp pins by the same rule (runtime/vk_pipeline.c uses_subgroup_ops).
//
// Issue 21, an RX 7900 XTX: dashes of 8x4 and 16x4 pixels along the ground's triangle edges. 8x4 pixels are one wave of 32
// lanes, so the pin is suspected; no card here shows the fault (docs/totk/branch-ground21.md).
//
// What tells the lanes is what compute_pin.h lists (sees_lanes_ops), read from the program's record alone, so a program
// from the cache asks for the same pipeline as the preparation built. Task, mesh and vertex stages keep the pin whatever
// they use: a mesh program's outputs are counted by its warp.
//
// RX_VK_FRAGMENT_PIN=all: every fragment stage held to 32 lanes; =lanes: only those that see their lanes. Unset: the
// device policy's (device_policy.h fragment_pin_lanes). tests/test_fragment_pin.py.
#pragma once

#include "compute_pin.h"

namespace fragment_pin {

/// Whether a graphics stage is held to 32 lanes. lanes_only: the policy's or the switch's "lanes"
inline bool needed(bool lanes_only, bool fragment, const compute_pin::Uses& u) {
    return !lanes_only || !fragment || compute_pin::sees_lanes_ops(u);
}

/// RX_VK_FRAGMENT_PIN's value: 1 lanes, 0 all, -1 any other text (the default stays)
inline int parse(const char* e) {
    if (e && !std::strcmp(e, "lanes")) return 1;
    if (e && !std::strcmp(e, "all")) return 0;
    return -1;
}

}  // namespace fragment_pin
