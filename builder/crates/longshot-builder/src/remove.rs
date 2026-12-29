//! The game removed, from the setup options: a list first ([`plan`]), then, once the player accepted it, file by file
//! ([`remove`]). What goes is what the builder made, by its own records: each file the build's note names in
//! `builds/<build>/`, what the game wrote for itself there (caches, logs), the builder's cache, the setup's own files and
//! shortcuts. The profile (saves, settings, mods) stays unless the player asked for that too, twice. Any other file stays
//! and is named; a folder goes only once it is empty; a link is never gone through (tree.rs).
//!
//! Refused whole: a drive's root, a folder of Windows' or one the player's own folders are in, a folder no build's record
//! says is ours, a launcher's installation, a game that runs or is being built.

use crate::home;
use crate::tree::{self, Tree};
use build_core::lock::{self, GameLock, ProfileLock, SaveLock};
use build_core::shell::{self, Known};
use build_driver::folder::{self, Record};
use build_driver::{layout, play};
use std::path::{Path, PathBuf};

/// What the game writes for itself in a build's folder, by name: made again by any play.
const GAME_MADE: [&str; 8] =
    ["cache", "modcache", "logs", "diagnostics", "bug-reports", "perf_pending", "perf_sent", "longshot_perf.ini"];
/// What of a build's folder is the player's: with the saves.
const PLAYERS: [&str; 10] = [
    "config",
    "user",
    "mods",
    "settings.toml",
    "longshot_options.ini",
    "totk_ns2e_env.txt",
    "longshot_env.txt",
    "mouse_sens.txt",
    "saves-moved.txt",
    "settings.toml.unreadable",
];

/// Where things are, each a test's to name.
#[derive(Clone, Debug)]
pub struct Where {
    /// The game's folder.
    pub home: PathBuf,
    /// The builder's cache, when it is the setup's to empty.
    pub cache: Option<PathBuf>,
    /// The setup's remembered choices.
    pub kept: Option<PathBuf>,
    /// The player's own folders and Windows': none of them is a game's folder, nor any folder they are in.
    pub places: Vec<PathBuf>,
}

impl Where {
    /// Of the game in `home` on this PC.
    pub fn here(home: &Path) -> Where {
        let cache = layout::cache_root(build_driver::env_os);
        // (a cache a variable names is a developer's or a launcher's: not touched)
        let own = home::same(&cache, &home.join("cache"));
        let user = layout::cache_root(|k| if k == "LONGSHOT_CACHE" { None } else { build_driver::env_os(k) });
        let named = ["USERPROFILE", "HOME", "APPDATA", "LOCALAPPDATA", "PUBLIC", "SystemRoot", "ProgramData"]
            .into_iter()
            .chain(["ProgramFiles", "ProgramFiles(x86)", "ProgramW6432", "OneDrive"])
            .filter_map(std::env::var_os)
            .filter(|v| !v.is_empty())
            .map(PathBuf::from);
        let known = [Known::Desktop, Known::Downloads, Known::Documents, Known::Programs].map(shell::known);
        Where {
            home: home.to_path_buf(),
            cache: (own || home::same(&cache, &user)).then_some(cache),
            kept: crate::kept::place_here(home),
            places: named.chain(known.into_iter().flatten()).chain([std::env::temp_dir()]).collect(),
        }
    }
}

/// Files that go together: under one folder, which no link may lead out of.
#[derive(Clone, Debug)]
pub struct Group {
    /// What they are, for the player.
    pub what: &'static str,
    root: PathBuf,
    /// The files, and the folders to go once empty.
    pub tree: Tree,
}

impl Group {
    fn new(what: &'static str, root: &Path, tree: Tree) -> Group {
        Group { what, root: root.to_path_buf(), tree }
    }

    /// Its files' bytes.
    pub fn bytes(&self) -> u64 {
        self.tree.files.iter().map(|f| f.1).sum()
    }
}

