# Reporting and contributing

## Not sure it's a bug?

Look in [Help](common-issues.md) first: it has the messages the game and the builder show, each with its fix.

## Reporting a problem

Open an issue on the project's tracker: <https://github.com/conongnang/totk-sw2-recomp/issues>. Say:

- the version: the Insert menu's top right, or the first line of `builds\default\diagnostics\logs\totk_ns2e_log.txt`;
- your graphics card and driver, CPU, RAM and Windows version;
- where in the game you were and what you did;
- what you changed in the Insert menu, and any mods;

and attach `totk_ns2e_log.txt` (and `totk_ns2e_log.1.txt` when the problem was in the run before). Logs hold no game
data. The ways to make a report for you:

- **After a crash**, the crash window's **Report manually** saves a report and opens a new issue with its first answers
  filled in: paste the report into it.
- **While playing**, the Insert menu's **Bug report** (Gameplay tab) saves a folder with the report, the logs and a
  picture of the game: drag its files into the issue.
- **A failed build**: the error window's **Save report** and **Save diagnostics**.

Nothing is sent by the program itself ([Privacy](privacy.md)). **Never attach game files, saves or anything made from
the game** (the `builds` folder, shader caches, the dump).

## Contributing

The code, how it is built and what is being worked on: the [README](../../README.md), [AGENTS.md](../../AGENTS.md)
and [docs/totk/progress.md](../totk/progress.md). Pull requests are welcome on GitHub. The project is GPL-3.0-or-later;
what comes from where is in [NOTICE.md](../../NOTICE.md).
