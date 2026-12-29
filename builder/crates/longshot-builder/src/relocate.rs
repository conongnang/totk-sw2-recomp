//! The game moved to another folder or drive, from the setup options: copied, every copy read back against its file, the
//! copy made the one that is played, and only then the old one removed, file by file. Until the switch the old folder is
//! only read; whatever stops the move before it takes the copy away again and leaves the old game as it was.
//!
//! What moves is what the game's folder has of the game (`builds/`, `profile/`, the program and the setup's files, and a
//! portable game's `cache/` and `data/`). Other files stay, the player's copy of the game among them: the profile then
//! names it by its whole path.

use crate::home;
use crate::remove::{self, Where};
use crate::tree::{self, Tree};
use build_driver::play::{self, Profile};
use std::path::{Path, PathBuf};
use std::time::SystemTime;

/// Room left free on the drive the game moves to.
const SPARE: u64 = 1 << 30;

/// What a move takes, nothing done yet.
#[derive(Debug)]
pub struct Plan {
    home: PathBuf,
    to: PathBuf,
    /// The files, the program last: no copy starts before it is whole.
    files: Vec<tree::Sized>,
    dirs: Vec<PathBuf>,
    /// The builder's work folders for the game where it was: of no use in another place.
    works: Tree,
    cache: Option<PathBuf>,
    whole: remove::Plan,
}

impl Plan {
    /// The bytes to copy.
    pub fn bytes(&self) -> u64 {
        self.files.iter().map(|f| f.1).sum()
    }
}

/// What a move left behind in the old folder of what it copied (the program that runs).
#[derive(Debug, Default)]
pub struct Moved {
    pub left: Vec<PathBuf>,
}

/// What moving the game of `w` to `to` takes.
pub fn plan(w: &Where, to: &Path) -> Result<Plan, String> {
    let whole = remove::plan(w)?;
    let home = &w.home;
    if !to.is_absolute() || to.parent().is_none() {
        return Err("Choose a folder on the drive, not the drive itself.".into());
    }
    if home::under(to, home) || home::under(home, to) {
        return Err("The new folder can't be in the game's folder, nor the game's folder in it.".into());
    }
    let empty = std::fs::read_dir(to).map_or(!to.exists(), |mut e| e.next().is_none());
    if tree::is_link(to) || !empty {
        return Err(format!("{} is not empty. Choose an empty folder, or a new one.", to.display()));
    }
    let mut t = Tree::default();
    let portable = home.join(build_core::portable::MARKER).is_file();
    for name in [play::BUILDS, "profile"].into_iter().chain(["cache", "data"].into_iter().filter(|_| portable)) {
        t.add(tree::walk(&home.join(name)));
    }
    for name in [home::OPTIONS, home::ICON, build_core::portable::MARKER, home::program_name()] {
        t.add(tree::walk(&home.join(name)));
    }
    t.add(remove::libs(home));
    // (what a link leads to would be lost to the copy)
    if let Some(l) = t.links.first() {
        return Err(format!("{} is a link to another folder, which a move can't take along.", l.display()));
    }
    let work = home.join("cache").join("work");
    t.files.retain(|(f, _)| !f.starts_with(&work) && !remove::is_lock(f));
    let cache = w.cache.clone().filter(|c| !tree::is_link(c));
    let mut works = Tree::default();
    if let Some(c) = &cache {
        remove::works(c, home).0.iter().for_each(|d| works.add(tree::walk(d)));
    }
    Ok(Plan { home: home.clone(), to: to.to_path_buf(), files: t.files, dirs: t.dirs, works, cache, whole })
}

/// Files and folders a move made, to take away again.
#[derive(Default)]
struct Made {
    files: Vec<PathBuf>,
    dirs: Vec<PathBuf>,
}

impl Made {
    /// `dir` made, each folder on the way noted.
    fn dir(&mut self, dir: &Path) -> std::io::Result<()> {
        let missing: Vec<_> = dir.ancestors().take_while(|d| !d.exists()).map(Path::to_path_buf).collect();
        for d in missing.into_iter().rev() {
            std::fs::create_dir(&d)?;
            self.dirs.push(d);
        }
        Ok(())
    }

    fn undo(&self) {
        for f in &self.files {
            let _ = std::fs::remove_file(f);
        }
        for d in self.dirs.iter().rev() {
            let _ = std::fs::remove_dir(d);
        }
    }
}

