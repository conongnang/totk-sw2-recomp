# cheat-code

Atmosphere cheat files, and the cheats in them that write the game's code: read, brought from another build's addresses to this one's, and turned into the instructions the build compiles in behind flags.

## Main parts

- [`src/parse.rs`](src/parse.rs), [`src/key.rs`](src/key.rs): a cheat file into its cheats, and each one's switch key.
- [`src/builtin.rs`](src/builtin.rs): the game's own cheats, the Insert menu's Cheats tab, as a cheat file.
- [`src/port.rs`](src/port.rs), [`src/port_277178b7dba1b6d4.txt`](src/port_277178b7dba1b6d4.txt): `Port::translate`, a cheat of the Switch 1 game's version 1.4.3 with the Switch 2 Edition's addresses.
- [`src/convert.rs`](src/convert.rs): `convert`, a cheat's words into the instructions to run at each place.
- [`src/table.rs`](src/table.rs): `Table`, the game folder's `cheat_code.txt`: the build's cheats, each with its flag or why it was left out.
- [`src/flags.rs`](src/flags.rs): the flags while the game runs.

## Used by / uses

Used by `edits`, `lift`, `game-files`, `build-driver`, `longshot-game` and `sysmod-cheats`. Uses no other crate.

## Tests

```
cargo test -p cheat-code
```

See [mods](../../../docs/dev/reference/mods.md).
