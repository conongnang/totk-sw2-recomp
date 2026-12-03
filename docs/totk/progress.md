# Progress

The current state of the TotK Switch 2 port, newest first within each part. Update it with every milestone and every
finding a later agent needs.

## Milestones

| # | Milestone | State |
|---|---|---|
| M0 | Fork set up: Longshot `b4d56f52`, toolchain, the stock builder builds from source | done (2026-12-03) |
| M1 | The builder reads TotK's .nup, lays out its image, lifts, compiles and links a game folder | |
| M2 | The game boots: leaves `nnMain`'s start, mounts the RomFS, reaches its first NVN calls | |
| M3 | First frames presented: the boot logo / title screen drawn | |
| M4 | Gameplay: a save loads and the world renders | |
| M5 | Playable: controller and keyboard input, audio, saves | |
| M6 | TotK features: unlocked frame rate and resolution, the PC's settings | |

## Now

- The stock builder's `check --game <dump>.nup` stops with "This .nup has no game executable (no exefs/main)".

## Findings

(none yet)