/// What would go, nothing done yet.
#[derive(Debug)]
pub struct Plan {
    home: PathBuf,
    /// What goes.
    pub goes: Vec<Group>,
    /// The player's: saves, settings and mods, which go only when asked.
    pub players: Vec<Group>,
    /// The profile.
    pub profile: PathBuf,
    builds: Vec<PathBuf>,
}

impl Plan {
    /// The folders of its builds.
    pub fn builds(&self) -> &[PathBuf] {
        &self.builds
    }

    /// Whether `dir` holds a lock's file while the game is held.
    pub fn locked(&self, dir: &Path) -> bool {
        self.profile == dir || self.builds.iter().any(|b| b == dir)
    }

    /// The bytes of what goes, and of the player's.
    pub fn bytes(&self) -> (u64, u64) {
        let of = |g: &[Group]| g.iter().map(Group::bytes).sum();
        (of(&self.goes), of(&self.players))
    }
}

/// Why `home` is not a folder the setup may empty.
fn refused(w: &Where) -> Option<String> {
    let home = &w.home;
    let at = home.display();
    if !home.is_absolute() || home.parent().is_none() {
        return Some(format!("{at} is a whole drive: nothing is removed there."));
    }
    if tree::is_link(home) {
        return Some(format!("{at} is a link to another folder: nothing is removed through it."));
    }
    if w.places.iter().any(|p| p.as_os_str().is_empty() || home::under(p, home)) {
        return Some(format!("{at} is one of your own folders or Windows': nothing is removed there."));
    }
    if home.join("launcher-instance.json").exists() {
        return Some(format!("The game in {at} was installed by a launcher: remove it there."));
    }
    None
}

/// The files `out`'s note names that are there as the build put them: one the player changed or replaced since is
/// theirs, and stays.
fn noted(out: &Path) -> Tree {
    let mut t = Tree::default();
    let (files, _) = folder::noted(out);
    let ours = folder::ours_of(out, files.iter().map(|n| out.join(&n.rel)));
    // (a copy of the game's folder has other file ids: its bytes tell then)
    let as_built = |n: &folder::Noted, p: &Path| {
        n.sha256.is_some() && build_driver::sha256_file(p).ok().map(|(sha, _)| sha) == n.sha256
    };
    let kept = files.iter().zip(ours).filter(|(n, (p, same))| *same || as_built(n, p)).map(|(n, _)| n.rel.clone());
    let own = [folder::INSTALLED_NOTE, "cheat_code.txt"].map(String::from);
    for rel in kept.chain(own) {
        let p = out.join(&rel);
        // (`cheat_code.txt` is the build's by its first line: no note names it)
        if rel == "cheat_code.txt" && !std::fs::read_to_string(&p).is_ok_and(|s| s.starts_with("# cheat_code.txt ")) {
            continue;
        }
        if let Ok(m) = std::fs::symlink_metadata(&p)
            && m.is_file()
            && tree::plain(out, &p)
        {
            t.files.push((p.clone(), m.len()));
        }
        // (the folders its name goes through, to go when empty)
        let up = p.ancestors().skip(1).take_while(|a| *a != out && a.starts_with(out)).map(Path::to_path_buf);
        t.dirs.extend(up);
    }
    t.dirs.sort_by_key(|d| std::cmp::Reverse(d.components().count()));
    t.dirs.dedup();
    t
}

/// The builds of `home`: each folder of `builds/` that has a build's record, and no other.
fn builds(home: &Path) -> Vec<PathBuf> {
    let dir = home.join(play::BUILDS);
    if tree::is_link(&dir) {
        return Vec::new();
    }
    let all = std::fs::read_dir(&dir).into_iter().flatten().flatten().map(|e| e.path());
    let mut v: Vec<_> = all.filter(|b| !tree::is_link(b) && b.is_dir() && Record::read(b).is_ok()).collect();
    v.sort();
    v
}

/// The builder's cache's folders, by name (build_driver::storage); its `mods/` is the player's.
const CACHE: [&str; 11] = [
    "store/compile",
    "store/lifts",
    "store",
    "shaders",
    "shader-store",
    "pipeline_states",
    "runtimes",
    "tools",
    "sources",
    "work",
    ".pruned",
];

