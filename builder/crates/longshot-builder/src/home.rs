//! The game's folder: the one the player chose, with the program under one stable name ([`program_name`]), `profile/`
//! (saves, settings, mods) and `builds/`. What may be one, said in plain words before anything is built in it; the one
//! an earlier setup made, found again; and the program put there. Nothing here deletes, moves or empties a folder: it
//! adds the program, or puts a newer one in its place in one rename.

use build_core::shell::{self, DriveKind, Known};
use build_driver::folder::{RECORD_FILE, Record};
use build_driver::play;
use std::path::{Path, PathBuf};
use ui::FolderSaid;

/// The folder's name when the setup makes one.
pub const NAME: &str = "TotK NS2E";
/// What opens the setup options, beside the program.
pub const OPTIONS: &str = "TotK NS2E Setup options.cmd";
/// The icon of a desktop entry, beside the program (Linux: build_core::shell::make_shortcut looks for it there).
pub const ICON: &str = "TotK NS2E.png";
/// A whole path, for the player who wrote less.
const EXAMPLE: &str = if cfg!(windows) { "D:\\Games\\TotK NS2E" } else { "/home/you/Games/TotK NS2E" };
/// The room asked for in all (docs/user/requirements.md); less is a warning, less than a build's own needs a refusal.
const ROOM: u64 = 30 * GB;
const GB: u64 = 1 << 30;
/// The longest folder whose files stay within Windows' 260 characters: a build's deepest path in the game's folder is
/// under 100 past it; with the builder's own files in it too ([`crate::doctor::DEEPEST_IN_CACHE`]) about 180.
const LONGEST: (usize, usize) = (150, 80);

/// The program's name in the game's folder.
pub fn program_name() -> &'static str {
    play::NAMES[usize::from(!cfg!(windows))]
}

/// Whether `a` and `b` are one path as Windows compares them.
pub fn same(a: &Path, b: &Path) -> bool {
    under(a, b) && under(b, a)
}

/// Whether `p` is `root` or in it.
pub fn under(p: &Path, root: &Path) -> bool {
    let parts = |p: &Path| -> Vec<String> {
        let p = std::path::absolute(p).unwrap_or_else(|_| p.to_path_buf());
        let name = |s: std::borrow::Cow<str>| if cfg!(windows) { s.to_lowercase() } else { s.into_owned() };
        p.components().map(|c| name(c.as_os_str().to_string_lossy())).collect()
    };
    !root.as_os_str().is_empty() && parts(p).starts_with(&parts(root))
}

/// Whether a game was set up in `dir`: a profile, or a build's record.
pub fn is_home(dir: &Path) -> bool {
    play::default_profile(dir).join(play::PROFILE_FILE).is_file() || record(dir).is_file()
}

fn record(dir: &Path) -> PathBuf {
    play::game_folder(dir, None).join(RECORD_FILE)
}

/// The release that built the game in `dir`.
pub fn release_in(dir: &Path) -> Option<String> {
    Record::read(&play::game_folder(dir, None)).ok().map(|r| r.builder)
}

/// A release's numbers (`v0.5.2`, `0.5.2`); none for a developer's build.
fn numbers(release: &str) -> Option<Vec<u32>> {
    release.trim_start_matches('v').split('.').map(|n| n.parse().ok()).collect()
}

/// Whether release `a` is newer than `b`, both releases.
pub fn newer(a: &str, b: &str) -> bool {
    matches!((numbers(a), numbers(b)), (Some(a), Some(b)) if a > b)
}

/// The names in `dir` that are neither the setup's nor what a player puts beside the program.
fn others(dir: &Path) -> Vec<String> {
    let ours = |n: &str| {
        let n = n.to_lowercase();
        ["portable.txt", "cache", "data", "builds", "profile", "desktop.ini", "recomplauncher.json"].contains(&&*n)
            || n.starts_with("totk-ns2e")
            || n.starts_with("totk ns2e")
            || n.starts_with("sha256sums")
            || n.ends_with(".nup")
    };
    let names = std::fs::read_dir(dir).into_iter().flatten().flatten();
    names.map(|e| e.file_name().to_string_lossy().into_owned()).filter(|n| !ours(n)).collect()
}

