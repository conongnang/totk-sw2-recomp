# Field of view (`system/fov`)

A system mod.

The camera's vertical angle as a percentage of the game's own, 50% to 150%. In Tears of the Kingdom every camera of the
game's camera component is scaled: play, the zooms (the bow, the Scope), conversations and the cutscenes the game draws.
The UI and movies keep theirs. (In a build with the core's lens, events, portraits and reflections keep theirs too.)

## Settings and keys

- `field_of_view` (slider, 50 to 150 in steps of 5, 100%; Gameplay tab): kept in `longshot_options.ini` (legacy id 51).

No keys.

## API and permissions

- `longshot/camera`'s `setFovScale`, under **`camera.write`**: it scales the game's lens. The script only sets the
  factor when the setting changes; the game's own lens applies it, held to 5 to 140 degrees.
- `longshot/settings`.
- In a game build without `camera.setFovScale` (Tears of the Kingdom) the mod only declares its row: the host reads it
  and scales the game's camera (`host/totk_display.c`, the sites `totk.cameraFov` and `totk.cameraFovSetup`).

## Sites and hooks

None.

## Testing

```sh
Longshot.exe mod test game/mods/fov
```

## Why it is built in

It replaces a native mod with the same key and row, so players' files read the same.
