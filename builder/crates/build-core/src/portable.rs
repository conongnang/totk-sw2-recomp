//! Whether a start belongs to a portable Longshot Launcher, and that launcher's data folder. What the builder and the
//! game write for a portable launcher goes there, never in the player's own folders (`%APPDATA%`, `%LOCALAPPDATA%`,
//! `$XDG_DATA_HOME`): the game's user folder (crate::user_folder), and on Windows the sandbox's record and crash dumps
//! (crate::sandbox_windows). Its caches, shader store and NFC tags the launcher names itself.
//!
//! A program started without a launcher is portable when the player puts a file [`MARKER`] beside it (issue #10):
//! `data/` beside it is then its data folder, and the builder keeps its cache, with the shader caches, in `cache/`
//! there (longshot-builder's installation_cache). The folder moves to another place or PC whole.

use std::ffi::OsString;
use std::path::{Path, PathBuf};

/// The portable launcher's data folder, as the launcher names it to every builder command (a player may keep the data
/// outside the launcher's own folder, where no marker says it is portable). From the real environment only
/// (crate::env_own): it moves the sandbox's record.
pub const DATA_VAR: &str = "LONGSHOT_PORTABLE_DATA";

/// The file a player puts beside the program to keep everything it writes in its folder. Its text is not read.
pub const MARKER: &str = "portable.txt";

/// The file in a program's `cache/` that says it is not the builder's any more: the player took [`MARKER`] back in the
/// setup, and what is left there (a file that was in use) must not make it the cache again.
pub const LEFT: &str = "not-used.txt";

/// The folder of `program` when a [`MARKER`] in it makes it portable: the program's own, or the version folder whose
/// `builds/` the game's program is in.
#[must_use]
pub fn standalone(program: &Path) -> Option<PathBuf> {
    let marked = |d: &Path| d.join(MARKER).symlink_metadata().is_ok_and(|m| m.is_file());
    let own = program.parent()?;
    let version = own.ancestors().filter(|p| p.file_name().is_some_and(|n| n == "builds")).filter_map(Path::parent);
    std::iter::once(own).chain(version).find(|d| marked(d)).map(Path::to_path_buf)
}

/// Whether `data` is a portable launcher's data folder by what is on the disk: `Longshot/data` beside a
/// `Longshot/.portable` marker, or an earlier layout's.
#[must_use]
pub fn marked(data: &Path) -> bool {
    let regular = |p: PathBuf| p.symlink_metadata().is_ok_and(|m| m.is_file());
    let Some(name) = data.file_name() else { return false };
    if name == "data"
        && data.parent().is_some_and(|c| c.file_name().is_some_and(|n| n == "Longshot") && regular(c.join(".portable")))
    {
        return true;
    }
    (name == "Longshot" && regular(data.join(".portable")))
        || (cfg!(windows)
            && name == "LongshotLauncher-data"
            && data.parent().is_some_and(|p| regular(p.join("portable"))))
        || (cfg!(target_os = "linux")
            && data.extension().is_some_and(|ext| ext == "home")
            && regular(data.with_extension("")))
}

/// The data folder of the portable launcher `program` (the builder's or the game's) is started for: [`DATA_VAR`]'s
/// whole path, else the one whose `versions/` the program is in, else a [`standalone`] program's `data/`. `None`: not
/// portable.
#[must_use]
pub fn data_of(get: &dyn Fn(&str) -> Option<OsString>, program: &Path) -> Option<PathBuf> {
    if let Some(named) = get(DATA_VAR).map(PathBuf::from).filter(|p| p.is_absolute()) {
        return Some(named);
    }
    program
        .ancestors()
        .filter(|p| p.file_name().is_some_and(|n| n == "versions"))
        .filter_map(Path::parent)
        .find(|data| marked(data))
        .map(Path::to_path_buf)
        .or_else(|| standalone(program).map(|d| d.join("data")))
}

/// [`data_of`] this process: its environment and its own program.
#[must_use]
pub fn own_data() -> Option<PathBuf> {
    data_of(&|k| std::env::var_os(k), &std::env::current_exe().unwrap_or_default())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn named_or_marked() {
        let t = std::env::temp_dir().join(format!("longshot-portable-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&t);
        let data = t.join("Longshot/data");
        let program = data.join("versions/v1/builds/default/bin/longshot-game");
        std::fs::create_dir_all(program.parent().unwrap()).unwrap();
        let none = |_: &str| None;
        assert_eq!(data_of(&none, &program), None, "no marker: an installed launcher's");
        std::fs::write(t.join("Longshot/.portable"), "").unwrap();
        assert_eq!(data_of(&none, &program), Some(data.clone()));
        assert_eq!(data_of(&none, &t.join("elsewhere/longshot-builder")), None);
        let named = t.join("moved-data");
        let get = |k: &str| (k == DATA_VAR).then(|| named.clone().into_os_string());
        assert_eq!(data_of(&get, &program), Some(named.clone()), "the launcher's word first");
        let relative = |k: &str| (k == DATA_VAR).then(|| OsString::from("data"));
        assert_eq!(data_of(&relative, &program), Some(data), "a relative path names nothing");
        let _ = std::fs::remove_dir_all(&t);
    }

    #[test]
    fn a_marker_beside_the_program_makes_its_folder_portable() {
        let t = std::env::temp_dir().join(format!("totk-portable-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&t);
        let none = |_: &str| None;
        let (program, game) = (t.join("TotK-NS2E.exe"), t.join("builds/default/bin/longshot-game.exe"));
        std::fs::create_dir_all(game.parent().unwrap()).unwrap();
        assert_eq!(data_of(&none, &program), None, "no marker: the per-user folders");
        std::fs::create_dir(t.join(MARKER)).unwrap();
        assert_eq!(data_of(&none, &program), None, "a folder of that name is no marker");
        std::fs::remove_dir(t.join(MARKER)).unwrap();
        std::fs::write(t.join(MARKER), "").unwrap();
        assert_eq!(standalone(&program), Some(t.clone()));
        for p in [&program, &game] {
            assert_eq!(data_of(&none, p), Some(t.join("data")), "{}", p.display());
        }
        assert_eq!(data_of(&none, &t.join("other/longshot-game.exe")), None, "only its own builds");
        let _ = std::fs::remove_dir_all(&t);
    }
}
