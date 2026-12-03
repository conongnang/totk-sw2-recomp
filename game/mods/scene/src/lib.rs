//! Scene, a system mod (`system/scene`): whether the frame drew the game's 3D world. It watches the world's lighting
//! composite ([`WORLD`]) with `gfx.programs` and notes, each main-thread frame, whether it was seen in the last
//! [`GRACE`] presents; the present reads it ([`world_drawn`]) for the renderer's output effects (`worldDrawn`, `when`)
//! and the widescreen mod's menu sides. The renderer knows no program of the game's.

use std::sync::atomic::{AtomicBool, Ordering};

use api::{Mod, ModCx, ModError};

/// The mod's id.
pub const ID: &str = "system/scene";
/// The world's lighting composite: drawn in every frame of play, and in no menu, map, loading screen or movie.
pub const WORLD: &str = "1a7482c0ec9991ea";
/// The game build [`WORLD`] is a program of (Ocarina of Time's): another game never draws it, and watching for it there
/// would read every frame as one without the world.
pub const BUILD: &str = "e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348";
/// Seen in the last 4 presents: 3 presents' grace for a frame the world skips.
pub const GRACE: i64 = 4;

static WATCHING: AtomicBool = AtomicBool::new(false);
static WORLD_SEEN: AtomicBool = AtomicBool::new(true);

/// Whether the frame drew the world, in the last [`GRACE`] presents; `None` while the mod watches nothing (it is
/// off, or no renderer takes program hooks).
#[must_use]
pub fn world_drawn() -> Option<bool> {
    WATCHING.load(Ordering::Relaxed).then(|| WORLD_SEEN.load(Ordering::Relaxed))
}

/// The watch's state: on with what it saw (`Some`), or gone (`None`). The mod's frame and stop; tests.
pub fn note(seen: Option<bool>) {
    if let Some(world) = seen {
        WORLD_SEEN.store(world, Ordering::Relaxed);
    }
    WATCHING.store(seen.is_some(), Ordering::Relaxed);
}

/// Whether the mod watches [`WORLD`] in the game build `build_id` (lowercase hex): in [`BUILD`] alone.
#[must_use]
pub fn watches_in(build_id: &str) -> bool {
    build_id.eq_ignore_ascii_case(BUILD)
}

/// Scene, as a native system mod.
#[derive(Default)]
pub struct Scene {
    watching: bool,
}

impl Mod for Scene {
    fn start(&mut self, cx: &mut ModCx<'_>) -> Result<(), ModError> {
        // (another game build: its world is some other program, not known here; the world counts as drawn)
        if !watches_in(&cx.api.build_id()) {
            cx.api.log(
                api::services::LogLevel::Info,
                "scene: the world is not watched: no world program is known for this game build",
            );
            return Ok(());
        }
        match cx.api.gfx().watch(WORLD) {
            Ok(_) => {
                self.watching = true;
                note(Some(true));
            }
            // (no renderer takes program hooks: the world counts as drawn, and the mod runs on)
            Err(e) => cx.api.log(api::services::LogLevel::Info, &format!("scene: the world is not watched: {e}")),
        }
        Ok(())
    }

    fn frame(&mut self, cx: &mut ModCx<'_>) {
        if !self.watching {
            return;
        }
        if let Ok(world) = cx.api.gfx().seen(WORLD, GRACE) {
            note(Some(world));
        }
    }

    fn stop(&mut self, _cx: &mut ModCx<'_>) {
        self.watching = false;
        note(None);
    }
}

api::native_mod!(Scene::default());

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn its_manifest_is_the_scene_mods() {
        let m = manifest();
        assert_eq!(m.id, ID);
    }

    #[test]
    fn the_world_program_is_watched_in_its_own_build_alone() {
        assert!(watches_in(BUILD));
        assert!(!watches_in("6fc84352f8ff29908d3e708f11be183a9593c8e6"), "TotK's");
        assert!(!watches_in(""));
    }

    #[test]
    fn the_world_is_drawn_until_watched_and_as_seen_after() {
        note(None);
        assert_eq!(world_drawn(), None);
        assert!(world_drawn().unwrap_or(true), "unknown: drawn");
        note(Some(false));
        assert_eq!(world_drawn(), Some(false));
        assert!(!world_drawn().unwrap_or(true));
        note(Some(true));
        assert_eq!(world_drawn(), Some(true));
        note(None);
        assert_eq!(world_drawn(), None);
    }
}