/// The folder an AppImage's files are in while it runs, when `exe` is in one: the runtime's mount (or the copy it
/// unpacked), read only, elsewhere at every start and gone after it. `get`: the environment.
pub fn appimage(exe: &Path, get: &dyn Fn(&str) -> Option<std::ffi::OsString>) -> Option<PathBuf> {
    let dir = PathBuf::from(get("APPDIR")?);
    // (a program an AppImage started, a desktop or a launcher of its own, inherits its variables)
    (get("APPIMAGE").is_some() && dir.is_absolute() && exe.starts_with(&dir)).then_some(dir)
}

/// Folders of this PC a game should not go in, or not without a word.
#[derive(Clone, Debug, Default)]
pub struct Pc {
    /// Program Files' folders and Windows' own.
    system: Vec<PathBuf>,
    temp: Vec<PathBuf>,
    /// Downloads and the desktop.
    passing: Vec<PathBuf>,
    /// Folders a cloud service keeps in step.
    clouds: Vec<PathBuf>,
    /// The player's own folder.
    user: Option<PathBuf>,
}

impl Pc {
    /// This PC's.
    pub fn here() -> Pc {
        let of = |names: &[&str]| -> Vec<PathBuf> {
            names.iter().filter_map(std::env::var_os).filter(|v| !v.is_empty()).map(PathBuf::from).collect()
        };
        Pc {
            system: of(&["ProgramFiles", "ProgramFiles(x86)", "ProgramW6432", "ProgramData", "SystemRoot"]),
            temp: std::iter::once(std::env::temp_dir())
                .chain(appimage(&std::env::current_exe().unwrap_or_default(), &|k| std::env::var_os(k)))
                .collect(),
            passing: [Known::Downloads, Known::Desktop].into_iter().filter_map(shell::known).collect(),
            clouds: of(&["OneDrive", "OneDriveConsumer", "OneDriveCommercial"]),
            user: of(&[if cfg!(windows) { "USERPROFILE" } else { "HOME" }]).pop(),
        }
    }

    fn cloud(&self, dir: &Path) -> bool {
        let named =
            |n: &str| n.starts_with("OneDrive") || ["Dropbox", "iCloudDrive", "Google Drive", "My Drive"].contains(&n);
        self.clouds.iter().any(|c| under(dir, c)) || dir.components().any(|c| named(&c.as_os_str().to_string_lossy()))
    }
}

/// What the disk says of a folder ([`look`]).
#[derive(Clone, Debug, Default)]
pub struct Look {
    file: bool,
    /// The release of the game there already ("" when not told).
    home: Option<String>,
    others: Vec<String>,
    unwritable: Option<String>,
    drive: (DriveKind, String),
    /// Room on its drive, and on the drive of the builder's files when that is another.
    free: Option<u64>,
    cache_free: Option<u64>,
}

/// `dir` looked at, the builder's own files going to `cache` (`portable`: into it).
pub fn look(dir: &Path, cache: &Path, portable: bool) -> Look {
    let at = game_files::disk::existing_parent(dir);
    let drive = |p: &Path| p.components().next().map(|c| c.as_os_str().to_ascii_lowercase());
    let apart = !portable && drive(cache) != drive(&at);
    Look {
        file: dir.is_file(),
        home: is_home(dir).then(|| release_in(dir).unwrap_or_default()),
        others: others(dir),
        unwritable: unwritable(dir, &at),
        drive: shell::drive(&at),
        free: game_files::disk::free_bytes(&at),
        cache_free: apart.then(|| game_files::disk::free_bytes(cache)).flatten(),
    }
}

/// Why nothing can be made in `dir`; for one not there yet, why it can't be made in `at`, the nearest folder that is.
/// (Windows lets a user make a folder in `C:\`, and no file.)
fn unwritable(dir: &Path, at: &Path) -> Option<String> {
    if dir.is_dir() {
        return crate::doctor::writable(dir).err();
    }
    let probe = at.join(format!(".totk-ns2e-{}", std::process::id()));
    let made = std::fs::create_dir(&probe);
    let _ = std::fs::remove_dir(&probe);
    made.err().map(|e| e.to_string())
}

