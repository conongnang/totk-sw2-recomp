//! The player's saves, brought in from another program and backed up: the Switch 2 Edition reads the files the Switch 1
//! game writes, and emulators, TotK Recomp and a console's save manager keep those same files (docs/user/saves.md;
//! scripts/totk_saves.py does the same from a terminal, and names its backups alike). The source is only read. A save
//! that is here is never written over: it is moved to `profile/save-backups/` first.

use crate::home;
use crate::tree;
use build_core::lock::{ProfileLock, SaveLock};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant, SystemTime};

/// The one user the game plays as: its saves' folder is named after it (host/nn_applet.c).
const USER: &str = "5a3c9e1f0b7d24680000000000000001";
/// How a save file of the game begins.
const MAGIC: [u8; 4] = [4, 3, 2, 1];
/// A whole save is a few megabytes: a folder of more is not one.
const MOST: u64 = 256 << 20;
/// How deep below a chosen folder a save is looked for (an emulator's is six down), and for how long.
const DEPTH: usize = 8;
const LONGEST: Duration = Duration::from_secs(10);
/// How many backups made before an update are kept.
const KEPT: usize = 3;
const BEFORE_UPDATE: &str = "update-";

/// A save slot: its folder's name and when it was last written.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Slot {
    pub name: String,
    pub written: Option<SystemTime>,
}

/// A save found.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Save {
    pub dir: PathBuf,
    /// Whose it is, when a known program's ("" when not).
    pub program: String,
    /// Its slots, the newest first.
    pub slots: Vec<Slot>,
}

impl Save {
    /// Its slots by name and date, for the player.
    pub fn said(&self) -> String {
        let one = |s: &Slot| {
            let n = s.name.trim_start_matches("slot_").trim_start_matches('0');
            let when = s.written.map(|t| build_driver::bug_report::local(t).1).unwrap_or_else(|| "no date".into());
            format!("Slot {}: {when}", if n.is_empty() { "0" } else { n })
        };
        self.slots.iter().map(one).collect::<Vec<_>>().join("\n")
    }
}

/// The save in `dir` itself: a folder with a slot whose progress is this game's. (Other games of the series keep an
/// `option.sav` too: that alone tells nothing.)
fn save_in(dir: &Path) -> Option<Save> {
    use std::io::Read;
    let mut slots = Vec::new();
    for e in std::fs::read_dir(dir).ok()?.flatten() {
        let name = e.file_name().to_string_lossy().into_owned();
        let numbered =
            name.strip_prefix("slot_").is_some_and(|n| n.len() == 2 && n.bytes().all(|b| b.is_ascii_digit()));
        let progress = e.path().join("progress.sav");
        if !numbered || tree::is_link(&e.path()) || tree::is_link(&progress) {
            continue;
        }
        let mut head = [0; 4];
        let read = std::fs::File::open(&progress).and_then(|mut f| f.read_exact(&mut head));
        if read.is_ok() && head == MAGIC {
            slots.push(Slot { name, written: std::fs::metadata(&progress).and_then(|m| m.modified()).ok() });
        }
    }
    slots.sort_by(|a, b| b.written.cmp(&a.written).then(a.name.cmp(&b.name)));
    (!slots.is_empty()).then(|| Save { dir: dir.to_path_buf(), program: String::new(), slots })
}

/// Every save at or below `top`, nearest first. The inside of one is not searched, nor a folder of backups below
/// `top`, nor what a link leads to.
pub fn find(top: &Path) -> Vec<Save> {
    let began = Instant::now();
    let mut found = Vec::new();
    let mut level = vec![top.to_path_buf()];
    for _ in 0..=DEPTH {
        let mut next = Vec::new();
        for d in level {
            if began.elapsed() > LONGEST {
                return found;
            }
            if let Some(s) = save_in(&d) {
                found.push(s);
                continue;
            }
            for e in std::fs::read_dir(&d).into_iter().flatten().flatten() {
                let name = e.file_name().to_string_lossy().into_owned();
                let backups = ["save-backup", "save-backups"].contains(&&*name) || name.starts_with('.');
                if !backups && !tree::is_link(&e.path()) && e.file_type().is_ok_and(|t| t.is_dir()) {
                    next.push(e.path());
                }
            }
        }
        next.sort();
        level = next;
    }
    found
}

