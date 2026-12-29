# Contributing to TotK NS2E

GitHub links this page from every new issue and pull request. (The [CONTRIBUTING.md](../CONTRIBUTING.md) in the root is
Longshot's, the project this one is a fork of: its tracker, chat and rules are not ours.)

## Never attach the game

No game files, keys, saves, shader caches or anything else made from the game, in an issue, a pull request or a commit.
Logs, the program's own reports, screenshots and short videos are fine. Don't ask where to get the game or how to dump
it: we can't help, and such issues are closed.

## Reporting a problem

1. Update first: run the [newest release](https://github.com/conongnang/totk-sw2-recomp/releases/latest)'s setup file
   over your game. Your saves and settings stay.
2. Look in [Help](../docs/user/common-issues.md) and search the
   [issues](https://github.com/conongnang/totk-sw2-recomp/issues?q=is%3Aissue), closed ones too. If yours is there, add
   your log and details to it.
3. Let the program fill in the form for you: the crash window's **Report manually**, or in the game **Insert → Gameplay →
   Bug report**. Or [choose a form](https://github.com/conongnang/totk-sw2-recomp/issues/new/choose) yourself.

The forms ask for the version, your graphics card and driver, CPU, RAM, system and the log. We work on this in our spare
time and own few graphics cards: with the log we can often find a problem we can't see here, and without it we rarely
can. More: [reporting](../docs/user/reporting-and-contributing.md), [slow performance](../docs/user/performance-report.md).

**What happens then.** A script reads the attached log and writes what it says into a comment. If something is missing it
asks for it and adds the label `needs-info`. An issue that keeps this label for three weeks without an answer closes, and
opens again when you add what was missing. No other issue closes by itself.

## Pull requests

- One topic each, against `main`. For anything large, open an issue first.
- Say what was wrong, what you changed, and what you ran: the game on your PC (graphics card, driver) for a change the
  game runs, and the checks. A fix comes with a check under `tests/` where one is possible.
- Only code you may license under GPL-3.0-or-later. Copied code keeps its notice and gets its row in
  [NOTICE.md](../NOTICE.md) or the folder's `PROVENANCE.md`. No decompiled game code.
- How to build: the [README](../README.md#for-developers). How the port works and what is being worked on:
  [AGENTS.md](../AGENTS.md), [docs/totk/progress.md](../docs/totk/progress.md).

GitHub's `main` is made from the maintainer's own branch, so a merged change can show up there as a new commit.