/// Whether the game can go in `dir`, for the player. `own`: the folder the program was started in, whose other files
/// the player knows of; `me`: this program's release.
pub fn judge(dir: &Path, own: bool, portable: bool, pc: &Pc, l: &Look, me: Option<&str>) -> FolderSaid {
    let bad = |t: &str| FolderSaid::Bad(t.into());
    let gb = |b: u64| b / GB;
    if !dir.is_absolute() {
        return bad(&format!("Write the folder's whole path, such as {EXAMPLE}."));
    }
    if l.file {
        return bad("This is a file. Choose a folder.");
    }
    if dir.parent().is_none() {
        return bad(&format!("Choose a folder on this drive, not the drive itself: {EXAMPLE}, for one."));
    }
    let Some(text) = dir.to_str() else { return bad("This folder's name can't be read. Choose another.") };
    // (measured with the compiler the program brings: its linker makes `%` part of a pattern and splits options at `,`)
    if let Some(c) = text.chars().find(|c| ['%', ','].contains(c)) {
        return bad(&format!("The compiler can't work in a folder with \"{c}\" in its path. Choose another."));
    }
    let most = if portable { LONGEST.1 } else { LONGEST.0 };
    if cfg!(windows) && text.chars().count() > most {
        return bad(&format!("This path is too long for Windows: choose one of at most {most} characters."));
    }
    if pc.system.iter().any(|s| under(dir, s)) {
        return bad("Windows protects this folder: the game could not be written there. Choose one outside it.");
    }
    if pc.temp.iter().any(|t| under(dir, t)) {
        let who = if cfg!(windows) { "Windows" } else { "The system" };
        return bad(&format!("{who} empties this folder from time to time. Choose another."));
    }
    if l.drive.0 == DriveKind::Disc {
        return bad("This is a disc. Choose a folder on a drive.");
    }
    if let Some(why) = &l.unwritable {
        return bad(&format!("Nothing can be written in this folder ({why}). Choose another."));
    }
    if let Some(there) = &l.home {
        return match me {
            Some(me) if newer(there, me) => FolderSaid::Warn(format!(
                "The game is there already, built by a newer version ({there}) than this one ({me}), which would build \
                 it again. Your saves stay."
            )),
            _ => FolderSaid::Good(
                "The game is there already: it is updated. Your saves, settings and mods stay as they are.".into(),
            ),
        };
    }
    if !own && let Some(first) = l.others.first() {
        return bad(&format!("This folder holds other things ({first}). Choose an empty folder, or a new one in it."));
    }
    let [cache, game, saves] = crate::doctor::needs(true, true);
    let here = game + saves + if l.cache_free.is_none() { cache } else { 0 };
    if let Some(free) = l.free.filter(|f| *f < here) {
        return bad(&format!(
            "Only {} GB are free on this drive; a build needs at least {}.",
            gb(free),
            here.div_ceil(GB)
        ));
    }
    if let Some(free) = l.cache_free.filter(|f| *f < cache) {
        return bad(&format!(
            "Only {} GB are free on the drive of your user folder, where the builder keeps its files; a build needs at \
             least {}. Make room there, or tick \"Keep everything in this folder\".",
            gb(free),
            cache.div_ceil(GB)
        ));
    }
    let mut warn = Vec::new();
    if pc.cloud(dir) {
        warn.push(
            "A cloud service keeps this folder in step: it would upload the game and can hold its files while they are \
             written."
                .into(),
        );
    }
    if pc.passing.iter().any(|p| under(dir, p)) {
        warn.push("This folder is often tidied up, and your saves are kept with the game.".into());
    }
    match l.drive.0 {
        DriveKind::Network => warn.push("This is a network drive: the build and the game will be slow.".into()),
        DriveKind::Removable => {
            warn.push("This drive can be unplugged: it must stay in while the game is built and played.".into());
        }
        _ => {}
    }
    if l.drive.1.contains("FAT") {
        warn.push(format!("This drive is formatted as {}: NTFS is safer for your saves.", l.drive.1));
    }
    let rooms = [l.free, l.cache_free];
    if rooms.iter().flatten().sum::<u64>() < ROOM && l.free.is_some() {
        warn.push(format!("{} GB are free; about {} are recommended.", gb(rooms.iter().flatten().sum()), gb(ROOM)));
    }
    if !warn.is_empty() {
        return FolderSaid::Warn(warn.join(" "));
    }
    FolderSaid::Good(match (l.free, l.cache_free) {
        (Some(f), Some(c)) => {
            format!("{} GB free here, and {} GB for the builder's files in your user folder.", gb(f), gb(c))
        }
        (Some(f), None) => format!("{} GB free.", gb(f)),
        _ => "The game can go here.".into(),
    })
}

