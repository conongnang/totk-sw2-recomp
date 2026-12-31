# Branch mods34: mods of the first Switch and of Atmosphere (issue 34)

A player has a fan-made Polish translation for the Switch 1 game, as an `atmosphere` folder, and no idea how to install it.

## What was found

- **The layout.** `contents/0100F2C0115B6000/` holds `exefs/subsdk9` and a folder of the mod's own name with RomFS folders in it
  (`Font/`, `Mals/`, `System/`), not a `romfs/`. The loader saw a code mod that waited for the player's yes and a build, and
  none of the files; `mod import` kept the module and left the files out.
- **The module** is an exlaunch loader. By its strings it mounts the SD card and sends the opens of four RomFS files to that
  folder. It hooks the Switch 1 program and cannot run here; the port's layers do the same without it.
- **Text.** The game has one set of texts, `Mals/<language>.Product.142.sarc.zs`, 15 languages (no Polish); the upgrade
  pack adds none. The mod's USen and EUen have each of the 1,511 message files and every label: nothing of the Switch 2
  Edition's is missing in this one. A mod of an older version could lack some.
- **Fonts.** The game's `Font/Font.Nin_NX_NVN.bfarc.zs` and `Font/Font.Nin_Ounce_NVN2.bfarc.zs` are the same bytes. The
  mod's archive changes three of its fonts and keeps the button font. So it serves whole at the Switch 2 name.
- **Platform files.** Of the game's 1,614 pairs of a Switch 1 and a Switch 2 file 17 are the same bytes: the fonts, `Boot`'s layout
  and 15 effects.
- **The size table** of the mod raises the font's entry alone, at the Switch 1 name; the fit raises the Switch 2 one by the
  file's own size.
- **The button prompts** left a mod's font and texts alone, so with this mod the texts would have shown the Switch's icons.

## What changed

- `code-mods`: a data folder (`is_data_folder`), known by what is in it: every folder in it is named as one at the root of
  the game's RomFS. In a title's folder it is the mod; the module beside it is left out, said in the log. Patch files and
  cheats beside it stay a mod of their own.
- `content::switch1::serve_shared`: a platform file the two consoles share is served at both names. `report` names the
  others as before, and a text archive the game has no file of.
- `content::text::complete`, in the merged-file step: what a mod's text archive lacks of the game's is put in, once, kept in
  `modcache/files/` with a record. Nothing is made when nothing is missing.
- `host/prompts_totk.c`: a mod's font archive that has the game's button font gets the build's, and a mod's text archive gets the
  letters of the action prompt at the texts of the same labels. The size table's fit has room for both.
- `mod import`: data folders; the reasons in plain sentences (`notes`); a folder of another game is not taken; a title's folder in
  a zip gets the zip's name.
- The setup options: **Add a mod...** (a `.zip` or `.lsmod`, or a folder), over the same code as `mod add` and `mod import`.
- A `.zip` without `mod.toml` in `mods/` is said in the log and in `mod installed`; it was passed over with no word.
- The player's page: a section on mods of the first Switch, with a translation step by step and what cannot work.

## What the runs showed

All windowed, from the pristine test save with the fast Continue, `HOS_INPUT_DEVICES=script`, the layout preset Xbox / PC.

| Run | What it had | What was seen |
|---|---|---|
| `m34-pl` | the `atmosphere` folder through `mod import`, Switch icons | Title in Polish ("Kontynuuj", "Nowa gra", "Opcje"), with the Switch 2 Edition's own row ("Ustawienia ZELDA NOTES"); the area's name; the inventory's items and guides. The letters ą ć ę ł ń ó ś ż ź are drawn |
| `m34-drop-off` | the folder dropped into `mods/`, Xbox icons | The same without an import; the save page ("Zapisać postępy?") |
| `m34-drop-ps5` | the same, PlayStation 5 icons | The guides and the weapon's menu ("Wyposaż", "Upuść") with the PlayStation's icons |
| `m34-prompt` | the same, over a dropped weapon | The action prompt: the circle and "Weź" |
| `m34-zip` | a `.zip` of the `atmosphere` folder through `mod import`, Xbox icons, the last build | Polish title, loading tip and inventory |
| `m34-none-keys` | no mod, keyboard icons, the last build | The files the prompts make (font, texts, layout, size table and their keys) are byte for byte those of main's build |
| `m34-none` | no mod | English, the PlayStation's icons, none of the new log lines |

A mod's folder found at a profile's first start is recorded on (`mods_recorded`); one added later is off until switched on. That
rule is older than this branch: `m34-drop-off` showed Polish because its profile had never been started.

The translation has names longer than the game's boxes: the tower's name is cut at the title's edge, and its caption
runs over the save's box. The game's layouts do that; no console was at hand to compare.

## Left

- The window's Add a mod was drawn (`ui --example shots`) and its import was run from the command, which is the same code. Nobody
  has clicked through it with the real file dialog.
- No spoken dialogue was looked at in the runs: items, menus, an area's name, the save page and the action prompt were.
- A mod that lacks some of the game's texts was tried in the tests alone; this translation lacks none.
- `mod --profile` is needed to name a profile: `LONGSHOT_PROFILE` is not read by it.
