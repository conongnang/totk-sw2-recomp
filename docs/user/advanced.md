# Advanced setup

What the [settings](graphics-and-controls.md) don't cover: the build's options, the upscalers whose files come from
their makers, switches in `totk_ns2e_env.txt`, and the game and the builder from the command line.

## Build options

The program builds the game by itself at the first start. To choose something about the build, run it from a terminal in
its folder with `build` (`TotK-NS2E.exe` below is the setup file, whatever its name is):

```powershell
.\TotK-NS2E.exe build --profile "$PWD\profile" <options>
```

| Option | What it does |
|---|---|
| `--game <file.nup or folder>` | Your copy of the game; without it, the one you picked before |
| `--upscaler dlss,fsr4,xess` | The upscalers whose files come from their makers ([below](#optional-upscalers)); `none` leaves them out again |
| `--accept-licenses nvidia,amd,intel` | Says that you accept those makers' licences, which their files need |
| `--prepare-shaders off` | The first start prepares the shaders instead of the build |
| `--compile-shaders most` or `all` | **most** (the default) prepares every shader and the pipelines the game is known to use; **all** adds predicted ones that play almost never uses, and takes longer |
| `--jobs <n>` | How many processor threads the build uses, so that the PC stays usable meanwhile |

What you choose is kept in `profile\profile.json`, so an update keeps it. The compiled files are kept too
(`%LOCALAPPDATA%\TotK NS2E\cache`), and an update rebuilds only what changed. Deleting them is safe: the next build then
takes as long as the first.

## Optional upscalers

AMD FSR 3.1, Snapdragon GSR 2 and MAKO Scaler are in every build. NVIDIA DLSS, AMD FSR 4 and Intel XeSS run their makers'
own files, under their makers' licences: TotK NS2E does not include them, and you must not share a game folder built with
them. The build downloads them from their makers when you ask for them:

```powershell
.\TotK-NS2E.exe build --profile "$PWD\profile" --upscaler dlss --accept-licenses nvidia
```

(In RecompLauncher they are ticks in the game's settings.) Then choose them in the **Upscaler** row. The log's `vk: NVIDIA
DLSS:`, `vk: AMD FSR 4:` and `vk: Intel XeSS:` lines say whether each started, and why not.

- **NVIDIA DLSS** (`dlss`, licence `nvidia`, RTX cards): DLSS and DLSS Frame Generation. Their files go in the game
  folder's `ngx` folder. Where NVIDIA Streamline's files are beside `longshot-game.exe` too, it can show DLSS Frame
  Generation's frames; the **DLSS FG through** row chooses between it and NVIDIA's NGX (after a restart), and
  `RX_VK_DLSSG=0` in `totk_ns2e_env.txt` leaves Streamline out for a run, whatever the row says.
- **AMD FSR 4** (`fsr4`, licence `amd`): AMD's two DLLs go in the game folder. **FSR 4 model** chooses AMD's network:
  **Auto** keeps AMD's own pick for the card, **Lite (INT8)** forces the faster one, on AMD cards. On a card AMD's library
  lists no FSR 4 model for (an NVIDIA or Intel card, some Radeons) the Lite network stands in, so FSR 4 is offered there
  too, with nothing to choose; `RX_VK_FSR4_STANDIN=0` leaves FSR 4 off there.
- **Intel XeSS** (`xess`, licence `intel`): Intel's `libxess.dll` goes in the game folder; a newer one from an
  [Intel XeSS SDK](https://github.com/intel/xess/releases) release, put beside `longshot-game.exe` by hand, is kept. It
  runs on Intel Arc and Iris Xe, and on other cards whose driver has what XeSS needs.

## Headset

The **Headset** row needs your headset's OpenXR runtime (SteamVR, Meta Quest Link), set as the active one, and Khronos'
OpenXR loader, which TotK NS2E does not include: put `openxr_loader.dll` (x64, from an
[OpenXR-SDK](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases) release) in the game folder.

The game's sandbox (on by default, [below](#the-sandbox)) lets no headset runtime through yet. Start the game with the
environment variable `HOS_SANDBOX=0` set (`totk_ns2e_env.txt` cannot set it); with it, a player's script mods also run
unconfined. Start your headset's runtime before the game: the game does not start other programs, so a runtime that would
start itself from the game, as SteamVR does, does not.

The log's `vk: headset:` lines say whether it started, and why not.

## The sandbox

TotK NS2E runs the game in a sandbox, every start: the game can read its own folder and write its own folders and files
(saves, settings, caches, logs), and nothing else of yours, and it has no network of its own. Script mods run only in
it. TotK NS2E itself (the program you start) does for the game what the sandbox keeps it from, with its own checks:

- **Controllers.** TotK NS2E reads your pads and passes the game their buttons, sticks, motion and rumble, with `SDL3.dll`
  in the game's `bin\` folder. Every kind of vibration goes through it too; it sends each controller only what its kind
  takes, and tells the game whether headphones are in a DualSense.
- **Your files.** TotK NS2E opens the game's files in your folders (saves, settings, caches, mods) for the game: Windows
  lets the game itself into none of your folders, and no permission is changed on them.
- **Settings, crash reports, links and downloads** are written or opened by TotK NS2E.
- **Mods' network** (a mod you allowed to reach a server) is TotK NS2E's, held to what each mod's own manifest declares.

When something works only with the sandbox off, start the game once with the environment variable `HOS_SANDBOX=0`
(`totk_ns2e_env.txt` cannot set it) to compare, and report both logs: their `sandbox:` lines say what was allowed. With
it off, a player's script mods can do anything your account can. Details: [the sandbox](../dev/reference/sandbox.md).

## Switches: totk_ns2e_env.txt

To apply a workaround to every start, create `totk_ns2e_env.txt` in the `profile` folder, beside its `profile.json`. Put one
`NAME=VALUE` switch on each line and start the game again. The file takes only the game's own switches (names starting
`RX_`, `HOS_`, `LONGSHOT_`, `EDEN_`, `NVN_` or `SDL_`) and no paths; the log names any line it left out. A menu row's
setting is not a switch: set it for one start with `LONGSHOT_SET=<mod id>:<key>=<value>`, which wins over the row while the
line is there, and `settings.toml` keeps your menu choice. Delete the line to undo it. Check that the file isn't really
called `totk_ns2e_env.txt.txt` (File Explorer: **View → Show → File name extensions**).

The switches worth knowing as a player are on the pages that need them ([help](common-issues.md),
[slow performance](performance-report.md)). The full list is for developers:
[switches](../dev/reference/switches.md).

## Start the game from the command line

The game itself is `longshot-game.exe` in `builds\default\`, and only TotK NS2E starts it: it checks the game is up to date
and starts it with your profile. Start TotK NS2E with the game's arguments after `--`
(`TotK-NS2E.exe -- --prepare-shaders`).

| Command | What it does |
|---|---|
| `TotK-NS2E.exe` | Builds the game when it must, then plays |
| `TotK-NS2E.exe play --profile <folder>` | Plays another profile: its own saves, settings, mods and copy of the game |
| `TotK-NS2E.exe play --safe-start` | Plays once with none of your [mods](using-mods.md) |
| `TotK-NS2E.exe play --set <mod id>:<key>=<value>` | Plays once with a setting changed |
| `TotK-NS2E.exe check --game <file.nup>` | Says whether a copy is the supported version |
| `TotK-NS2E.exe verify --profile <folder>` | Checks the built game's files; `--repair` puts them back |
| `TotK-NS2E.exe doctor` | Checks what on this PC could stop the game building or running, each with its fix |
| `TotK-NS2E.exe mod help` | The [mod](using-mods.md) commands |

| Argument after `--` | What it does |
|---|---|
| `--romfs <folder>` | A folder of the game's files (an unpacked RomFS) to read instead of your `.nup` |
| `--prepare-shaders` | Prepare the shaders as the first start does, then exit |
| `--compile-shaders all` or `most` | What this run's preparation builds ([build options](#build-options)) |

To build from a clone of the repository, on Windows or Linux, see the [README](../../README.md).
