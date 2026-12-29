# Help

Find what you see below and follow its steps. When nothing here fits, `TotK-NS2E.exe doctor` (run in a terminal in the
program's folder; the setup file's name works the same) checks what on this PC could stop the game building or running,
each with its fix. Then [report it](reporting-and-contributing.md).

## Before the game starts

**Windows protected your PC (SmartScreen).** The setup file is not signed. Click **More info**, then **Run anyway**, if
you downloaded it from the project's releases and its SHA-256 matches `SHA256SUMS`.

**"This is build ... This builder supports the Nintendo Switch 2 Edition, version 1.4.3 ..."** Your copy is another
version of the game. TotK NS2E builds version 1.4.3 (program `0400F2C0115B6001`, build `6fc84352`) with its upgrade
pack, and no other. A dump of the Switch 1 game, or of Ocarina of Time, is refused by name.

**"TotK NS2E can't write in ..." or "Choose a game folder of your own".** The program's folder is read-only, under
Program Files, or on a drive that refuses it. Move the program to a folder of your own (for example `C:\Games\TotK-NS2E`)
and start it again.

**"TotK NS2E can't open its files in this folder".** The folder's path is too long, or has characters an old Windows
cannot give the game. Move it to a short path of plain letters and digits, or update Windows.

**The build is slow.** The first build compiles the whole game: minutes on a fast PC, longer on 4 to 6 cores or on a
hard drive. An antivirus that scans every file the compiler writes slows it a lot: `TotK-NS2E.exe doctor` says how to
exclude the build folder alone.

**"What TotK NS2E builds the game with was damaged on this PC after it was unpacked".** Files of the compiler or its
headers lost their contents: a power cut soon after the first start, an antivirus, a failing drive. Build again: they are
unpacked again first. If it comes back, see whether an antivirus blocks them, and check the drive for errors.

**"This is a part of TotK NS2E that can't be started by itself."** You opened `longshot-game.exe` in `builds\default\`.
Start the program you downloaded (the setup file, in the folder above) instead.

**"TotK NS2E is already running for the profile ..."** A game, or its build, is still running for these saves: close it
or wait for the build to end.

## While the game starts

**"TotK NS2E: graphics card" (no mesh shaders).** Your graphics card or its driver has no mesh shaders, which the game
needs for foliage, grass and many effects. Update the driver; TotK NS2E needs an NVIDIA RTX 20 or newer, an AMD RX 6000
or newer, or an Intel Arc.

**The first start sits on a still window for a minute or two.** The shaders are prepared once for your graphics driver
(when the build did not). Later starts take seconds. A new graphics driver prepares them again.

**The movies are green or black.** Windows lacks Microsoft's free AV1 Video Extension; the game offers to open its Store
page. Install it, then start the game again.

**"TotK NS2E: out of memory".** Windows ran out of memory (RAM plus the page file). Close other programs, let Windows
manage the page file (System > About > Advanced system settings > Performance > Advanced > Virtual memory), and choose a
lower Quality preset in the Insert menu.

## While playing

**The game closed, and a window says "TotK NS2E closed unexpectedly".** The window says what went wrong when it knows.
**Report manually** saves a report on your PC, copies it and opens the crash form, for you to paste it into; the program
sends nothing.

**"TotK NS2E could not read part of your game file", or a black, white or loading screen that never ends.** The game
reads its files from your `.nup` while you play. `totk_ns2e_log.txt` has a line starting `romfs: the game file could not
be read`, with the reason. Check that the drive that holds the `.nup` is connected. If the message comes back, copy the
`.nup` to another drive and write where the copy is in `profile\profile.json`, at `"game"` (with `/` between the
folders): the next start builds from it. If the copy fails, the drive may be failing: back up your saves first.

**The picture is stretched, or the HUD sits wrong on an ultrawide screen.** The Insert menu's Aspect ratio row: the
monitor's shape (the default) or 16:9. It applies after a restart.

**The frame rate stays at 60, or the game runs too fast or slow.** The Insert menu's frame rate cap and Game speed rows
(real time is the default: the game keeps its speed at any frame rate up to 240).

**The Insert menu closes by itself.** Each close is written in `totk_ns2e_log.txt` (`menu: closed (...)`): attach the log
to an issue.

## Where the files are

| What | Where (in the program's folder) |
|---|---|
| The log of the last run, and the runs before | `builds\default\diagnostics\logs\totk_ns2e_log.txt`, `totk_ns2e_log.1.txt` ... |
| The build's and update's log | `builds\default\logs\totk_ns2e_update.log` |
| Crash and bug reports, diagnostics | `builds\default\diagnostics\bug-reports\` |
| Saves, settings, mods | `profile\` |