/// A file's size and time, to tell one that changed since it was copied.
fn seen(p: &Path) -> Option<(u64, SystemTime)> {
    std::fs::symlink_metadata(p).ok().and_then(|m| Some((m.len(), m.modified().ok()?)))
}

/// `from` copied to `to`, which is not there, with its time, and read back. `flush`: on the drive before it counts.
fn copy(from: &Path, to: &Path, flush: bool) -> std::io::Result<()> {
    if to.exists() {
        return Err(std::io::Error::other("a file of that name is there"));
    }
    std::fs::copy(from, to)?;
    // (a read-only file's copy is one too, and can't be opened to write)
    if let Ok(f) = std::fs::OpenOptions::new().write(true).open(to) {
        f.set_modified(std::fs::metadata(from)?.modified()?)?;
        if flush {
            f.sync_all()?;
        }
    }
    if home::equal(from, to)? { Ok(()) } else { Err(std::io::Error::other("the copy differs from the file")) }
}

/// The profile copied from `old` to `new`, whose game file it still names: by its whole path when it was named from
/// the old folder.
fn repoint(old: &Path, new: &Path) -> Result<(), String> {
    let Some(mut p) = Profile::read(new).map_err(|e| e.to_string())? else { return Ok(()) };
    if let Some(g) = p.game.as_ref().filter(|g| g.is_relative()) {
        // (its `..` taken as folders of `old`: Linux would keep them after the old profile, which goes with the move)
        let mut at = std::path::absolute(old).map_err(|e| e.to_string())?;
        for c in g.components() {
            match c {
                std::path::Component::ParentDir => drop(at.pop()),
                std::path::Component::CurDir => {}
                c => at.push(c),
            }
        }
        p.game = Some(at);
        p.write(new).map_err(|e| e.to_string())?;
    }
    Ok(())
}

/// `plan` carried out. `copied`: told the bytes copied and checked so far. `switch` makes the copy the game that is
/// played, once it is whole and checked: an error of it is the move's, and the old game stays.
pub fn relocate(
    plan: &Plan,
    copied: &dyn Fn(u64),
    switch: impl FnOnce() -> Result<(), String>,
) -> Result<Moved, String> {
    let held = remove::hold(&plan.whole)?;
    let need = plan.bytes() + SPARE;
    let free = game_files::disk::free_bytes(&game_files::disk::existing_parent(&plan.to));
    if let Some(free) = free.filter(|f| *f < need) {
        let gb = |b: u64| b as f64 / 1e9;
        return Err(format!("The move needs {:.1} GB there, and {:.1} GB are free.", gb(need), gb(free)));
    }
    let mut made = Made::default();
    let stays = |made: &Made, why: String| {
        made.undo();
        Err(format!("{why} The game stays in {}, as it was.", plan.home.display()))
    };
    let cache = plan.home.join("cache");
    let mut there = Vec::new();
    let mut so_far = 0;
    for (from, bytes) in &plan.files {
        let rel = from.strip_prefix(&plan.home).unwrap_or(from);
        let to = plan.to.join(rel);
        let was = seen(from);
        let put = made.dir(to.parent().unwrap_or(&plan.to)).and_then(|()| {
            // (noted first: a copy cut short is taken away too, and a file that was there never is)
            if !to.exists() {
                made.files.push(to.clone());
            }
            copy(from, &to, !from.starts_with(&cache))
        });
        if let Err(e) = put {
            return stays(&made, format!("{} could not be copied: {e}.", rel.display()));
        }
        there.push((from, was));
        so_far += bytes;
        copied(so_far);
    }
    let profile = |d: &Path| play::default_profile(d);
    let noted = || {
        let mut builds = plan.whole.builds().iter();
        builds.try_for_each(|b| {
            build_driver::folder::note_copied(b, &plan.to.join(b.strip_prefix(&plan.home).unwrap_or(b)))
        })
    };
    let ready = repoint(&profile(&plan.home), &profile(&plan.to)).and_then(|()| noted());
    if let Err(why) = ready.and_then(|()| switch()) {
        return stays(&made, why);
    }
    // the copy is the game now: the old one goes, but for a file that is not the one copied any more
    let mut done = Moved::default();
    for (f, was) in there {
        if was.is_none() || seen(f) != was || tree::remove_file(&plan.home, f).is_err() {
            done.left.push(f.clone());
        }
    }
    drop(held);
    for d in plan.dirs.iter().filter(|d| plan.whole.locked(d)) {
        for l in remove::LOCKS {
            let _ = tree::remove_file(&plan.home, &d.join(l));
        }
    }
    if let Some(c) = &plan.cache {
        for (f, _) in &plan.works.files {
            let _ = tree::remove_file(c, f);
        }
        for d in &plan.works.dirs {
            tree::remove_empty(c, d);
        }
    }
    for d in plan.dirs.iter().chain([&plan.home]) {
        tree::remove_empty(&plan.home, d);
    }
    Ok(done)
}