/// The folder for a player who chose `dir` in the file chooser: it, or a new one in it when it holds other things.
pub fn within(dir: &Path) -> PathBuf {
    if dir.parent().is_some() && (is_home(dir) || others(dir).is_empty()) { dir.to_path_buf() } else { dir.join(NAME) }
}

/// The folder offered first: the program's own when the player gave it one, else `Games\TotK NS2E` in the user's
/// folder, or on another drive of the PC when only that has the room.
pub fn offered(exe: &Path, pc: &Pc) -> PathBuf {
    let own = exe.parent().unwrap_or(Path::new("."));
    let places = pc.system.iter().chain(&pc.temp).chain(&pc.passing).chain(&pc.user);
    let given = own.parent().is_some()
        && !places.clone().any(|p| same(own, p))
        && !pc.system.iter().chain(&pc.temp).any(|p| under(own, p))
        && !pc.cloud(own)
        && others(own).is_empty();
    if given {
        return own.to_path_buf();
    }
    let games = |d: &Path| d.join("Games").join(NAME);
    let room = |d: &Path| game_files::disk::free_bytes(d).unwrap_or(0) >= ROOM;
    let user = pc.user.clone().unwrap_or_else(|| own.to_path_buf());
    let drives = ('D'..='Z')
        .map(|c| PathBuf::from(format!("{c}:\\")))
        .filter(|d| cfg!(windows) && d.is_dir() && matches!(shell::drive(d), (DriveKind::Fixed, fs) if fs == "NTFS"));
    if room(&user) {
        games(&user)
    } else {
        drives.into_iter().find(|d| room(d)).map_or_else(|| games(&user), |d| games(&d))
    }
}

/// A game set up before anything was remembered of it: the newest one the builder's work folders in `cache` name.
/// Only one with its own profile beside it: RecompLauncher's copy is built with a profile the launcher keeps elsewhere,
/// and is the launcher's to start and to update.
pub fn earlier(cache: &Path) -> Option<PathBuf> {
    let works = std::fs::read_dir(cache.join("work")).ok()?.flatten();
    let homes = works.filter_map(|w| {
        let out = PathBuf::from(std::fs::read_to_string(w.path().join(build_driver::layout::GAME_NOTE)).ok()?.trim());
        let home = out.parent().filter(|b| b.file_name().is_some_and(|n| n == "builds"))?.parent()?.to_path_buf();
        let built = std::fs::metadata(record(&home)).and_then(|m| m.modified()).ok()?;
        play::default_profile(&home).join(play::PROFILE_FILE).is_file().then_some((built, home))
    });
    homes.max().map(|(_, h)| h)
}

/// The program at `exe` put in `dir` under its stable name, with the setup options' file beside it: where it is now.
/// A whole copy is made beside the old program and takes its place in one rename, so a stop at any point leaves one
/// that starts. `exe` is left where it is.
pub fn install(exe: &Path, dir: &Path) -> Result<PathBuf, String> {
    let to = dir.join(program_name());
    let failed = |e: std::io::Error| format!("The program could not be put in {}: {e}.", dir.display());
    std::fs::create_dir_all(dir).map_err(failed)?;
    if !same(exe, &to) && !equal(exe, &to).unwrap_or(false) {
        let part = build_core::fsx::temporary(&to);
        let put = std::fs::copy(exe, &part).and_then(|_| {
            if !equal(exe, &part)? {
                return Err(std::io::Error::other("the copy differs from the program"));
            }
            build_core::fsx::rename(&part, &to)
        });
        if let Err(e) = put {
            let _ = std::fs::remove_file(&part);
            return Err(failed(e));
        }
    }
    if cfg!(windows) {
        let line = format!("@start \"\" \"%~dp0{}\" setup --output user\r\n", program_name());
        let _ = build_core::fsx::write_if_changed(&dir.join(OPTIONS), line.as_bytes());
    } else {
        let _ = build_core::fsx::write_if_changed(&dir.join(ICON), include_bytes!("../../../../assets/longshot.png"));
    }
    // (an AppImage's: the program there needs them as it does here. Not there, its windows say what to install)
    if let Err(e) = build_core::x11_libs::put_beside(exe, dir) {
        tracing::warn!(code = "x11_libs_not_put", error = %e, "the libraries of X11's windows were not put in {}: {e}", dir.display());
    }
    Ok(to)
}

