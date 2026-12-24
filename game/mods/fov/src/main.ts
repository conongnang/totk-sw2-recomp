// Field of view, a system mod: the gameplay camera's vertical angle as a percentage of the game's own. TypeScript over
// longshot/camera's setFovScale (docs/modding/camera.md): the game's own lens at camera.lens scales camera zero's
// gameplay angle by the factor, held to 5 to 140 degrees, on whichever game thread updates the camera; event cameras,
// portraits, reflections and the UI keep theirs. This script only sets the factor when the setting changes. Its
// parity with the native mod it replaced, on written hits, was game_core::camera::lens's test in the commit before its crate
// went.
//
// Its setting keeps the Insert menu's key, field_of_view ("store": "options": longshot_options.ini), and its row's
// place. Turning the mod off takes its factor away, and the camera has the game's angle again at its next update.
//
// A build without the core's lens (TotK: its camera is not the one the core knows) has the row alone from this mod: the
// host reads it by name and scales that game's camera itself (host/totk_display.c). So the script must start there too:
// a mod whose start fails has its rows taken away, and the host then read every value as none (GitHub issue 19).

import { has } from "longshot";
import camera from "longshot/camera";
import settings, { changed } from "longshot/settings";
import { fovScale } from "./fov.ts";

function update() {
  camera.setFovScale(fovScale(Number(settings.get("field_of_view"))));
}

if (has("camera.setFovScale")) {
  update();
  changed.on("field_of_view", update);
}