/// The old folder's program, which ran during the move and so could not be removed by it: removed by the one that runs
/// from the new place (`program`), when it is that same program and no game is there any more. Whether it is settled.
pub fn tidy(old: &Path, program: &Path) -> bool {
    let dir = old.parent().unwrap_or(old);
    let ours = old.file_name().is_some_and(|n| n == home::program_name())
        && !home::same(old, program)
        && !home::is_home(dir)
        && home::equal(old, program).unwrap_or(false);
    if !ours {
        return true;
    }
    let gone = tree::remove_file(dir, old).is_ok();
    if gone {
        tree::remove_empty(dir, dir);
    }
    gone
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::home::tests::{scratch, tree as listed};
    use crate::remove::tests::{made, names, of, unlink};
    use crate::tree::tests::lead;

    fn ok() -> Result<(), String> {
        Ok(())
    }

    /// The files under `d` with their bytes, the locks' aside.
    fn whole(d: &Path) -> Vec<(PathBuf, Vec<u8>)> {
        let mut v = listed(d);
        v.retain(|(p, _)| !remove::is_lock(p));
        v
    }

    #[test]
    fn the_game_moves_whole_and_other_files_stay() {
        let d = scratch("move");
        let (home, cache, to) = (d.join("game"), d.join("cache"), d.join("new é/TotK"));
        made(&home, &cache);
        Profile { game: Some("../game.nup".into()), ..Profile::default() }.write(&home.join("profile")).unwrap();
        std::fs::write(home.join("builds/default/data/image.bin"), "player").unwrap();
        let mut before = names(&home);
        let p = plan(&of(&home, &cache), &to).unwrap();
        let told = std::cell::RefCell::new(Vec::new());
        let moved = relocate(&p, &|n| told.borrow_mut().push(n), ok).unwrap();
        assert!(told.borrow().is_sorted() && told.borrow().last() == Some(&p.bytes()), "{told:?}");
        assert!(moved.left.is_empty());
        assert_eq!(names(&home), ["game.nup", "photo.jpg"]);
        before.retain(|n| n != "game.nup" && n != "photo.jpg");
        assert_eq!(names(&to), before);
        let read = Profile::read(&to.join("profile")).unwrap().unwrap();
        assert_eq!(read.game, Some(home.join("game.nup")));
        let build = to.join("builds/default");
        assert!(build_driver::folder::ours(&build, &build.join("longshot-game.exe")));
        assert!(!build_driver::folder::ours(&build, &build.join("data/image.bin")), "the player's own there before");
        assert!(!cache.join("work/default-1").exists() && cache.join("store/compile/v1/objects/aa").is_file());
        // (and is a game that can be removed there: a copy's files are still the build's)
        let again = remove::plan(&of(&to, &cache)).unwrap();
        remove::remove(&again, false, remove::hold(&again).unwrap());
        assert!(!to.join("builds/default/longshot-game.exe").exists());
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_portable_game_takes_its_cache_along() {
        let d = scratch("move-portable");
        let home = d.join("game");
        made(&home, &home.join("cache"));
        std::fs::write(home.join(build_core::portable::MARKER), "").unwrap();
        let p = plan(&of(&home, &home.join("cache")), &d.join("new")).unwrap();
        relocate(&p, &|_| {}, ok).unwrap();
        assert_eq!(names(&home), ["game.nup", "photo.jpg"]);
        let there = names(&d.join("new"));
        assert!(there.contains(&"cache/store/compile/v1/objects/aa".to_string()));
        assert!(!there.iter().any(|n| n.starts_with("cache/work")), "{there:?}");
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_move_that_fails_leaves_the_old_game_and_nothing_new() {
        let d = scratch("move-fails");
        let (home, cache, to) = (d.join("game"), d.join("cache"), d.join("new/game"));
        made(&home, &cache);
        let before = whole(&d);
        // (at the switch, with everything copied)
        let p = plan(&of(&home, &cache), &to).unwrap();
        let why = relocate(&p, &|_| {}, || {
            assert!(play::default_profile(&to).join(play::PROFILE_FILE).is_file());
            Err("no".into())
        });
        assert!(why.unwrap_err().contains("stays in"));
        assert_eq!(whole(&d), before);
        assert!(!d.join("new").exists());
        // (in the copying: a file that went meanwhile)
        let p = plan(&of(&home, &cache), &to).unwrap();
        let gone = home.join("profile/saves/save/u/slot_00/progress.sav");
        std::fs::remove_file(&gone).unwrap();
        assert!(relocate(&p, &|_| {}, || panic!("not whole")).is_err());
        assert!(!d.join("new").exists());
        std::fs::write(&gone, "hours").unwrap();
        // (a file that came into the new folder meanwhile is neither written over nor taken away)
        let p = plan(&of(&home, &cache), &to).unwrap();
        std::fs::create_dir_all(to.join("profile")).unwrap();
        std::fs::write(to.join("profile/profile.json"), "another's").unwrap();
        assert!(relocate(&p, &|_| {}, || panic!("not whole")).is_err());
        assert_eq!(names(&to), ["profile/profile.json"]);
        std::fs::remove_dir_all(d.join("new")).unwrap();
        // (while it runs)
        let p = plan(&of(&home, &cache), &to).unwrap();
        let held = build_core::lock::ProfileLock::take(&home.join("profile")).unwrap().unwrap();
        assert!(relocate(&p, &|_| {}, || panic!("held")).is_err());
        drop(held);
        assert_eq!(whole(&d), before);
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_file_changed_after_it_was_copied_stays() {
        let d = scratch("move-changed");
        let (home, cache, to) = (d.join("game"), d.join("cache"), d.join("new"));
        made(&home, &cache);
        let p = plan(&of(&home, &cache), &to).unwrap();
        let save = home.join("profile/saves/save/u/slot_00/progress.sav");
        let moved = relocate(&p, &|_| {}, || std::fs::write(&save, "more hours").map_err(|e| e.to_string())).unwrap();
        assert_eq!(moved.left, [p.files.iter().find(|f| f.0.ends_with("progress.sav")).unwrap().0.clone()]);
        assert_eq!(std::fs::read_to_string(&save).unwrap(), "more hours");
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_folder_that_can_t_take_it_and_a_link_are_refused() {
        let d = scratch("move-refused");
        let (home, cache) = (d.join("game"), d.join("cache"));
        made(&home, &cache);
        std::fs::create_dir_all(d.join("full")).unwrap();
        std::fs::write(d.join("full/x"), "x").unwrap();
        std::fs::create_dir_all(d.join("empty")).unwrap();
        lead(&d.join("way"), &d.join("empty"));
        let root = d.ancestors().last().unwrap().to_path_buf();
        for to in [d.join("full"), home.join("in"), d.clone(), home.clone(), d.join("way"), "game".into(), root] {
            assert!(plan(&of(&home, &cache), &to).is_err(), "{}", to.display());
        }
        assert!(plan(&of(&home, &cache), &d.join("empty")).is_ok());
        lead(&home.join("profile/linked"), &d.join("full"));
        assert!(plan(&of(&home, &cache), &d.join("empty")).unwrap_err().contains("link"));
        unlink(&d);
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn the_old_program_goes_only_when_it_is_the_same_and_no_game_is_there() {
        let d = scratch("move-tidy");
        let (old, new) = (d.join("old").join(home::program_name()), d.join("new").join(home::program_name()));
        for (p, text) in [(&old, "program"), (&new, "program")] {
            std::fs::create_dir_all(p.parent().unwrap()).unwrap();
            std::fs::write(p, text).unwrap();
        }
        std::fs::write(&old, "another").unwrap();
        assert!(tidy(&old, &new) && old.is_file(), "not the same");
        std::fs::write(&old, "program").unwrap();
        assert!(tidy(&new, &new) && new.is_file(), "itself");
        std::fs::create_dir_all(d.join("old/profile")).unwrap();
        std::fs::write(d.join("old/profile/profile.json"), "{}").unwrap();
        assert!(tidy(&old, &new) && old.is_file(), "a game is there");
        std::fs::remove_dir_all(d.join("old/profile")).unwrap();
        assert!(tidy(&old, &new) && !d.join("old").exists());
        assert!(tidy(&old, &new), "gone already");
        let _ = std::fs::remove_dir_all(&d);
    }
}
