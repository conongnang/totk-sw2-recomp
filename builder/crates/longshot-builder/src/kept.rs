//! What the setup remembers between its starts: the game's folder, the choices of a window that was cancelled, and the
//! ones no profile holds (start when done, shortcuts, the log open). One file, `setup.json`: in a portable game's own
//! `data/`, else in the player's `%APPDATA%\TotK NS2E`. The game file, the upscalers and their accepted licences are
//! the profile's (profile.json) once there is one.

use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

/// Another folder for the player's `setup.json`: the tests'.
pub const DIR_VAR: &str = "TOTK_NS2E_SETUP_DIR";
const FILE: &str = "setup.json";

/// The file's content; one that is missing or can't be read is the defaults.
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub struct Kept {
    /// The folder of the game set up last.
    pub folder: Option<PathBuf>,
    /// The game file.
    pub game: Option<PathBuf>,
    /// The upscalers ticked, by name.
    pub upscalers: Vec<String>,
    /// The licences accepted in the window: a vendor's name and the pin accepted.
    pub licenses: BTreeMap<String, String>,
    /// "Keep everything in this folder".
    pub portable: bool,
    /// "Start the game when it's ready".
    pub start: bool,
    /// The shortcuts wanted.
    pub desktop: bool,
    /// The same in the Start menu.
    pub menu: bool,
    /// "Leave part of the PC free while it builds".
    pub spare: bool,
    /// How long the last whole build here took, in seconds, and whether it left a part of the PC free.
    pub took: Option<(u64, bool)>,
    /// The build's log open in the progress window.
    pub details: bool,
    /// The program left in the folder the game was moved from, to remove.
    pub old: Option<PathBuf>,
}

impl Default for Kept {
    fn default() -> Kept {
        Kept {
            folder: None,
            game: None,
            upscalers: Vec::new(),
            licenses: BTreeMap::new(),
            portable: false,
            start: true,
            desktop: false,
            menu: false,
            spare: false,
            took: None,
            details: false,
            old: None,
        }
    }
}

/// Where the file of the game in `home` is: the variable `named`'s folder, the portable game's own, or `user`.
fn place(home: &Path, named: Option<PathBuf>, user: Option<PathBuf>) -> Option<PathBuf> {
    let portable = home.join(build_core::portable::MARKER).is_file().then(|| home.join("data"));
    portable.or(named).or(user).map(|d| d.join(FILE))
}

/// Where it is for the game in `home`.
pub fn place_here(home: &Path) -> Option<PathBuf> {
    let named = std::env::var_os(DIR_VAR).filter(|d| !d.is_empty()).map(PathBuf::from);
    // (a unit test never reads or writes the player's own)
    let user = if cfg!(test) { None } else { build_core::user_folder::per_user() };
    place(home, named, user)
}

impl Kept {
    /// What is kept for the game in `home`.
    pub fn read(home: &Path) -> Kept {
        place_here(home).map(|p| Kept::read_from(&p)).unwrap_or_default()
    }

    /// What the file at `path` holds.
    pub fn read_from(path: &Path) -> Kept {
        std::fs::read(path).ok().and_then(|t| serde_json::from_slice(&t).ok()).unwrap_or_default()
    }

    /// Kept for the game in `home`. One that can't be written is only not remembered.
    pub fn write(&self, home: &Path) {
        if let Some(p) = place_here(home) {
            self.write_to(&p);
        }
    }

    fn write_to(&self, path: &Path) {
        let _ = std::fs::create_dir_all(path.parent().unwrap_or(Path::new(".")));
        if let Ok(text) = serde_json::to_vec_pretty(self)
            && let Err(e) = build_core::fsx::write_if_changed(path, &text)
        {
            crate::output::log(format!("the setup's choices could not be kept: {e}"));
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::home::tests::scratch;

    #[test]
    fn choices_come_back_and_a_portable_game_keeps_its_own() {
        let d = scratch("kept");
        let k = Kept { folder: Some(d.join("é")), start: false, desktop: true, ..Kept::default() };
        let at = place(&d, None, Some(d.join("user"))).unwrap();
        assert_eq!(at, d.join("user").join(FILE));
        k.write_to(&at);
        assert_eq!(Kept::read_from(&at), k);
        std::fs::write(d.join(build_core::portable::MARKER), "").unwrap();
        assert_eq!(place(&d, Some(d.join("named")), Some(d.join("user"))), Some(d.join("data").join(FILE)));
        // (an older file without a key, a damaged one: the defaults)
        std::fs::write(&at, r#"{"desktop":true,"later":1}"#).unwrap();
        assert_eq!(Kept::read_from(&at), Kept { desktop: true, ..Kept::default() });
        std::fs::write(&at, "{").unwrap();
        assert_eq!(Kept::read_from(&at), Kept::default());
        assert!(Kept::default().start && !Kept::default().portable, "today's defaults");
        let _ = std::fs::remove_dir_all(&d);
    }
}
