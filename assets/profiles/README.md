# Play profiles

Profiles the build compiles with, committed so every build of a checkout uses the same ones: the release's builders,
a player's own build (with DLSS or FSR 4 too), and a developer's. No game code or data: the renderer's holds names of
Longshot's own functions, a hash of each one's shape and how often its branches ran; the guest profile holds guest
addresses, a 64-bit hash of each function's instruction words, and counts.

## guest.profile.xz: the lifted game code's

The guest profile (docs/dev/reference/builder.md, "The guest profile"): how often each of the game's functions, blocks
and conditional branches ran, keyed by the function's entry and its code's hash, so a function whose code changed
since (a game update, an ExeFS patch) takes none of its counts. Every build lifts with it: branch weights, the hottest
functions in `lifted_hot_*` units at `-O2`, the ones it never saw run in `lifted_cold_*` units at `-O1`. Its text is
`longshot-guest-profile 1 build <the game's main module's build id>`, then `f <entry> <code hash> <entries>`,
`b <block> <count>` and `t <block> <taken count>` lines: addresses, hashes and counts only (each line checked against
that form when committed). xz -9e: 3.4 MB; the lift and `longshot-builder dev profile --into` read it as it
is. How to record it again: docs/dev/reference/build.md, "Record the guest profile".

Recorded afresh for Tears of the Kingdom (build `6fc84352`) on 2027-01-01; Ocarina of Time's, which this one replaces, matched
none of its code. 83,601 of the game's functions ran in at least one of the recordings (Ryzen 9 9950X3D, RX 9070 XT, Linux):

1. Lookout Landing: walking, the camera, attacks, the inventory.
2. Hyrule Field's East Post Ruins: the same, and a fight.
3. Kakariko Village, walking, twice.
4. A sky island, the dive from it, and a Game Over.
5. The boot, the title and a load.
6. A shrine, Gerudo Town, the Hebra snow, and the abilities, a scripted run each.
7. 18 minutes played by hand, by the user, through the regions: 81,859 functions ran in this one.

- Measured with 1 to 5 at Lookout Landing, 4 cores and 8 threads, uncapped, three runs each in turn: 149.8 -> 154.2 fps, the
  game's threads 2.86 -> 2.59 cores (about 12 % less of their CPU time a frame). 6 and 7 change nothing there (129.6 and 130.0
  million instructions a frame, one run each): they are for the other places.
- Not yet: a Windows recording.

## longshot_vk.profdata.xz: the renderer's

The Vulkan back end's play profile (`RX_VK_PGO`; docs/dev/developing.md, "Record the renderer's play profile"),
compressed with xz. longshot-builder unpacks it into the work folder (`longshot_vk.shipped.profdata`) and builds the
renderer's own files with it, unless `RX_VK_PGO` says otherwise (builder/crates/build-compile/src/vk_profile.rs). A
compiler that can't read it builds the renderer without it.

One profile for every build for now. It ages rather than breaks: a function changed since the recording is compiled as
if there were no profile, the rest keep theirs. Record it again before a release, and when the renderer has changed much.

Recorded on Tears of the Kingdom on 2027-01-01, in place of Ocarina of Time's of 2026-11-14 and 2026-12-06: recordings 6 and 7
above, merged with `llvm-profdata merge` (LLVM 23.1.1). The same day again, after the draw's state and vertex streams were changed: a scripted minute at
each of Lookout Landing (twice), Hyrule Field, the Depths, a shrine, Gerudo Town, the Hebra snow and Kakariko, merged with the first. AMD Radeon RX 9070 XT (RADV, mesh shaders run as compute), Linux,
Ryzen 9 9950X3D.

- Compiler: the Linux builder's clang, so C++ standard library names are libstdc++'s: Windows builds (llvm-mingw, libc++)
  match the renderer's own functions and leave the library's out.
- Measured at Lookout Landing, held to 60 fps, one run each: the renderer's threads 70.0 -> 65.4 million instructions a frame.
- Not yet: an NVIDIA or Intel card (their own paths, and DLSS, are compiled as never run or without a profile), a Windows recording.