/// The work folders in `cache` of builds of the game in `home`, and whether one is of a game in another folder.
pub fn works(cache: &Path, home: &Path) -> (Vec<PathBuf>, bool) {
    let (mut mine, mut others) = (Vec::new(), false);
    if !tree::plain(cache, &cache.join("work")) {
        return (mine, others);
    }
    let all = std::fs::read_dir(cache.join("work")).into_iter().flatten().flatten().map(|e| e.path());
    for w in all.filter(|w| !tree::is_link(w) && w.is_dir()) {
        let note = std::fs::read_to_string(w.join(layout::GAME_NOTE)).unwrap_or_default();
        let out = PathBuf::from(note.trim());
        if !out.as_os_str().is_empty() && home::under(&out, home) {
            mine.push(w);
        } else if Record::read(&out).is_ok() {
            others = true;
        }
    }
    (mine, others)
}

/// What of the cache at `cache` goes with the game in `home`: all of the builder's, or, when it keeps files of a game in
/// another folder too, this one's work folders alone. An error while a build runs in it.
fn of_cache(cache: &Path, home: &Path) -> Result<Tree, String> {
    let mut t = Tree::default();
    let (mine, others) = works(cache, home);
    for w in &mine {
        let held = std::fs::File::open(w.join(lock::FILE)).is_ok_and(|f| f.try_lock_shared().is_err());
        if held {
            return Err("The game is being built. Close it first.".into());
        }
    }
    if others {
        mine.iter().for_each(|w| t.add(tree::walk(w)));
        return Ok(t);
    }
    for name in CACHE {
        let p = cache.join(name);
        // (`store/` itself: only once it is empty)
        if name == "store" {
            t.dirs.push(p);
        } else if tree::plain(cache, &p) {
            t.add(tree::walk(&p));
        }
    }
    t.dirs.push(cache.to_path_buf());
    Ok(t)
}

/// The cache in the game's own folder emptied of the builder's files, which are kept elsewhere from now on. What could
/// not go stays, and so does what is not the builder's.
pub fn empty_cache(cache: &Path, home: &Path) {
    let Ok(t) = of_cache(cache, home) else { return };
    for (f, _) in &t.files {
        let _ = tree::remove_file(cache, f);
    }
    for d in &t.dirs {
        tree::remove_empty(cache, d);
    }
}

/// What removing the game in `w` takes away and what it leaves.
pub fn plan(w: &Where) -> Result<Plan, String> {
    if let Some(why) = refused(w) {
        return Err(why);
    }
    let home = &w.home;
    let builds = builds(home);
    if builds.is_empty() {
        return Err(format!("No game built by TotK NS2E is in {}: nothing is removed.", home.display()));
    }
    let profile = home.join("profile");
    let mut p = Plan {
        home: home.clone(),
        goes: Vec::new(),
        players: Vec::new(),
        profile: profile.clone(),
        builds: builds.clone(),
    };
    let (mut game, mut own, mut players) = (Tree::default(), Tree::default(), Tree::default());
    for b in &builds {
        game.add(noted(b));
        for (names, into) in [(&GAME_MADE[..], &mut own), (&PLAYERS[..], &mut players)] {
            names.iter().for_each(|n| into.add(tree::walk(&b.join(n))));
        }
        if folder::romfs_made_here(b) {
            game.add(tree::walk(&b.join("romfs")));
        }
    }
    p.goes.push(Group::new("The built game", home, game));
    p.goes.push(Group::new("Its logs and caches", home, own));
    if let Some(cache) = w.cache.as_deref().filter(|c| !tree::is_link(c)) {
        p.goes.push(Group::new("The builder's files", cache, of_cache(cache, home)?));
        if home::under(cache, home) {
            p.players.push(Group::new("Mods", cache, tree::walk(&cache.join("mods"))));
        }
    }
    let mut setup = Tree::default();
    let marker = home.join(build_core::portable::MARKER);
    for f in [home.join(home::OPTIONS), home.join(home::ICON), marker].into_iter().filter(|f| f.is_file()) {
        setup.add(tree::walk(&f));
    }
    setup.add(tree::walk(&home.join(home::program_name())));
    setup.add(libs(home));
    p.goes.push(Group::new("The program", home, setup));
    // (the remembered choices: this game's alone)
    if let Some(k) = w.kept.as_deref().filter(|k| k.is_file())
        && (home::under(k, home) || crate::kept::Kept::read_from(k).folder.is_some_and(|f| home::same(&f, home)))
    {
        let root = k.parent().unwrap_or(k);
        p.goes.push(Group::new("The setup's choices", root, tree::walk(k)));
    }
    players.add(tree::walk(&profile));
    if home.join(build_core::portable::MARKER).is_file() {
        let mut data = tree::walk(&home.join("data"));
        data.files.retain(|(f, _)| w.kept.as_ref() != Some(f));
        players.add(data);
    }
    p.players.push(Group::new("Saves, settings and mods", home, players));
    Ok(p)
}

