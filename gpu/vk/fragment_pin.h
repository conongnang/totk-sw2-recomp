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
// On the Steam Deck's kind of GPU (RADV, RDNA 2) the free lanes are for speed (Longshot 4f5f39eda): a SIMD holds 16 waves, so
// 512 pixels at 32 lanes and 1,024 at 64, and while some wait for a texture the others work. A very large program spills its
// registers at 64 lanes, so there the limits below keep its pin (Limits; the two numbers are Longshot's, measured on a Deck).
// Another driver has no limits: what it does with a large program was not looked at, and issue 21 is asked with all of them free.
//
// RX_VK_FRAGMENT_PIN=all: every fragment stage held to 32 lanes; =lanes: only those that see their lanes (and, with the
// limits, the very large). Unset: the device policy's (device_policy.h fragment_pin_lanes: on for RADV on RDNA 2 alone).
// tests/test_fragment_pin.py.
#pragma once

#include <cstddef>

#include "compute_pin.h"

namespace fragment_pin {

/// A program's SPIR-V as the limits look at it: its words (0: not counted) and its phis
struct Size {
    uint64_t words = 0;
    uint32_t phis = 0;
};
constexpr uint64_t kMostWords = 27000;
constexpr uint32_t kMostPhis = 620;
/// Counted up when a limit or the rule changes: the pipelines prepared under the one before are then not the ones asked for
constexpr uint32_t kRule = 1;

/// Whether a graphics stage is held to 32 lanes. lanes_only: the policy's or the switch's "lanes"; limits: a large program
/// (or one not counted) keeps its pin; lane_free: nothing in its SPIR-V depends on the subgroup (fallback_lanes.h)
inline bool needed(bool lanes_only, bool limits, bool fragment, const compute_pin::Uses& u, bool lane_free, const Size& s) {
    if (!lanes_only || !fragment || compute_pin::sees_lanes_ops(u) || !lane_free) return true;
    return limits && (!s.words || s.words > kMostWords || s.phis > kMostPhis);
}

/// What the rule adds to the stamp of prepared pipelines (vk_draw.cpp warmed_stamp) and to the marker of a whole warm
/// (precompile_built_write); 0 where every stage is pinned, so that nobody else's stamps move
inline uint32_t tag(bool lanes_only, bool limits) { return lanes_only ? kRule << 4 | (limits ? 2u : 0u) | 1u : 0u; }

/// The marker's word of compute coverage with the tag in it: as it is without one. The coverage's low 32 bits are enough to
/// tell one list of programs from another
constexpr uint64_t kMarker = 0x464c41ull << 40;   // ("FLA", then the tag's byte)
inline uint64_t marker_word(uint64_t coverage, uint32_t t) {
    return t ? kMarker | (uint64_t)(t & 0xff) << 32 | (coverage & 0xffffffffull) : coverage;
}
/// Whether a marker of n words, the third of them `word`, was written under the tag t
inline bool marker_fits(size_t n, uint64_t word, uint32_t t) {
    const bool tagged = n >= 3 && word >> 40 == kMarker >> 40;
    return t ? tagged && (word >> 32 & 0xff) == t : !tagged;
}

/// RX_VK_FRAGMENT_PIN's value: 1 lanes, 0 all, -1 any other text (the default stays)
inline int parse(const char* e) {
    if (e && !std::strcmp(e, "lanes")) return 1;
    if (e && !std::strcmp(e, "all")) return 0;
    return -1;
}

}  // namespace fragment_pin