/// The saves of the emulators set up for this user, in `roaming` (`%APPDATA%`).
pub fn known(roaming: &Path) -> Vec<Save> {
    let nand = |n| (n, vec!["nand", "user", "save"]);
    let programs = [nand("eden"), nand("citron"), nand("yuzu"), nand("suyu"), nand("sudachi"), nand("torzu")];
    let mut all = Vec::new();
    for (name, below) in programs.into_iter().chain([("Ryujinx", vec!["bis", "user", "save"])]) {
        let top = below.iter().fold(roaming.join(name), |p, b| p.join(b));
        let shown = name[..1].to_uppercase() + &name[1..];
        all.extend(find(&top).into_iter().map(|s| Save { program: shown.clone(), ..s }));
    }
    all
}

/// Where the profile's save is.
pub fn of(profile: &Path) -> PathBuf {
    profile.join("saves").join("save").join(USER)
}

/// Whether the profile has a save.
pub fn has(profile: &Path) -> bool {
    std::fs::read_dir(of(profile)).is_ok_and(|mut e| e.next().is_some())
}

/// Now, as the backups are named.
fn stamp() -> String {
    build_driver::bug_report::local_now().0.replace('-', "").replace('_', "-")
}

/// A folder's name in the profile's `save-backups/` that is not taken.
fn free(profile: &Path, start: &str) -> PathBuf {
    let dir = profile.join("save-backups");
    let name = format!("{start}{}", stamp());
    let named = |n: u32| dir.join(if n == 0 { name.clone() } else { format!("{name}-{n:03}") });
    (0..).map(named).find(|p| std::fs::symlink_metadata(p).is_err()).unwrap_or(dir)
}

/// The save in `from` copied to `to`, which is not there: whole and read back, or not at all.
fn copy(from: &Path, to: &Path) -> Result<(), String> {
    let t = tree::walk(from);
    if let Some(l) = t.links.first() {
        return Err(format!("{} is a link to another place: nothing was copied.", l.display()));
    }
    if t.files.is_empty() || t.files.iter().map(|f| f.1).sum::<u64>() > MOST {
        return Err(format!("{} does not hold a save of this game alone: nothing was copied.", from.display()));
    }
    let put = |f: &Path| -> std::io::Result<()> {
        let at = to.join(f.strip_prefix(from).unwrap_or(f));
        std::fs::create_dir_all(at.parent().unwrap_or(to))?;
        std::fs::copy(f, &at)?;
        // (a read-only file's copy would be one the game can't write)
        let mut p = std::fs::metadata(&at)?.permissions();
        #[expect(clippy::permissions_set_readonly_false, reason = "the player's own new file, in their own folder")]
        p.set_readonly(false);
        std::fs::set_permissions(&at, p)?;
        let w = std::fs::OpenOptions::new().write(true).open(&at)?;
        w.set_modified(std::fs::metadata(f)?.modified()?)?;
        w.sync_all()?;
        if home::equal(f, &at)? { Ok(()) } else { Err(std::io::Error::other("the copy differs from the file")) }
    };
    for (f, _) in &t.files {
        if let Err(e) = put(f) {
            drop_ours(to);
            return Err(format!("{} could not be copied: {e}.", f.display()));
        }
    }
    Ok(())
}

/// A copy this file made, removed.
fn drop_ours(dir: &Path) {
    let t = tree::walk(dir);
    t.files.iter().for_each(|(f, _)| drop(tree::remove_file(dir, f)));
    for d in &t.dirs {
        tree::remove_empty(dir, d);
    }
}

/// The save in `from` made the profile's. The one that was there is moved to the backups: where, or none when there
/// was none. Refused while the game runs, and while a save it had not finished writing waits for its next start.
pub fn bring(profile: &Path, from: &Path) -> Result<Option<PathBuf>, String> {
    let to = of(profile);
    let real = |p: &Path| std::fs::canonicalize(p).unwrap_or_else(|_| p.to_path_buf());
    if home::under(&real(from), &real(&to)) || home::under(&real(&to), &real(from)) {
        return Err("This is the game's own save already.".into());
    }
    if save_in(from).is_none() {
        return Err(format!("There is no save of this game in {}.", from.display()));
    }
    let busy = || "The game is running or being built. Close it, then try again.".to_string();
    let _held = ProfileLock::take(profile).map_err(|e| e.to_string())?.ok_or_else(busy)?;
    let _saves = SaveLock::take(profile).map_err(|e| e.to_string())?.ok_or_else(busy)?;
    let journal = |(f, _): &tree::Sized| f.extension().is_some_and(|e| e == "journal");
    if tree::walk(&profile.join("saves").join("save-work")).files.iter().any(journal) {
        return Err("The game has not finished writing its last save. Start it once, quit it, then try again.".into());
    }
    // (whole beside the backups first: the save that is here moves only once its successor is ready)
    let new = free(profile, ".bringing-");
    copy(from, &new)?;
    let failed = |e: std::io::Error| format!("The save could not be put in place: {e}. The one you had is as it was.");
    let put = || -> std::io::Result<Option<PathBuf>> {
        std::fs::create_dir_all(to.parent().unwrap_or(profile))?;
        let mut old = None;
        if has(profile) {
            let b = free(profile, "import-");
            build_core::fsx::rename(&to, &b).map_err(std::io::Error::other)?;
            old = Some(b);
        } else if to.is_dir() {
            std::fs::remove_dir(&to)?;
        }
        if let Err(e) = build_core::fsx::rename(&new, &to) {
            if let Some(b) = &old {
                let _ = std::fs::rename(b, &to);
            }
            return Err(std::io::Error::other(e));
        }
        Ok(old)
    };
    put().map_err(|e| {
        drop_ours(&new);
        failed(e)
    })
}