/// The libraries the setup put beside the program in `home`, and their folder; not a file of another name in it.
pub fn libs(home: &Path) -> Tree {
    use build_core::x11_libs::{BESIDE, FILES, LICENCES};
    let mut t = tree::walk(&home.join(BESIDE));
    t.files.retain(|(f, _)| f.file_name().is_some_and(|n| FILES.iter().chain([&LICENCES]).any(|l| n == *l)));
    t
}

/// What [`remove`] did.
#[derive(Debug, Default)]
pub struct Removed {
    /// The bytes that went.
    pub bytes: u64,
    /// What it could not remove (a file in use, the program that runs).
    pub left: Vec<PathBuf>,
}

/// The locks' files: held while the game goes, so not copied, and removed last.
pub const LOCKS: [&str; 4] = [lock::GAME_FILE, lock::PROFILE_FILE, lock::PROFILE_PID_FILE, lock::SAVE_FILE];

/// Whether `p` is a lock's file.
pub fn is_lock(p: &Path) -> bool {
    p.file_name().is_some_and(|n| LOCKS.iter().any(|l| n == *l))
}

/// The game held: none of it runs, is built or has a save changed until this is dropped.
#[derive(Debug)]
pub struct Held {
    _profile: Option<(ProfileLock, SaveLock)>,
    _builds: Vec<GameLock>,
}

/// The game of `plan` held.
pub fn hold(plan: &Plan) -> Result<Held, String> {
    let busy = || "The game is running or being built. Close it, then try again.".to_string();
    let profile = if plan.profile.is_dir() && tree::plain(&plan.home, &plan.profile) {
        let p = ProfileLock::take(&plan.profile).map_err(|e| e.to_string())?.ok_or_else(busy)?;
        Some((p, SaveLock::take(&plan.profile).map_err(|e| e.to_string())?.ok_or_else(busy)?))
    } else {
        None
    };
    let builds = plan.builds.iter().map(|b| GameLock::take(b).map_err(|_| busy())).collect::<Result<_, _>>()?;
    Ok(Held { _profile: profile, _builds: builds })
}

