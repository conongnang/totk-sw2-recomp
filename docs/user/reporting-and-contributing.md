# Reporting and contributing

## Not sure it's a bug?

Look in [Help](common-issues.md) first: it has the messages the game and the builder show, each with its fix.

## Reporting a problem

Run the [newest release](https://github.com/conongnang/totk-sw2-recomp/releases/latest) first: your problem may be fixed
already. Then let the program start the report, since it fills in most of the form:

- **After a crash**, the crash window's **Report manually** saves a report, copies it and opens the crash form with your
  PC's details filled in: paste the report into the first box and attach the log.
- **While playing**, the Insert menu's **Bug report** (Gameplay tab) saves a folder with the report, the logs and a
  picture of the game. The link at the end of its `report.txt` opens the form filled in: drag the log and the picture
  into it.
- **A failed build**: the error window's **Save report** and **Save diagnostics**. Attach both to the setup form.

Or [choose a form](https://github.com/conongnang/totk-sw2-recomp/issues/new/choose) yourself. A form can't be sent
without these:

- the version: the Insert menu's top right, or the first lines of the log;
- your graphics card and its driver version, CPU, RAM and operating system;
- where in the game you were, what you did, and what you changed in the Insert menu, with any mods;
- the log, `builds\default\diagnostics\logs\totk_ns2e_log.txt` (`totk_ns2e_log.1.txt` when the problem was in the run
  before). Logs hold no game data; they can show the names of your folders.

After you send it, a script reads the log and writes what it says into a comment, or asks for what is missing. An issue
that waits for an answer for three weeks closes, and opens again when you add what was asked for.

Nothing is sent by the program itself ([Privacy](privacy.md)). **Never attach game files, saves or anything made from
the game** (the `builds` folder, shader caches, the dump).

## Contributing

The code, how it is built and what is being worked on: the [README](../../README.md), [AGENTS.md](../../AGENTS.md)
and [docs/totk/progress.md](../totk/progress.md). Pull requests are welcome on GitHub. The project is GPL-3.0-or-later;
what comes from where is in [NOTICE.md](../../NOTICE.md).
