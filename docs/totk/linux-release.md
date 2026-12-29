# The Linux release: the AppImage and RecompLauncher

Done 2026-12-29 on a Linux PC (Bazzite, Fedora 45, RX 9070 XT, Mesa 26.3.3, KDE on Wayland), first in v0.7.0. How the files are made:
[releases.md](../dev/reference/releases.md); the player's page: [steam-deck-playbook.md](../user/steam-deck-playbook.md).

## What there is

- **`TotK-NS2E-<version>-linux-x64.AppImage`**: the one self-contained `TotK-NS2E` in AppImage's pinned type 2 runtime. Its setup never offers its own
  mount as the game's folder. It copies the program into the folder the player chose, with an icon and entries in the applications menu.
  A later start plays that game at once; one of a newer release asks to update it.
- **`TotK-NS2E-<version>-linux-x64-recomplauncher.zip`**: the same program and `recomplauncher.json`.
- **`scripts/release_github.py build`** makes both on Linux, in about 4 minutes on this PC; `.github/workflows/release.yml` makes the Windows and
  the Linux files in two jobs and publishes when both are there.

## What was wrong on the way

- **Linux still did not link** after issue 24's two files compiled: `hos_mouse_hand_ns` was in the Windows window's file alone.
  `tests/test_display_functions_linux.py` finds the next one.
- **A moved game lost its dump on Linux**: its relative path went through the old folder (`..`), which the move removes.
- **The setup took RecompLauncher's copy for the game it had set up**, on both systems, when nothing else was remembered.
- **RecompLauncher's *Logs* opened a folder without the game's log.**

## What was tried, with the files themselves

- The zip, unpacked, with the arguments `recomplauncher.json` gives: the game built in 1 min 48 s (16 cores) and played with a save, 60 fps at a cap of 60.
  Not from RecompLauncher itself.
- The AppImage mounted and with `--appimage-extract-and-run`; its window on Wayland, and on X11 in a session of its own; the setup from choosing
  the folder to playing; a second start; an update of a game marked as older; the two terminal commands of the player's page.
- `tests/run_all.py` on Linux: 987 pass, 48 fail, 26 skipped. **The same 48 fail on `d74a57a`**, before this work, and were not looked into.

## Not tried

- A Steam Deck, an NVIDIA or an Intel card on Linux, another distribution than this one (the workflow starts both files on Ubuntu 24.04).
- DLSS and an own FSR 4 library on Linux.
- The setup's file dialogs, and moving or removing the game from its window, by hand: the tests cover the last two.

## Known limits

- The mouse does not point in the game's own menus: that code is Windows' alone (`#ifdef _WIN32`).
- On Wayland the setup's window has the desktop's stand-in icon.
- Mesa 25.2.8 lost the GPU on an RX 9070 XT while the game started; 26.3 does not.

## Working on Linux

- Not in git, to bring along by hand: the dump (`TOTK_DUMP`, or its path in `work/LOCAL.md`), saves and profiles under `work/`, and the reply drafts
  for the GitHub issues, `work/issue-replies.md`.
- Every run uses a profile under `work/` (AGENTS.md). The `scripts/totk_*.ps1` are Windows'.
- To try the setup without touching your own files, set `HOME`, `XDG_DATA_HOME`, `XDG_CONFIG_HOME`, `XDG_CACHE_HOME`, `LONGSHOT_CACHE`,
  `LONGSHOT_STORE`, `LONGSHOT_SHADER_STORE` and `TOTK_NS2E_SETUP_DIR` to folders under `work/`.
- The Windows PC's `main` has no common base with GitHub's: these commits are to be brought back there.