/// `plan` carried out, its game `held` ([`hold`]); the player's own with `players` alone. The record of a build goes
/// after everything else of it, so a removal stopped part way is known for ours and can be done again.
pub fn remove(plan: &Plan, players: bool, held: Held) -> Removed {
    let mut done = Removed::default();
    let groups: Vec<&Group> = plan.goes.iter().chain(plan.players.iter().filter(|_| players)).collect();
    let mut late: Vec<(PathBuf, PathBuf)> = Vec::new();
    for g in &groups {
        for (f, bytes) in &g.tree.files {
            if is_lock(f) {
                continue;
            }
            match tree::remove_file(&g.root, f) {
                Ok(()) => done.bytes += bytes,
                Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
                Err(_) => done.left.push(f.clone()),
            }
        }
    }
    for b in &plan.builds {
        for name in folder::RECORD_FILES {
            late.push((plan.home.clone(), b.join(name)));
        }
        late.push((plan.home.clone(), b.join(lock::GAME_FILE)));
    }
    if players {
        late.extend(LOCKS.map(|l| (plan.home.clone(), plan.profile.join(l))));
    }
    drop(held);
    for (root, f) in late {
        let _ = tree::remove_file(&root, &f);
    }
    for g in &groups {
        for d in &g.tree.dirs {
            tree::remove_empty(&g.root, d);
        }
    }
    // (the player's folders that hold nothing)
    for b in &plan.builds {
        for name in PLAYERS {
            tree::remove_empty(&plan.home, &b.join(name));
        }
    }
    for b in plan.builds.iter().chain([&plan.home.join(play::BUILDS), &plan.home]) {
        tree::remove_empty(&plan.home, b);
    }
    done
}

#[cfg(test)]
pub mod tests {
    use super::*;
    use crate::home::tests::{scratch, tree as listed};
    use crate::tree::tests::lead;