/// Whether the program in `dir` is a copy of `exe`, by its size and time (which a copy keeps on Windows): asked at
/// every start, so nothing is read whole.
pub fn installed(exe: &Path, dir: &Path) -> bool {
    let of = |p: &Path| std::fs::metadata(p).ok().map(|m| (m.len(), m.modified().ok()));
    let to = dir.join(program_name());
    same(exe, &to) || of(exe).is_some_and(|e| of(&to) == Some(e))
}

/// Whether two files hold the same bytes.
pub fn equal(a: &Path, b: &Path) -> std::io::Result<bool> {
    use std::io::Read;
    let (mut a, mut b) = (std::fs::File::open(a)?, std::fs::File::open(b)?);
    if a.metadata()?.len() != b.metadata()?.len() {
        return Ok(false);
    }
    let (mut x, mut y) = (vec![0u8; 1 << 20], vec![0u8; 1 << 20]);
    loop {
        let n = a.read(&mut x)?;
        if n == 0 {
            return Ok(true);
        }
        b.read_exact(&mut y[..n])?;
        if x[..n] != y[..n] {
            return Ok(false);
        }
    }
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;

    pub(crate) fn scratch(name: &str) -> PathBuf {
        let d = std::path::absolute(
            Path::new(env!("CARGO_MANIFEST_DIR"))
                .join("../../../target/test-scratch")
                .join(format!("setup-{name}-{}", std::process::id())),
        )
        .unwrap();
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    /// Every file under `dir` with its bytes.
    pub(crate) fn tree(dir: &Path) -> Vec<(PathBuf, Vec<u8>)> {
        let mut v = Vec::new();
        for e in std::fs::read_dir(dir).unwrap().flatten() {
            if e.path().is_dir() {
                v.extend(tree(&e.path()));
            } else {
                v.push((e.path(), std::fs::read(e.path()).unwrap()));
            }
        }
        v.sort();
        v
    }

    fn put(p: &Path, text: &str) {
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, text).unwrap();
    }

    #[cfg(windows)]
    #[test]
    fn each_folder_that_can_t_hold_the_game_is_refused_in_words() {
        let pc = Pc {
            system: vec!["C:\\Program Files".into()],
            temp: vec!["C:\\T".into()],
            passing: vec!["C:\\U\\Downloads".into()],
            clouds: vec!["C:\\U\\Sync".into()],
            user: Some("C:\\U".into()),
        };
        let good = Look { free: Some(200 * GB), drive: (DriveKind::Fixed, "NTFS".into()), ..Look::default() };
        let say = |dir: &str, portable, l: &Look| judge(Path::new(dir), false, portable, &pc, l, Some("0.6.0"));
        let bad = |dir: &str, l: &Look| matches!(say(dir, false, l), FolderSaid::Bad(_));
        let warn = |dir: &str, l: &Look| matches!(say(dir, false, l), FolderSaid::Warn(_));
        assert!(matches!(say("D:\\Games\\Zelda é 日本 & (1)", false, &good), FolderSaid::Good(_)));
        for dir in ["Games", "D:\\", "D:\\100%\\x", "D:\\a,b", "c:\\program files\\TotK", "C:\\t\\x"] {
            assert!(bad(dir, &good), "{dir}");
        }
        let long = format!("D:\\{}", "a".repeat(100));
        assert!(!bad(&long, &good) && matches!(say(&long, true, &good), FolderSaid::Bad(_)), "more is in it then");
        assert!(bad("D:\\x", &Look { others: vec!["photo.jpg".into()], ..good.clone() }));
        assert!(bad("D:\\x", &Look { unwritable: Some("denied".into()), ..good.clone() }));
        assert!(bad("D:\\x", &Look { free: Some(GB), ..good.clone() }));
        assert!(bad("D:\\x", &Look { cache_free: Some(GB), ..good.clone() }));
        assert!(bad("D:\\x", &Look { file: true, ..good.clone() }));
        for dir in ["C:\\U\\downloads\\TotK", "C:\\U\\Sync\\x", "D:\\Dropbox\\x"] {
            assert!(warn(dir, &good), "{dir}");
        }
        assert!(warn("D:\\x", &Look { drive: (DriveKind::Removable, "EXFAT".into()), ..good.clone() }));
        assert!(warn("D:\\x", &Look { drive: (DriveKind::Network, "NTFS".into()), ..good.clone() }));
        assert!(warn("D:\\x", &Look { free: Some(12 * GB), ..good.clone() }));
        let there = |r: &str| Look { home: Some(r.into()), others: vec!["notes.txt".into()], ..good.clone() };
        assert!(matches!(say("D:\\x", false, &there("0.5.2")), FolderSaid::Good(_)), "an update");
        assert!(warn("D:\\x", &there("0.10.0")), "a newer one's");
    }

    #[cfg(not(windows))]
    #[test]
    fn an_appimage_s_mount_is_never_the_game_s_folder() {
        let mount = Path::new("/run/user/1000/.mount_TotKab12");
        let exe = mount.join("usr/bin/TotK-NS2E");
        let vars = |k: &str| match k {
            "APPDIR" => Some(mount.as_os_str().to_owned()),
            "APPIMAGE" => Some("/home/p/Downloads/TotK.AppImage".into()),
            _ => None,
        };
        assert_eq!(appimage(&exe, &vars).as_deref(), Some(mount));
        assert_eq!(appimage(Path::new("/home/p/Games/TotK NS2E/TotK-NS2E"), &vars), None, "the one it put there");
        assert_eq!(appimage(&exe, &|_| None), None);
        // (whatever TMPDIR its runtime mounted it in)
        let pc = Pc { temp: vec![mount.into()], user: Some("/home/p".into()), ..Pc::default() };
        assert_eq!(offered(&exe, &pc), Path::new("/home/p/Games").join(NAME));
        let good = Look { free: Some(200 * GB), ..Look::default() };
        let said = |d: &Path| judge(d, false, false, &pc, &good, Some("0.7.0"));
        assert!(matches!(said(&mount.join("usr/bin")), FolderSaid::Bad(_)));
        let long = PathBuf::from(format!("/home/p/{}", "a".repeat(200)));
        assert!(matches!(said(&long), FolderSaid::Good(_)), "only Windows' paths are short");
    }

    #[test]
    fn releases_compare_by_their_numbers() {
        assert!(newer("v0.10.0", "0.9.9") && !newer("0.5.2", "0.5.2") && !newer("dev 0.1.0 1 2", "0.5.2"));
    }

    #[test]
    fn an_update_puts_the_program_in_and_leaves_everything_else_as_it_was() {
        let d = scratch("install");
        let (exe, home) = (d.join("TotK-NS2E-Setup-0.6.0.exe"), d.join("game é"));
        put(&exe, "new program");
        put(&home.join(program_name()), "the old program");
        put(&home.join("profile").join(play::PROFILE_FILE), "{}");
        put(&home.join("profile/saves/save/slot_00/progress.sav"), "hours of play");
        put(&home.join("builds/default/game.bin"), "built");
        let kept = (tree(&home.join("profile")), tree(&home.join("builds")));
        assert!(is_home(&home));
        assert!(!installed(&exe, &home));
        for _ in 0..2 {
            assert_eq!(install(&exe, &home).unwrap(), home.join(program_name()));
            assert_eq!(std::fs::read_to_string(home.join(program_name())).unwrap(), "new program");
            assert_eq!((tree(&home.join("profile")), tree(&home.join("builds"))), kept);
            assert!(installed(&exe, &home) || !cfg!(windows), "a copy is known without reading it");
        }
        assert_eq!(std::fs::read_to_string(&exe).unwrap(), "new program", "the downloaded file stays");
        // (from its own place: nothing to copy)
        assert!(install(&home.join(program_name()), &home).is_ok());
        // (a copy that can't be made leaves the old one)
        assert!(install(&d.join("missing.exe"), &home).is_err());
        assert_eq!(std::fs::read_to_string(home.join(program_name())).unwrap(), "new program");
        let left: Vec<_> = tree(&home).into_iter().map(|(p, _)| p).filter(|p| p.parent() == Some(&*home)).collect();
        assert!(left.len() <= 2, "the program and its options or icon, no part file: {left:?}");
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn an_appimage_s_libraries_go_beside_the_program_and_an_update_without_any_leaves_them() {
        use build_core::x11_libs::{BESIDE, FILES};
        let d = scratch("install-libs");
        let (image, home) = (d.join("mount/usr/bin/TotK-NS2E"), d.join("game"));
        put(&image, "program");
        for f in FILES {
            put(&d.join("mount/usr/lib/totk-ns2e").join(f), f);
        }
        let there = |v: &str| {
            FILES.iter().all(|f| std::fs::read_to_string(home.join(BESIDE).join(f)).unwrap() == format!("{f}{v}"))
        };
        install(&image, &home).unwrap();
        assert!(there(""));
        assert_eq!(build_core::x11_libs::carried(&home.join(program_name())), Some(home.join(BESIDE)));
        assert!(others(&home).is_empty(), "the setup's own, not a stranger's file in the folder");
        // (a program that carries none; a newer AppImage)
        put(&d.join("zip/TotK-NS2E"), "program 2");
        install(&d.join("zip/TotK-NS2E"), &home).unwrap();
        assert!(there(""));
        for f in FILES {
            put(&d.join("mount/usr/lib/totk-ns2e").join(f), &format!("{f} 2"));
        }
        install(&image, &home).unwrap();
        assert!(there(" 2"));
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_folder_with_other_things_gets_a_new_one_in_it_and_an_earlier_setup_is_found() {
        let d = scratch("find");
        put(&d.join("full/photo.jpg"), "");
        put(&d.join("own/TotK-NS2E-Setup-0.6.0-windows-x64.exe"), "");
        put(&d.join("own/game.nup"), "");
        assert_eq!(within(&d.join("full")), d.join("full").join(NAME));
        assert_eq!(within(&d.join("own")), d.join("own"));
        let l = look(&d.join("new/deeper"), &d.join("cache"), false);
        assert!(l.unwritable.is_none() && l.others.is_empty() && !d.join("new").exists(), "looking makes nothing");
        assert_eq!(std::fs::read_dir(&d).unwrap().count(), 2);
        let pc = Pc { user: Some(d.clone()), passing: vec![d.join("full")], ..Pc::default() };
        assert_eq!(offered(&d.join("own/TotK-NS2E-Setup-0.6.0-windows-x64.exe"), &pc), d.join("own"));
        assert!(!same(&offered(&d.join("full/x.exe"), &pc), &d.join("full")));
        // (a work folder that names a game folder no longer there is passed over)
        put(
            &d.join("cache/work/a").join(build_driver::layout::GAME_NOTE),
            &d.join("gone/builds/default").display().to_string(),
        );
        assert_eq!(earlier(&d.join("cache")), None);
        put(&d.join("home/builds/default").join(RECORD_FILE), "{}");
        put(
            &d.join("cache/work/b").join(build_driver::layout::GAME_NOTE),
            &d.join("home/builds/default").display().to_string(),
        );
        assert_eq!(earlier(&d.join("cache")), None, "a launcher's copy, whose profile is elsewhere");
        put(&play::default_profile(&d.join("home")).join(play::PROFILE_FILE), "{}");
        assert_eq!(earlier(&d.join("cache")), Some(d.join("home")));
        let _ = std::fs::remove_dir_all(&d);
    }
}