/// The files of a save with their sizes and times, by name.
fn state(dir: &Path) -> Vec<(PathBuf, u64, Option<SystemTime>)> {
    let one = |(f, n): tree::Sized| {
        let t = std::fs::metadata(&f).and_then(|m| m.modified()).ok();
        (f.strip_prefix(dir).unwrap_or(&f).to_path_buf(), n, t)
    };
    let mut v: Vec<_> = tree::walk(dir).files.into_iter().map(one).collect();
    v.sort();
    v
}

/// Whether `name` is one this file gives a backup before an update.
fn before_update(name: &str) -> bool {
    let digits = |s: &str, n: usize| s.len() == n && s.bytes().all(|b| b.is_ascii_digit());
    let mut parts = name.strip_prefix(BEFORE_UPDATE).unwrap_or_default().split('-');
    let day = parts.next().is_some_and(|d| digits(d, 8));
    let time = parts.next().is_some_and(|t| digits(t, 6));
    day && time && parts.next().is_none_or(|n| digits(n, 3)) && parts.next().is_none()
}

/// The profile's save copied to the backups before a new version plays it, the last three such copies kept. Where it
/// is; none when there is no save, or the newest copy is that save already.
pub fn back_up(profile: &Path) -> Result<Option<PathBuf>, String> {
    if !has(profile) {
        return Ok(None);
    }
    let dir = profile.join("save-backups");
    let there = || -> Vec<PathBuf> {
        let names = std::fs::read_dir(&dir).into_iter().flatten().flatten().map(|e| e.path());
        let ours =
            |p: &PathBuf| p.file_name().is_some_and(|n| before_update(&n.to_string_lossy())) && !tree::is_link(p);
        let mut v: Vec<_> = names.filter(ours).collect();
        v.sort();
        v
    };
    if there().last().is_some_and(|b| state(b) == state(&of(profile))) {
        return Ok(None);
    }
    let part = free(profile, ".backing-up-");
    copy(&of(profile), &part)?;
    let to = free(profile, BEFORE_UPDATE);
    if let Err(e) = std::fs::rename(&part, &to) {
        drop_ours(&part);
        return Err(format!("The backup could not be put in place: {e}."));
    }
    let all = there();
    all[..all.len().saturating_sub(KEPT)].iter().for_each(|old| drop_ours(old));
    Ok(Some(to))
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::home::tests::{scratch, tree as listed};
    use crate::remove::tests::{names, unlink};
    use crate::tree::tests::lead;

    fn put(p: &Path, bytes: &[u8]) {
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, bytes).unwrap();
    }

    fn slot(save: &Path, n: usize, hours: &str, at: u64) {
        let p = save.join(format!("slot_{n:02}")).join("progress.sav");
        put(&p, &[&MAGIC[..], hours.as_bytes()].concat());
        put(&save.join("option.sav"), &MAGIC);
        let f = std::fs::OpenOptions::new().write(true).open(&p).unwrap();
        f.set_modified(SystemTime::UNIX_EPOCH + Duration::from_secs(1_800_000_000 + at)).unwrap();
    }

    #[test]
    fn saves_are_found_where_programs_keep_them() {
        let d = scratch("saves-find");
        let eden = d.join("eden/nand/user/save/0000000000000000/AB/0100F2C0115B6000");
        slot(&eden, 0, "1", 60);
        slot(&eden, 1, "2", 7200);
        let ryujinx = d.join("Ryujinx/bis/user/save/0000000000000003/0");
        slot(&ryujinx, 4, "3", 0);
        // (another game's save, one cut short, a folder of backups, what a link leads to)
        put(&d.join("eden/nand/user/save/0000000000000000/AB/01007EF00011E000/option.sav"), &MAGIC);
        put(&d.join("yuzu/nand/user/save/0/x/slot_00/progress.sav"), b"no");
        slot(&d.join("eden/nand/user/save/save-backup/20260101-000000"), 0, "old", 0);
        lead(&d.join("yuzu/nand/user/save/way"), &eden);
        let found = known(&d);
        let said: Vec<_> = found.iter().map(|s| (s.program.as_str(), s.dir.clone())).collect();
        assert_eq!(said, [("Eden", eden.clone()), ("Ryujinx", ryujinx)]);
        assert_eq!(found[0].slots.iter().map(|s| s.name.as_str()).collect::<Vec<_>>(), ["slot_01", "slot_00"]);
        let lines = found[0].said();
        assert!(lines.starts_with("Slot 1: 20") && lines.contains("\nSlot 0: 20"), "{lines}");
        assert_eq!(find(&eden).len(), 1, "the save's folder itself");
        unlink(&d);
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_save_is_brought_whole_with_the_old_one_backed_up() {
        let d = scratch("saves-bring");
        let (from, profile) = (d.join("other"), d.join("profile é"));
        slot(&from, 0, "theirs", 0);
        put(&from.join("album/1.jpg"), b"picture");
        let source = listed(&from);
        assert_eq!(bring(&profile, &from).unwrap(), None, "no save was here");
        assert_eq!(names(&of(&profile)), ["album/1.jpg", "option.sav", "slot_00/progress.sav"]);
        assert_eq!(state(&of(&profile)), state(&from));
        // (the save here has a slot the new one has not: replaced whole, and all of it in the backup)
        slot(&of(&profile), 3, "mine", 0);
        let mine = names(&of(&profile));
        let backup = bring(&profile, &from).unwrap().expect("a backup");
        assert!(backup.starts_with(profile.join("save-backups")));
        assert_eq!(names(&backup), mine);
        assert_eq!(state(&of(&profile)), state(&from));
        // (and back again, from the backup)
        bring(&profile, &backup).unwrap().unwrap();
        assert_eq!(names(&of(&profile)), mine);
        assert!(backup.is_dir());
        assert_eq!(listed(&from), source);
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_save_that_can_t_be_brought_changes_nothing() {
        let d = scratch("saves-refused");
        let (from, profile) = (d.join("other"), d.join("profile"));
        slot(&from, 0, "theirs", 0);
        slot(&of(&profile), 1, "mine", 0);
        put(&d.join("empty/x.txt"), b"x");
        let before = names(&d);
        let refused = |from: &Path, word: &str| {
            let why = bring(&profile, from).unwrap_err();
            assert!(why.contains(word), "{why}");
            assert_eq!(names(&d), before);
        };
        refused(&d.join("empty"), "no save");
        refused(&of(&profile), "own save already");
        let held = ProfileLock::take(&profile).unwrap().unwrap();
        refused(&from, "running");
        drop(held);
        lead(&from.join("album"), &d.join("empty"));
        refused(&from, "link");
        unlink(&d);
        put(&profile.join("saves/save-work/x.journal"), b"E");
        assert!(bring(&profile, &from).unwrap_err().contains("finished"));
        std::fs::remove_dir_all(profile.join("saves/save-work")).unwrap();
        // (a file of the source another program holds: Windows shares it with no one)
        #[cfg(windows)]
        {
            use std::os::windows::fs::OpenOptionsExt;
            let held = std::fs::OpenOptions::new().read(true).share_mode(0).open(from.join("option.sav")).unwrap();
            refused(&from, "could not be copied");
            drop(held);
        }
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn an_update_s_backups_are_the_last_three_and_no_other_folder_goes() {
        let d = scratch("saves-update");
        let profile = d.join("profile");
        assert_eq!(back_up(&profile).unwrap(), None, "nothing to keep");
        assert!(!profile.exists());
        let kept = profile.join("save-backups");
        for name in ["import-20260101-000000", "update-20260101-000000 mine", "update-20260101-000001"] {
            put(&kept.join(name).join("option.sav"), &MAGIC);
        }
        put(&d.join("other/x"), b"x");
        lead(&kept.join("update-20250101-000000"), &d.join("other"));
        let mut made = Vec::new();
        for n in 0..4 {
            slot(&of(&profile), 0, "hours", n);
            made.push(back_up(&profile).unwrap().expect("a new save"));
            assert_eq!(back_up(&profile).unwrap(), None, "the same save");
        }
        assert_eq!(state(&made[3]), state(&of(&profile)));
        assert!(!made[0].exists() && made[1..].iter().all(|b| b.is_dir()));
        assert!(!kept.join("update-20260101-000001").exists());
        for name in ["import-20260101-000000", "update-20260101-000000 mine"] {
            assert!(kept.join(name).join("option.sav").is_file());
        }
        assert!(d.join("other/x").is_file());
        unlink(&d);
        let _ = std::fs::remove_dir_all(&d);
    }
}