    fn put(p: &Path, text: &str) {
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, text).unwrap();
    }

    /// A game set up in `home` with the builder's cache at `cache`: a build with its note, what the game wrote, a
    /// profile, and files of the player's between them.
    pub fn made(home: &Path, cache: &Path) {
        let b = home.join("builds/default");
        put(&b.join("longshot-game.exe"), "program");
        put(&b.join("data/image.bin"), "image");
        let note = |rel: &str| {
            let (sha, len) = build_driver::sha256_file(&b.join(rel)).unwrap();
            let t = std::fs::metadata(b.join(rel)).unwrap().modified().unwrap();
            let ns = t.duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos() as u64;
            serde_json::json!({ "sha256": sha, "stat": [len, ns, 0] })
        };
        let record = serde_json::json!({
            "format": 1, "builder": "0.5.2", "game": { "nup": "D:\\g.nup" }, "upscalers": [],
            "files": { "longshot-game.exe": note("longshot-game.exe"), "data/image.bin": note("data/image.bin") },
        });
        put(&b.join(folder::RECORD_FILE), &record.to_string());
        put(&b.join("cheat_code.txt"), "# cheat_code.txt 1\n");
        put(&b.join("logs/game.log"), "log");
        put(&b.join("config/settings.toml"), "setting");
        put(&b.join("my notes.txt"), "mine");
        put(&home.join("profile/profile.json"), r#"{"v":1,"name":"Default"}"#);
        put(&home.join("profile/saves/save/u/slot_00/progress.sav"), "hours");
        put(&home.join("photo.jpg"), "mine");
        put(&home.join("game.nup"), "dump");
        put(&home.join(home::program_name()), "setup");
        put(&home.join(home::OPTIONS), "@start");
        put(&home.join(home::ICON), "icon");
        for f in build_core::x11_libs::FILES.into_iter().chain([build_core::x11_libs::LICENCES]) {
            put(&home.join(build_core::x11_libs::BESIDE).join(f), "library");
        }
        let game = std::path::absolute(&b).unwrap();
        put(&cache.join("work/default-1").join(layout::GAME_NOTE), &game.display().to_string());
        put(&cache.join("work/default-1/build/a.o"), "object");
        put(&cache.join("store/compile/v1/objects/aa"), "object");
        put(&cache.join("mods/one.json"), "mod");
        put(&cache.join("someone else.txt"), "other");
    }

    pub fn of(home: &Path, cache: &Path) -> Where {
        Where { home: home.into(), cache: Some(cache.into()), kept: None, places: vec!["C:\\Windows".into()] }
    }

    /// The files under `d`, by their names from it.
    pub fn names(d: &Path) -> Vec<String> {
        let rel = |p: PathBuf| p.strip_prefix(d).unwrap().to_string_lossy().replace('\\', "/");
        let mut v: Vec<_> =
            tree::walk(d).files.into_iter().map(|(p, _)| rel(p)).filter(|n| !n.contains(".longshot")).collect();
        v.sort();
        v
    }

    fn removed(p: &Plan, players: bool) -> Removed {
        remove(p, players, hold(p).unwrap())
    }

    #[test]
    fn the_game_goes_and_the_player_s_files_stay() {
        let d = scratch("remove");
        let (home, cache) = (d.join("game é"), d.join("cache"));
        made(&home, &cache);
        // (a second build, whose player's folder holds nothing)
        let (one, two) = (home.join("builds/default"), home.join("builds/other"));
        std::fs::create_dir_all(two.join("config")).unwrap();
        for f in ["longshot-game.exe", "data/image.bin", folder::RECORD_FILE] {
            put(&two.join(f), &std::fs::read_to_string(one.join(f)).unwrap());
        }
        // (a file of the build the player put their own over)
        put(&home.join("builds/default/data/image.bin"), "player");
        let before = listed(&d);
        let p = plan(&of(&home, &cache)).unwrap();
        assert_eq!(listed(&d), before, "a plan changes nothing");
        assert!(p.bytes().0 > 0 && p.bytes().1 > 0);
        let r = removed(&p, false);
        assert!(r.left.is_empty(), "{:?}", r.left);
        let left = names(&home);
        let stays = [
            "builds/default/config/settings.toml",
            "builds/default/data/image.bin",
            "builds/default/my notes.txt",
            "game.nup",
            "photo.jpg",
            "profile/profile.json",
            "profile/saves/save/u/slot_00/progress.sav",
        ];
        assert_eq!(left, stays);
        assert!(!two.exists(), "an empty folder of the player's keeps nothing");
        assert_eq!(names(&cache), ["mods/one.json", "someone else.txt"]);
        // (done: no record is left, so nothing more is ours)
        assert!(plan(&of(&home, &cache)).is_err());
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_file_of_the_player_s_among_the_libraries_stays() {
        let d = scratch("remove-libs");
        let (home, cache) = (d.join("game"), d.join("cache"));
        made(&home, &cache);
        let libs = home.join(build_core::x11_libs::BESIDE);
        put(&libs.join("mine.so"), "mine");
        removed(&plan(&of(&home, &cache)).unwrap(), false);
        assert_eq!(names(&libs), ["mine.so"]);
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn the_saves_go_only_when_asked() {
        let d = scratch("remove-saves");
        let (home, cache) = (d.join("game"), d.join("game/cache"));
        made(&home, &cache);
        put(&home.join(build_core::portable::MARKER), "");
        put(&home.join("data/mouse.txt"), "x");
        let p = plan(&of(&home, &cache)).unwrap();
        removed(&p, true);
        assert_eq!(names(&home), ["builds/default/my notes.txt", "cache/someone else.txt", "game.nup", "photo.jpg"]);
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_drive_a_folder_of_the_player_s_and_one_with_no_record_are_refused() {
        let d = scratch("remove-refused");
        let (home, cache) = (d.join("game"), d.join("cache"));
        made(&home, &cache);
        let before = listed(&d);
        let refused = |w: &Where, word: &str| {
            let why = plan(w).unwrap_err();
            assert!(why.contains(word), "{why}");
        };
        let root = d.ancestors().last().unwrap().to_path_buf();
        refused(&of(&root, &cache), "whole drive");
        refused(&of(Path::new("game"), &cache), "whole drive");
        // (the player's Documents in it: it is not a game's folder, whatever record is there)
        for own in [home.clone(), home.join("Documents")] {
            refused(&Where { places: vec![own], ..of(&home, &cache) }, "your own folders");
        }
        std::fs::create_dir_all(d.join("empty/profile")).unwrap();
        refused(&of(&d.join("empty"), &cache), "No game built");
        refused(&of(&d, &cache), "No game built");
        put(&home.join("launcher-instance.json"), "{}");
        refused(&of(&home, &cache), "launcher");
        std::fs::remove_file(home.join("launcher-instance.json")).unwrap();
        assert_eq!(listed(&d), before);
        // (this PC's own folders)
        let places = Where::here(&home).places;
        assert!(places.iter().any(|p| home::same(p, &std::env::temp_dir())));
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn nothing_behind_a_link_goes() {
        let d = scratch("remove-links");
        let (home, cache, other) = (d.join("game"), d.join("cache"), d.join("other"));
        made(&home, &cache);
        for f in ["image.bin", "photo.jpg", "progress.sav", "default/longshot-game.exe"] {
            put(&other.join(f), "another's");
        }
        // (where the note's file, the game's logs, the profile's saves and the cache's store were, links to elsewhere)
        for at in [
            home.join("builds/default/data"),
            home.join("builds/default/logs"),
            home.join("profile/saves"),
            cache.join("store"),
            cache.join("work/default-1/build"),
        ] {
            std::fs::remove_dir_all(&at).unwrap();
            lead(&at, &other);
        }
        let there = listed(&other);
        let p = plan(&of(&home, &cache)).unwrap();
        removed(&p, true);
        assert_eq!(listed(&other), there);
        assert!(!home.join("builds/default/longshot-game.exe").exists(), "what is ours went");
        // (the game's folder itself, its builds, the cache: a link to another's folder)
        made(&d.join("real"), &d.join("real cache"));
        let real = listed(&d.join("real"));
        lead(&d.join("way"), &d.join("real"));
        assert!(plan(&of(&d.join("way"), &d.join("none"))).unwrap_err().contains("link"));
        put(&d.join("second/x"), "x");
        lead(&d.join("second/builds"), &d.join("real/builds"));
        assert!(plan(&of(&d.join("second"), &d.join("none"))).unwrap_err().contains("No game built"));
        lead(&d.join("way cache"), &d.join("real cache"));
        let p = plan(&of(&d.join("real"), &d.join("way cache"))).unwrap();
        assert!(p.goes.iter().all(|g| g.what != "The builder's files"));
        assert_eq!(listed(&d.join("real")), real);
        unlink(&d);
        let _ = std::fs::remove_dir_all(&d);
    }

    /// The links a test made under `d`, taken away.
    pub fn unlink(d: &Path) {
        for l in tree::walk(d).links {
            std::fs::remove_dir(&l).or_else(|_| std::fs::remove_file(&l)).unwrap();
        }
    }

    #[test]
    fn a_link_put_there_after_the_plan_is_not_followed() {
        let d = scratch("remove-later");
        let (home, cache, other) = (d.join("game"), d.join("cache"), d.join("other"));
        made(&home, &cache);
        put(&other.join("image.bin"), "another's");
        let p = plan(&of(&home, &cache)).unwrap();
        std::fs::remove_dir_all(home.join("builds/default/data")).unwrap();
        lead(&home.join("builds/default/data"), &other);
        let r = removed(&p, false);
        assert_eq!(r.left.len(), 1);
        assert!(other.join("image.bin").is_file());
        unlink(&d);
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_game_that_runs_stays_whole_and_another_game_keeps_the_cache() {
        let d = scratch("remove-held");
        let (home, cache) = (d.join("game"), d.join("cache"));
        made(&home, &cache);
        let p = plan(&of(&home, &cache)).unwrap();
        let held = ProfileLock::take(&home.join("profile")).unwrap().unwrap();
        let before = names(&d);
        assert!(hold(&p).is_err());
        assert_eq!(names(&d), before);
        drop(held);
        let second = d.join("second");
        made(&second, &d.join("unused"));
        put(
            &cache.join("work/default-2").join(layout::GAME_NOTE),
            &std::path::absolute(second.join("builds/default")).unwrap().display().to_string(),
        );
        removed(&plan(&of(&home, &cache)).unwrap(), false);
        let left = names(&cache);
        assert!(left.iter().any(|f| f.starts_with("store/")) && left.iter().any(|f| f.starts_with("work/default-2")));
        assert!(!left.iter().any(|f| f.starts_with("work/default-1")), "{left:?}");
        let _ = std::fs::remove_dir_all(&d);
    }
}
