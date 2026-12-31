//! The setup: before a person's play (`--output user`), what the player has to choose or may change. The first start's
//! window (their copy of the game, where the game goes, the upscalers), an update of a game set up elsewhere, and the
//! setup options of one that is there (`setup`, Shift held at the start). Nothing is downloaded and no licence is taken
//! as accepted without the player's own answer in the window.

use crate::home::{self, Pc};
use crate::kept::Kept;
use crate::tree;
use build_core::lock::ProfileLock;
use build_core::portable::LEFT;
use build_core::shell::{self, Known};
use build_driver::play::{self, Profile, RebuildReason};
use build_driver::runtimes::{self, Vendor};
use build_driver::{Upscaler, layout, storage, verify};
use crash::flow::Page;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use ui::{Chosen, FolderSaid, Held, Module, PcFound, Setup, SetupEnd, SetupHost, Tool, ToolEnd};

/// The upscalers offered, in the window's order. (Intel has no XeSS library for Linux: build_driver::runtimes)
const OFFERED: &[Upscaler] =
    if cfg!(windows) { &[Upscaler::Dlss, Upscaler::Fsr4, Upscaler::Xess] } else { &[Upscaler::Dlss, Upscaler::Fsr4] };

/// A play about to begin.
pub struct Start<'a> {
    pub exe: &'a Path,
    /// The program's own folder.
    pub version: &'a Path,
    pub profile: &'a Path,
    /// The release this program carries; none for a developer's build.
    pub release: Option<&'a str>,
    /// The program's own profile: the game's folder is the setup's to choose. Not a launcher's, nor `--profile`'s.
    pub own: bool,
    /// The game's arguments, for the program started in the game's folder.
    pub args: &'a [String],
}

/// What a play goes on with.
pub enum Next {
    /// The game built when it must and started, after these settings are the profile's and, with a reason, a build.
    Play(Box<crate::play::Settings>, Option<RebuildReason>),
    /// It ends here, with this exit status.
    Stop(i32),
}

/// The vendor whose licence `u` needs on this system (none on Linux for FSR 4: the player's own library is loaded).
fn vendor(u: Upscaler) -> Option<Vendor> {
    runtimes::vendors(&[u], cfg!(windows), false).pop()
}

/// What an upscaler is, for the player.
fn what(u: Upscaler) -> &'static str {
    match u {
        Upscaler::Dlss => "For GeForce RTX cards. Also DLAA and DLSS's sharper anti-aliasing at full resolution.",
        Upscaler::Fsr4 if cfg!(windows) => "Best on Radeon RX 9000; lighter models run on older Radeon cards.",
        Upscaler::Fsr4 => "Only with an FSR 4 library for Vulkan of your own: AMD publishes none for Linux.",
        Upscaler::Xess => "Best on Intel Arc; runs on other recent cards too.",
    }
}

/// The upscaler made for a card, by its vendor and name.
fn made_for(vendor: u32, name: &str) -> Option<Upscaler> {
    match vendor {
        0x10de if name.contains("RTX") => Some(Upscaler::Dlss),
        0x1002 if name.contains("RX 90") => Some(Upscaler::Fsr4),
        0x8086 if name.contains("Arc") => Some(Upscaler::Xess),
        _ => None,
    }
}

/// The upscalers as the window shows them: ticked only when chosen before and their licence accepted at this
/// program's pin (`accepted`). `built`: those the game has, and whether this release built it (their version is known
/// then); `cached`: those whose files are on this PC.
fn modules(
    chosen: &[Upscaler],
    accepted: &[Vendor],
    built: &(Vec<Upscaler>, bool),
    cached: &[Upscaler],
) -> Vec<Module> {
    let size = |u: Upscaler| match vendor(u).filter(|_| built.1).map(Vendor::version) {
        Some(v) if built.0.contains(&u) => format!("Installed ({v})"),
        None if built.0.contains(&u) => "Installed".into(),
        _ if runtimes::download_bytes(u, cfg!(windows)) == 0 => "Your own library".into(),
        _ if cached.contains(&u) => "Its files are on this PC".into(),
        _ => format!("{} MB download", runtimes::download_bytes(u, cfg!(windows)).div_ceil(1_000_000)),
    };
    let one = |u: Upscaler| Module {
        name: runtimes::label(u).into(),
        what: what(u).into(),
        size: size(u),
        installed: built.0.contains(&u),
        licence: vendor(u).map(Vendor::notice).unwrap_or_default(),
        url: vendor(u).map(Vendor::license_url).unwrap_or_default(),
        on: chosen.contains(&u) && vendor(u).is_none_or(|v| accepted.contains(&v)),
    };
    OFFERED.iter().copied().map(one).collect()
}

/// The upscalers of the game built in `version`, and whether `release` built it.
fn built_in(version: &Path, profile: &Path, release: Option<&str>) -> (Vec<Upscaler>, bool) {
    let folder = play::game_folder(version, play::mods_stamp(profile).as_deref());
    let r = build_driver::folder::Record::read(&folder).ok();
    r.map(|r| (r.upscalers, release == Some(r.builder.as_str()))).unwrap_or_default()
}

/// What the game in `dir` was set up with; none where there is none. `release`: this program's.
fn held(dir: &Path, release: Option<&str>) -> Option<Held> {
    if !dir.is_absolute() || !home::is_home(dir) {
        return None;
    }
    let profile = play::default_profile(dir);
    let kept = Kept::read(dir);
    let had = Profile::read(&profile).ok().flatten();
    let game = had.as_ref().and_then(|p| p.game_in(&profile)).or_else(|| kept.game.clone()).filter(|g| g.exists());
    let (wanted, accepted) = had.map(|p| (p.upscalers.clone(), p.licenses())).unwrap_or_default();
    Some(Held {
        game,
        modules: modules(&wanted, &accepted, &built_in(dir, &profile, release), &cached()),
        portable: dir.join(build_core::portable::MARKER).is_file(),
        start: kept.start,
        shortcuts: shortcuts_there(dir),
        spare: kept.spare,
    })
}

/// The upscalers whose files are in the builder's cache.
fn cached() -> Vec<Upscaler> {
    let cache = layout::cache_root(build_driver::env_os);
    OFFERED.iter().copied().filter(|u| runtimes::files_cached(*u, cfg!(windows), &cache)).collect()
}

/// The upscalers ticked in the window.
fn ticked(c: &Chosen) -> Vec<Upscaler> {
    let mut v: Vec<_> = OFFERED.iter().copied().zip(&c.modules).filter(|(_, on)| **on).map(|(u, _)| u).collect();
    v.sort();
    v
}

/// The profile's settings from the window: a ticked upscaler's licence was accepted there, or before.
fn settings(c: &Chosen) -> crate::play::Settings {
    let on = ticked(c);
    crate::play::Settings {
        game: Some(c.game.clone()),
        licenses: Some(on.iter().filter_map(|u| vendor(*u)).collect()),
        upscalers: Some(on),
        ..Default::default()
    }
}

/// `k` with the window's choices.
fn noted(mut k: Kept, c: &Chosen) -> Kept {
    let on = ticked(c);
    k.licenses = on.iter().filter_map(|u| vendor(*u)).map(|v| (v.name().into(), v.pin().into())).collect();
    k.upscalers = on.iter().map(|u| u.name().into()).collect();
    k.game = Some(c.game.clone()).filter(|g| !g.as_os_str().is_empty());
    (k.portable, k.start, k.desktop, k.menu) = (c.portable, c.start, c.shortcuts.0, c.shortcuts.1);
    k.spare = c.spare;
    k
}

/// Whether the file at `path` is the game this program builds, for the player.
fn game_check(path: &Path) -> Result<String, String> {
    use build_driver::GameSource;
    let source = GameSource::from_path(path).map_err(|e| e.to_string())?;
    let (nup, exefs) = match &source {
        GameSource::Nup(p) => (Some(p.as_path()), None),
        GameSource::Folder { exefs, .. } => (None, Some(exefs.as_path())),
    };
    match game_files::checks::check(nup, exefs) {
        Ok((true, ..)) => Ok("This is the right game: version 1.4.3.".into()),
        Ok((false, _, text)) => Err(text),
        Err(e) => Err(e.to_string()),
    }
}

/// The one .nup in the program's folder, when there is one alone.
fn beside(dir: &Path) -> Option<PathBuf> {
    let names = std::fs::read_dir(dir).ok()?.flatten().map(|e| e.path());
    let mut nups = names.filter(|p| p.extension().is_some_and(|e| e.eq_ignore_ascii_case("nup")) && p.is_file());
    nups.next().filter(|_| nups.next().is_none())
}

/// A page's button, by its index; the last one when it was closed or no window could open.
fn ask(title: &str, text: &str, buttons: &[&str]) -> usize {
    let page = Page { title, text, block: None, buttons };
    crate::after::ui().page(&page).ok().flatten().unwrap_or(buttons.len() - 1)
}

/// The game's folder's log of its last build, redacted.
fn last_log(version: &Path, profile: &Path) -> (PathBuf, Option<String>) {
    let folder = play::game_folder(version, play::mods_stamp(profile).as_deref());
    let log = folder.join(crate::play::LOG);
    let who = crash::redact::Who::here();
    let text = std::fs::read(&log).ok().map(|t| who.redact(&String::from_utf8_lossy(&t)));
    (log, text)
}

/// A log's last lines in a window, with Copy (all of it) and its folder.
pub fn show_log(log: &Path, text: Option<String>) {
    let Some(text) = text else {
        ask("TotK NS2E: the build's log", "There is no log of a build yet.", &["Close"]);
        return;
    };
    let lines: Vec<&str> = text.lines().collect();
    // (as many as the page shows without scrolling: the end is what tells why a build stopped)
    let tail = lines[lines.len().saturating_sub(18)..].join("\n");
    loop {
        let page = Page {
            title: "TotK NS2E: the build's log",
            text: "Its last lines; Copy takes all of it. Your name and home folder are taken out of what is copied.",
            block: Some(&tail),
            buttons: &["Copy", "Open the log folder", "Close"],
        };
        match crate::after::ui().page(&page) {
            Ok(Some(0)) => {
                crash::desk::clipboard(&text);
            }
            Ok(Some(1)) => {
                crash::desk::open_folder(&log.parent().unwrap_or(log).display().to_string());
            }
            _ => return,
        }
    }
}

fn places() -> storage::Places {
    let cache = layout::cache_root(build_driver::env_os);
    storage::Places { store: layout::store_root(None, &cache, build_driver::env), cache }
}

/// The setup window's questions answered for the game in `version`. `rebuild` is set when only a build can repair it.
/// `options`: a game that is set up, where only what is wrong with the PC is said and nothing is refused for it.
fn host(s: &Start, options: bool, rebuild: Arc<AtomicBool>) -> SetupHost {
    let (exe, version, profile) = (s.exe.to_path_buf(), s.version.to_path_buf(), s.profile.to_path_buf());
    let release = s.release.map(String::from);
    let (pc, own, is_release) = (Pc::here(), version.clone(), s.release.is_some());
    let mine = release.clone();
    SetupHost {
        check: Arc::new(game_check),
        held: Arc::new(move |dir| held(dir, mine.as_deref())),
        folder: Arc::new(move |dir, portable| {
            let l = home::look(dir, &layout::cache_root(build_driver::env_os), portable);
            home::judge(dir, home::same(dir, &own), portable, &pc, &l, release.as_deref())
        }),
        within: Arc::new(home::within),
        pc: Arc::new(move || {
            let facts = crate::pc::Facts {
                lacks: crate::pc::lacks(),
                memory: build_core::total_memory(),
                probe: crate::doctor::ask_vulkan(&exe),
            };
            // (the card the game draws on)
            let made = match &facts.probe {
                crate::doctor::Probe::Answered(v) => {
                    crate::doctor::picked(&v.gpus).and_then(|g| made_for(g.vendor, &g.name))
                }
                crate::doctor::Probe::Failed(_) => None,
            };
            let fits = |u| if made == Some(u) { "Made for your card" } else { "" };
            let (mut said, mut blocked) = crate::pc::judge(&facts, is_release);
            if options {
                said.retain(|s| !matches!(s, FolderSaid::Good(_)));
                blocked.clear();
            }
            PcFound { fits: OFFERED.iter().copied().map(|u| fits(u).to_string()).collect(), said, blocked }
        }),
        usage: Arc::new(|| format!("{:.1} GB", storage::clearable(&places()) as f64 / 1e9)),
        tool: Arc::new(move |t, say| tool(t, &version, &profile, &rebuild, say)),
    }
}

/// A tool of the setup options. `say`: a word in the window while it is at work.
fn tool(t: Tool, version: &Path, profile: &Path, rebuild: &AtomicBool, say: &dyn Fn(String)) -> ToolEnd {
    let opened = |dir: PathBuf| {
        let there = dir.is_dir() && crash::desk::open_folder(&dir.display().to_string());
        ToolEnd::Note(if there { String::new() } else { "This folder is not there yet.".into() })
    };
    // (what changes files: never under a running game or build)
    if matches!(t, Tool::Repair | Tool::Clear | Tool::Remove | Tool::Move | Tool::Bring | Tool::AddMod)
        && ProfileLock::held(profile)
    {
        return ToolEnd::Note("The game is running or being built. Close it first.".into());
    }
    ToolEnd::Note(match t {
        Tool::GameFolder => return opened(version.to_path_buf()),
        Tool::Saves => return opened(profile.join("saves").join("save")),
        Tool::Log => {
            let (log, text) = last_log(version, profile);
            show_log(&log, text);
            String::new()
        }
        Tool::Clear => {
            let at = places();
            let gb = |b: u64| b as f64 / 1e9;
            let text = format!(
                "The builder's files take {:.1} GB: compiled code, unpacked tools and prepared shaders. They can all be \
                 made again, and the next build then takes as long as the first. The game, your saves, settings, mods \
                 and the upscalers' files stay, and so does what was used within the hour.",
                gb(storage::clearable(&at))
            );
            // (only a press of the button clears: Enter, Escape and closing the window keep them)
            let asked = ui::Confirm {
                title: "TotK NS2E: clear the builder's files?",
                lines: &[&text],
                facts: &[],
                accept: "Clear them",
                decline: "Keep them",
            };
            if crate::after::ui().confirm(&asked) != Ok(true) {
                return ToolEnd::Note(String::new());
            }
            format!("{:.1} GB freed.", gb(storage::clear(&at)))
        }
        Tool::Remove | Tool::Move => {
            let done =
                if t == Tool::Remove { crate::tools::remove(version) } else { crate::tools::relocate(version, say) };
            match done {
                Ok(true) => return ToolEnd::Leave,
                Ok(false) => String::new(),
                Err(why) => why,
            }
        }
        Tool::Bring => crate::tools::bring(profile),
        Tool::AddMod => {
            crate::tools::add_mod(version, profile);
            String::new()
        }
        Tool::Repair => repair(version, profile, rebuild).unwrap_or_else(|e| e.to_string()),
        Tool::Import(files) => {
            let cache = layout::cache_root(build_driver::env_os);
            let mut said = Vec::new();
            for f in &files {
                match runtimes::import(f, &cache, cfg!(windows)) {
                    Ok(i) if i.ready.is_empty() => said.push(format!("{} added.", counted(i.files))),
                    Ok(i) => {
                        let names: Vec<_> = i.ready.iter().map(|u| runtimes::label(*u)).collect();
                        said.push(format!("{}: ready. Tick it to build it in.", names.join(", ")));
                    }
                    Err(e) => said.push(e.to_string()),
                }
            }
            said.dedup();
            said.join(" ")
        }
    })
}

/// "1 file", "3 files".
fn counted(files: usize) -> String {
    if files == 1 { "1 file".into() } else { format!("{files} files") }
}

fn repair(version: &Path, profile: &Path, rebuild: &AtomicBool) -> build_core::Result<String> {
    let out = layout::game_folder(&play::game_folder(version, play::mods_stamp(profile).as_deref()));
    let jobs = build_core::jobs::chosen(None, build_driver::env("LONGSHOT_JOBS").as_deref())?;
    let found = verify::verify(&out, jobs)?;
    if found.intact() {
        return Ok("Every file of the game is as it was built.".into());
    }
    let quiet = build_core::report::Reporter::to(build_core::report::Format::Text, Box::new(std::io::sink()));
    let cache = layout::cache_root(build_driver::env_os);
    let put = verify::repair(&out, &layout::default_work(&cache, &out), &found, &quiet)?;
    if verify::verify(&out, jobs)?.intact() {
        return Ok(format!("Repaired: {} put back.", counted(put.len())));
    }
    rebuild.store(true, Ordering::SeqCst);
    Ok("Some files can only be put back by a build. Choose Save and play: it builds the game again.".into())
}

/// The shortcuts as the player wants them: made to the program in `home`, or removed when they are its own. A
/// shortcut deleted by hand comes back only from here. What failed.
pub fn shortcuts(home: &Path, wanted: (bool, bool)) -> Vec<String> {
    let program = home.join(home::program_name());
    let mut failed = Vec::new();
    for (on, at) in [(wanted.0, Known::Desktop), (wanted.1, Known::Programs)] {
        let Some(dir) = shell::known(at) else { continue };
        let link = dir.join(shell::shortcut_name(home::NAME));
        if !on {
            shell::remove_shortcut(&link, &program);
            continue;
        }
        let target = shell::shortcut_target(&link);
        // (one of that name to a program of another name is not the setup's to replace)
        let theirs = link.exists() && target.as_deref().and_then(Path::file_name) != program.file_name();
        let made = if theirs {
            Err(std::io::Error::other("another shortcut has its name"))
        } else {
            let _ = std::fs::create_dir_all(&dir);
            shell::make_shortcut(&link, &program, "The Legend of Zelda: Tears of the Kingdom")
        };
        if let Err(e) = made {
            failed.push(format!("The shortcut {} could not be made: {e}.", link.display()));
        }
    }
    failed
}

/// Which shortcuts to the program in `home` are there.
pub fn shortcuts_there(home: &Path) -> (bool, bool) {
    let program = home.join(home::program_name());
    let there = |at| {
        let link = shell::known(at).map(|d| d.join(shell::shortcut_name(home::NAME)));
        link.and_then(|l| shell::shortcut_target(&l)).is_some_and(|t| home::same(&t, &program))
    };
    (there(Known::Desktop), there(Known::Programs))
}

/// The marker that keeps everything in `home`, there or not.
fn mark_portable(home: &Path, on: bool) -> std::io::Result<()> {
    let marker = home.join(build_core::portable::MARKER);
    match (on, marker.is_file()) {
        (true, false) => std::fs::write(marker, "Keeps TotK NS2E's files in this folder.\r\n"),
        (false, true) => std::fs::remove_file(marker),
        _ => Ok(()),
    }
}

/// The files in the folder `name` of the cache `from` that the cache `to` lacks copied there: what the player
/// downloaded or added by hand, which no build makes again. Best effort: who reads one checks it.
fn carry(name: &str, from: &Path, to: &Path) {
    for (f, _) in tree::walk(&from.join(name)).files {
        let there = to.join(f.strip_prefix(from).unwrap_or(&f));
        if !there.exists() {
            let _ = std::fs::create_dir_all(there.parent().unwrap_or(to));
            let part = build_core::fsx::temporary(&there);
            if std::fs::copy(&f, &part).and_then(|_| std::fs::rename(&part, &there)).is_err() {
                let _ = std::fs::remove_file(&part);
            }
        }
    }
}

/// The place of the builder's files for the game in `home` as the player chose it: `portable`, its own `cache/`, else
/// `user`. `was`: where they were, when the game was there before. `mine`: this program's cache, whose upscalers' files
/// go along. The old `cache/` of a game that is portable no more is said to be left, and returned: [`leave`] empties it.
fn change_place(home: &Path, was: Option<bool>, portable: bool, mine: &Path, user: &Path) -> Option<PathBuf> {
    let own = home.join("cache");
    let place = if portable { &own } else { user };
    if !home::same(mine, place) {
        carry("runtimes", mine, place);
    }
    if portable {
        let _ = std::fs::remove_file(own.join(LEFT));
    }
    if was.is_none_or(|w| w == portable) {
        return None;
    }
    let old = if portable { user } else { &own };
    for name in ["runtimes", "mods"] {
        carry(name, old, place);
    }
    if portable || !own.is_dir() {
        return None;
    }
    let text = "TotK NS2E keeps its files in your user folder now. What is left in this folder can be deleted.\r\n";
    // (one that can't be written: the folder stays the builder's, whole)
    std::fs::write(own.join(LEFT), text).ok().map(|()| own)
}

/// The builder's files in `own`, the `cache/` of the game in `home` until now, removed: the mods' once the same file is
/// in `place`. The mark goes with the last of them.
fn leave(own: &Path, home: &Path, place: &Path) {
    let mods = tree::walk(&own.join("mods"));
    for (f, _) in &mods.files {
        if home::equal(f, &place.join(f.strip_prefix(own).unwrap_or(f))).unwrap_or(false) {
            let _ = tree::remove_file(own, f);
        }
    }
    for d in &mods.dirs {
        tree::remove_empty(own, d);
    }
    crate::remove::empty_cache(own, home);
    if std::fs::read_dir(own).is_ok_and(|e| e.flatten().all(|e| e.file_name() == LEFT)) {
        let _ = std::fs::remove_file(own.join(LEFT));
        tree::remove_empty(home, own);
    }
}

/// The program at `program` run in this one's place, with the game's arguments: its exit status. It is this
/// process's child, as the game it starts is.
fn run_there(program: &Path, args: &[String]) -> i32 {
    let mut c = std::process::Command::new(program);
    // (a command of the program's, `setup`, is its first word)
    let (command, rest) = args.split_at(usize::from(args.first().is_some_and(|a| a == "setup")));
    c.args(command).args(["--output", "user"]).args(rest).current_dir(program.parent().unwrap_or(Path::new(".")));
    match c.status() {
        Ok(s) => s.code().unwrap_or(crate::play::FAILED),
        Err(e) => {
            crate::play::say(&format!("{} could not be started: {e}.", program.display()), true, true);
            crate::play::FAILED
        }
    }
}

/// Where the game is and the room there, said.
fn place(home: &Path) -> String {
    let free = game_files::disk::free_bytes(home).map(|b| format!(", with {} GB free", b >> 30));
    format!("In {}{}.", home.display(), free.unwrap_or_default())
}

/// What an AppImage's player reads when its setup can't open a window: why, and the setup without one.
fn windowless(why: &ui::NoWindow, image: &Path) -> String {
    format!(
        "The setup's window could not open: {}.\n\nWithout it, a terminal sets the game up (whole paths; the AppImage's \
         own folder is read only):\n\n\"{image}\" build --game <your .nup file or dump folder> --profile <a \
         folder>/profile --builds-dir <a folder>/builds\n\nThe same with play in place of build, and no --game, plays it.",
        why.0,
        image = image.display()
    )
}

/// Before a person's play: what is left to choose, asked. `options`: the setup options asked for.
pub fn before(s: &Start, options: bool) -> Next {
    let go = || Next::Play(Box::default(), None);
    let mut kept = Kept::read(s.version);
    let had = Profile::read(s.profile).ok().flatten();
    let there = home::is_home(s.version);
    let choose_folder = s.own && s.release.is_some() && !there;
    if s.own && there {
        settle(s, &mut kept);
    }
    if choose_folder {
        let cache = layout::cache_root(build_driver::env_os);
        let old = kept.folder.clone().filter(|f| home::is_home(f)).or_else(|| home::earlier(&cache));
        if let Some(old) = old
            && let Some(next) = elsewhere(s, &old, &mut kept, options)
        {
            return next;
        }
    } else if s.own
        && !options
        && let (Some(me), Some(built)) = (s.release, home::release_in(s.version))
        && home::newer(&built, me)
        && let Some(next) = older(s, &built, me)
    {
        return next;
    }
    let accepted = had.as_ref().map(Profile::licenses).unwrap_or_default();
    let game = had.as_ref().and_then(|p| p.game_in(s.profile));
    let set = game.as_ref().is_some_and(|g| g.exists());
    let wanted = had.as_ref().map(|p| p.upscalers.clone()).unwrap_or_default();
    let lapsed = wanted.iter().filter_map(|u| vendor(*u)).any(|v| !accepted.contains(&v));
    // (a second start of a game that runs is single.rs's to answer)
    if !options && (ProfileLock::held(s.profile) || (set && !lapsed)) {
        if s.own && s.release.is_some() && kept.folder.as_deref() != Some(s.version) && there {
            kept.folder = Some(s.version.to_path_buf());
            kept.write(s.version);
        }
        // (a newer download started in the game's own folder: the program the shortcuts start is brought up to it. One
        // that can't be now, at a later start)
        if s.own && s.release.is_some() && there && !home::installed(s.exe, s.version) && !ProfileLock::held(s.profile)
        {
            let _ = home::install(s.exe, s.version);
        }
        return go();
    }
    let note = match (&game, set, lapsed) {
        (Some(g), false, _) => format!("Your copy of the game is no longer at {}. Choose it again.", g.display()),
        (_, true, true) if !options => {
            "This version uses newer files of an upscaler, under a licence to accept again. Tick it to keep it.".into()
        }
        _ => String::new(),
    };
    let before = if had.is_some() {
        (wanted, accepted)
    } else {
        let names = kept.upscalers.join(",");
        let held = |v: &Vendor| kept.licenses.get(v.name()).is_some_and(|p| p == v.pin());
        (Upscaler::parse_list(&names).unwrap_or_default(), Vendor::ALL.into_iter().filter(held).collect())
    };
    let marked = s.version.join(build_core::portable::MARKER).is_file();
    let built = built_in(s.version, s.profile, s.release);
    let blocked = crate::doctor::writable(s.version).err().filter(|_| !choose_folder);
    let mut setup = Setup {
        options: there && set,
        game: game.or_else(|| kept.game.clone()).or_else(|| beside(s.version)),
        folder: choose_folder.then(|| home::offered(s.exe, &Pc::here())),
        modules: modules(&before.0, &before.1, &built, &cached()),
        portable: marked || (choose_folder && kept.portable),
        portable_what: if there {
            "The builder's files and the shader cache stay here, not in your user folder. Changing it builds the game \
             and prepares its shaders again, into the new place. Your saves are in this folder either way."
        } else {
            "The builder's files and the shader cache stay with the game, not in your user folder, so you can move the \
             folder or put it on another drive."
        }
        .into(),
        start: kept.start,
        shortcuts: if there { shortcuts_there(s.version) } else { (kept.desktop, kept.menu) },
        spare: kept.spare,
        bring: false,
        takes: if there && set { Default::default() } else { crate::pc::takes(kept.took) },
        place: (if choose_folder { String::new() } else { place(s.version) }, false),
        blocked: blocked
            .map(|e| {
                format!("Nothing can be written in {} ({e}). Move the program to another folder.", s.version.display())
            })
            .unwrap_or_default(),
        note,
    };
    let rebuild = Arc::new(AtomicBool::new(false));
    let host = host(s, setup.options, rebuild.clone());
    loop {
        let (chosen, start) = match crate::after::ui().setup(&setup, &host) {
            // (no window: why, and from an AppImage, whose own folder can hold no game, what to do instead. Elsewhere
            // the play says in text what is missing)
            Err(e) => {
                let image =
                    std::env::var_os("APPIMAGE").filter(|_| home::appimage(s.exe, &|k| std::env::var_os(k)).is_some());
                if let Some(image) = image.filter(|_| choose_folder) {
                    crate::play::say(&windowless(&e, Path::new(&image)), true, true);
                    return Next::Stop(crate::play::NOT_BUILT);
                }
                eprintln!("totk-ns2e: {e}");
                return go();
            }
            Ok(SetupEnd::Left) => return Next::Stop(0),
            Ok(SetupEnd::Closed(c)) => {
                // (kept for the next time; nothing of a portable game goes in the player's own folder)
                if !setup.options && !c.portable {
                    noted(kept, &c).write(s.version);
                }
                return Next::Stop(if setup.options { 0 } else { crate::play::NOT_BUILT });
            }
            Ok(SetupEnd::Play(c)) => (c, true),
            Ok(SetupEnd::Save(c)) => (c, false),
        };
        match done(s, &chosen, start, marked, kept.clone(), rebuild.load(Ordering::SeqCst)) {
            Ok(next) => return next,
            Err(why) => {
                // (the window again, as it was left)
                let accepted = settings(&chosen).licenses.unwrap_or_default();
                setup.modules = modules(&ticked(&chosen), &accepted, &built, &cached());
                setup.folder = chosen.folder.clone();
                (setup.game, setup.portable, setup.start) = (Some(chosen.game.clone()), chosen.portable, chosen.start);
                (setup.shortcuts, setup.spare, setup.note) = (chosen.shortcuts, chosen.spare, why);
                setup.bring = chosen.bring;
            }
        }
    }
}

/// What is left of a move, and of the version before: the old folder's program removed, and the saves copied before
/// this release plays them for the first time.
fn settle(s: &Start, kept: &mut Kept) {
    if let Some(old) = kept.old.clone()
        && home::same(s.exe, &s.version.join(home::program_name()))
        && crate::relocate::tidy(&old, s.exe)
    {
        kept.old = None;
        kept.write(s.version);
    }
    let updates = matches!((s.release, home::release_in(s.version)), (Some(me), Some(built)) if built != me);
    if updates
        && !ProfileLock::held(s.profile)
        && let Err(why) = crate::saves::back_up(s.profile)
    {
        // (an update writes nothing in the saves: one without the copy is no reason not to play)
        crate::output::log(format!("the saves were not backed up before the update: {why}"));
    }
}

/// The window's choices put in place, in the game's folder, and what follows. What stopped it, for the window.
fn done(s: &Start, c: &Chosen, start: bool, marked: bool, kept: Kept, rebuild: bool) -> Result<Next, String> {
    let chosen_folder = c.folder.clone();
    let to = chosen_folder.clone().unwrap_or_else(|| s.version.to_path_buf());
    let profile = if chosen_folder.is_some() { play::default_profile(&to) } else { s.profile.to_path_buf() };
    // (a game already there: what it remembers stays, but for the window's choices)
    let kept = if chosen_folder.is_some() && home::is_home(&to) { Kept::read(&to) } else { kept };
    let set = settings(c);
    // (whether the builder's files are in the game's folder until now, when a game is there)
    let was = home::is_home(&to).then(|| to.join(build_core::portable::MARKER).is_file());
    let mut left = None;
    let program = {
        // (held while it changes: a game running there, or one being built, keeps everything as it is)
        let held = ProfileLock::take(&profile).map_err(|e| format!("Nothing can be written there: {e}."))?;
        let _held = held.ok_or("The game in that folder is running or being built. Close it, then try again.")?;
        let program = if s.own && s.release.is_some() { home::install(s.exe, &to)? } else { s.exe.to_path_buf() };
        if s.own {
            mark_portable(&to, c.portable).map_err(|e| format!("Nothing can be written there: {e}."))?;
            // (main.rs's installation_cache decides the same at the next start; a cache the environment names stays)
            if std::env::var_os("LONGSHOT_CACHE").is_none() && s.release.is_some() {
                let user = layout::cache_root(|k| if k == "LONGSHOT_CACHE" { None } else { build_driver::env_os(k) });
                let mine = layout::cache_root(build_driver::env_os);
                left = change_place(&to, was, c.portable, &mine, &user).map(|own| (own, user));
            }
        }
        crate::play::profile_for(&profile, &set, &|| None).map_err(|(_, text)| text)?;
        program
    };
    if s.own {
        let mut k = noted(kept, c);
        k.folder = s.release.map(|_| to.clone());
        k.write(&to);
        if was == Some(true) && !c.portable && Kept::read(&to) == k {
            // (the choices are remembered in the player's folder now)
            let _ = std::fs::remove_file(to.join("data/setup.json"));
            tree::remove_empty(&to, &to.join("data"));
        }
        if s.release.is_some() {
            let failed = shortcuts(&to, c.shortcuts);
            if !failed.is_empty() {
                ask("TotK NS2E: a shortcut could not be made", &failed.join("\n\n"), &["Continue"]);
            }
        }
    }
    if c.bring {
        let said = crate::tools::bring(&profile);
        if !said.is_empty() {
            ask("TotK NS2E: your save", &said, &["Continue"]);
        }
    }
    // (gigabytes of files: removed while the next program builds)
    let leaving = left.map(|(own, user)| {
        let to = to.clone();
        std::thread::spawn(move || leave(&own, &to, &user))
    });
    let settled = |code| {
        if let Some(l) = leaving {
            let _ = l.join();
        }
        Ok(Next::Stop(code))
    };
    if !start {
        return settled(0);
    }
    // (another program file, or another place for the builder's files, which is chosen as a program starts)
    if !home::same(&program, s.exe) || (s.own && marked != c.portable) {
        return settled(run_there(&program, s.args));
    }
    // (one the last build left out is tried again)
    let folder = play::game_folder(&to, play::mods_stamp(&profile).as_deref());
    let left_out = build_driver::folder::Record::read(&folder).map(|r| r.left_out).unwrap_or_default();
    let again = left_out.iter().any(|u| ticked(c).contains(u)).then_some(RebuildReason::Upscaler);
    Ok(Next::Play(Box::new(set), rebuild.then_some(RebuildReason::Repair).or(again)))
}

/// The button that shows the release's notes.
const NEWS: &str = "What's new";

/// The game is set up in `old`, not here: played or updated there, or none when the player wants another folder.
fn elsewhere(s: &Start, old: &Path, kept: &mut Kept, options: bool) -> Option<Next> {
    let me = s.release.unwrap_or_default();
    let built = home::release_in(old).unwrap_or_default();
    let theirs = old.join(home::program_name());
    let older = home::newer(&built, me) && theirs.is_file();
    // (the setup options asked of this program are the game's there)
    let args: Vec<String> = options.then(|| "setup".to_string()).into_iter().chain(s.args.iter().cloned()).collect();
    // (an AppImage is started for every play, and is no folder of a game's: the game it set up, at once)
    if built == me && theirs.is_file() && home::appimage(s.exe, &|k| std::env::var_os(k)).is_some() {
        return Some(Next::Stop(run_there(&theirs, &args)));
    }
    let at = old.display();
    let (text, first) = if older {
        (format!("The game in {at} is of a newer version ({built}) than this program ({me})."), "Play the newer one")
    } else if built == me {
        (format!("The game is set up in {at}."), "Play it")
    } else {
        (
            format!(
                "The game is set up in {at}. This program updates it to version {me}. Your saves, settings, mods and \
                 choices stay as they are. {}",
                if kept.spare { crate::pc::takes(kept.took).1 } else { crate::pc::takes(kept.took).0 }
            ),
            "Update the game there",
        )
    };
    let mut buttons = vec![first, "Set up in another folder", "Cancel"];
    if !older && built != me {
        buttons.insert(1, NEWS);
    }
    loop {
        match buttons[ask("TotK NS2E: the game is already set up", &text, &buttons)] {
            NEWS => {
                ask("TotK NS2E: what's new in this version", &crate::tools::news(), &["Back"]);
                continue;
            }
            "Set up in another folder" => return None,
            "Cancel" => return Some(Next::Stop(0)),
            _ => {}
        }
        let program = if older {
            Ok(theirs.clone())
        } else {
            match ProfileLock::take(&play::default_profile(old)) {
                Ok(Some(_held)) => home::install(s.exe, old),
                Ok(None) => Err("The game is running or being built. Close it, then try again.".into()),
                Err(e) => Err(format!("Nothing can be written in {at}: {e}.")),
            }
        };
        match program {
            Ok(p) => {
                if !old.join(build_core::portable::MARKER).is_file() {
                    kept.folder = Some(old.to_path_buf());
                    kept.write(old);
                }
                return Some(Next::Stop(run_there(&p, &args)));
            }
            Err(why) => {
                if ask("TotK NS2E: the game was not updated", &why, &["Try again", "Cancel"]) == 1 {
                    return Some(Next::Stop(0));
                }
            }
        }
    }
}

/// The game here was built by a newer version than this program: said before it is built again by the older one.
fn older(s: &Start, built: &str, me: &str) -> Option<Next> {
    let stable = s.version.join(home::program_name());
    let other = stable.is_file() && !home::same(&stable, s.exe);
    let text = format!(
        "The game here was built by version {built}. This program is the older {me}, and would build it again. Your \
         saves stay as they are."
    );
    let buttons: &[&str] = if other {
        &["Start the newer one", "Build with this one", "Cancel"]
    } else {
        &["Build with this one", "Cancel"]
    };
    match buttons[ask("TotK NS2E: this program is older", &text, buttons)] {
        "Build with this one" => None,
        "Cancel" => Some(Next::Stop(0)),
        _ => Some(Next::Stop(run_there(&stable, s.args))),
    }
}

/// The progress window's Details for a build in `version`: open as they were left, their logs' folder.
pub fn details(version: &Path, log: &Path) {
    let v = version.to_path_buf();
    let kept = Arc::new(Mutex::new(Kept::read(version)));
    crate::after::ui().details(ui::Details {
        open: kept.lock().map(|k| k.details).unwrap_or_default(),
        folder: log.parent().unwrap_or(version).to_path_buf(),
        keep: Some(Arc::new(move |open| {
            let mut k = kept.lock().unwrap_or_else(|e| e.into_inner());
            k.details = open;
            k.write(&v);
        })),
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    fn chosen(modules: &[bool]) -> Chosen {
        Chosen {
            game: "D:\\g.nup".into(),
            folder: None,
            modules: modules.to_vec(),
            portable: false,
            start: true,
            shortcuts: (false, false),
            spare: false,
            bring: false,
        }
    }

    #[test]
    fn an_appimage_without_a_window_says_why_and_what_a_terminal_does() {
        let said =
            windowless(&ui::NoWindow("this PC has no libxkbcommon-x11".into()), Path::new("/home/p/a b.AppImage"));
        assert!(said.starts_with("The setup's window could not open: this PC has no libxkbcommon-x11.\n"), "{said}");
        assert!(said.contains("\"/home/p/a b.AppImage\" build --game "), "{said}");
        // (its options are the program's own)
        for option in ["--profile <", "--builds-dir <"] {
            assert!(said.contains(option), "{said}");
        }
        assert!(!said.contains("RecompLauncher") && !said.contains("longshot-builder"), "{said}");
    }

    #[test]
    fn nothing_is_ticked_or_accepted_but_by_the_player() {
        let none = (vec![], false);
        let modules = |chosen: &[Upscaler], accepted: &[Vendor]| modules(chosen, accepted, &none, &[]);
        assert!(modules(&[], &Vendor::ALL).iter().all(|m| !m.on), "accepted before, not chosen now");
        assert!(
            modules(OFFERED, &[]).iter().all(|m| !m.on || m.licence.is_empty()),
            "its licence not accepted at this pin"
        );
        assert!(modules(OFFERED, &[]).iter().all(|m| m.licence.is_empty() == m.url.is_empty()));
        assert!(modules(OFFERED, &[]).iter().all(|m| !m.licence.is_empty() || !cfg!(windows)));
        assert_eq!(modules(&[Upscaler::Fsr4], &[Vendor::Amd]).iter().filter(|m| m.on).count(), 1);
        // (one that is there says so, and is still not ticked by it)
        let there = super::modules(&[], &Vendor::ALL, &(vec![Upscaler::Dlss], true), &[Upscaler::Fsr4]);
        let said: Vec<_> = there.iter().map(|m| (m.size.as_str(), m.installed, m.on)).collect();
        assert_eq!(said[0], ("Installed (310.9.16)", true, false));
        let fsr4 = if cfg!(windows) { "Its files are on this PC" } else { "Your own library" };
        assert_eq!(said[1], (fsr4, false, false));
        if cfg!(windows) {
            assert!(said[2].0.ends_with(" MB download"));
        } else {
            assert_eq!(said.len(), 2, "no XeSS on Linux");
        }
        assert_eq!(super::modules(&[], &[], &(vec![Upscaler::Dlss], false), &[])[0].size, "Installed");
        let none = settings(&chosen(&[false; 3]));
        assert_eq!((none.upscalers, none.licenses), (Some(vec![]), Some(vec![])));
        let one = settings(&chosen(&[false, true, false]));
        let amd = if cfg!(windows) { vec![Vendor::Amd] } else { vec![] };
        assert_eq!((one.upscalers, one.licenses), (Some(vec![Upscaler::Fsr4]), Some(amd)));
    }

    #[test]
    fn the_upscalers_files_go_with_the_builder_s() {
        let d = crate::home::tests::scratch("carry");
        std::fs::create_dir_all(d.join("a/runtimes/folder")).unwrap();
        std::fs::write(d.join("a/runtimes/x.dll"), "x").unwrap();
        for _ in 0..2 {
            carry("runtimes", &d.join("a"), &d.join("b"));
        }
        assert_eq!(crate::home::tests::tree(&d.join("b")), [(d.join("b/runtimes").join("x.dll"), b"x".to_vec())]);
        assert!(d.join("a/runtimes/x.dll").is_file());
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn the_builder_s_files_change_place_with_the_box_and_the_players_go_along() {
        let d = crate::home::tests::scratch("place");
        let (home, user, mine) = (d.join("game"), d.join("user/cache"), d.join("setup/cache"));
        let own = home.join("cache");
        let put = |p: PathBuf, text: &str| {
            std::fs::create_dir_all(p.parent().unwrap()).unwrap();
            std::fs::write(p, text).unwrap();
        };
        put(own.join("store/compile/v1/objects/aa"), "object");
        put(own.join("pipeline_states/6f/played.bin"), "states");
        put(own.join("mods/blobs/ab/abcd"), "a mod");
        put(own.join("runtimes/x.dll"), "x");
        put(mine.join("runtimes/y.dll"), "y");
        // (a game set up for the first time: the files the player gave the setup, not another game's mods)
        put(user.join("mods/blobs/other"), "another game's");
        assert_eq!(change_place(&d.join("new"), None, true, &user, &user), None);
        assert!(!d.join("new/cache/mods").exists());
        assert_eq!(change_place(&home, Some(true), true, &mine, &user), None, "the box as it was");
        assert!(own.join("runtimes/y.dll").is_file() && !own.join(LEFT).exists());
        // the box unticked: the folder is no cache any more, whatever stays in it
        assert_eq!(change_place(&home, Some(true), false, &mine, &user), Some(own.clone()));
        assert!(own.join(LEFT).is_file());
        for (f, text) in [("mods/blobs/ab/abcd", "a mod"), ("runtimes/x.dll", "x"), ("runtimes/y.dll", "y")] {
            assert_eq!(std::fs::read_to_string(user.join(f)).unwrap(), text);
        }
        put(own.join("mods/blobs/only here"), "not copied");
        leave(&own, &home, &user);
        let names = |d: &Path| crate::home::tests::tree(d).into_iter().map(|f| f.0).collect::<Vec<_>>();
        assert_eq!(names(&own), [own.join("mods/blobs/only here"), own.join(LEFT)], "nothing of the player's is lost");
        std::fs::remove_file(own.join("mods/blobs/only here")).unwrap();
        leave(&own, &home, &user);
        assert!(!own.exists() && home.is_dir());
        // and ticked again
        assert_eq!(change_place(&home, Some(false), true, &user, &user), None);
        assert_eq!(std::fs::read_to_string(own.join("mods/blobs/ab/abcd")).unwrap(), "a mod");
        assert!(user.join("mods/blobs/ab/abcd").is_file() && !own.join(LEFT).exists());
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_card_is_told_its_own_upscaler_alone() {
        assert_eq!(made_for(0x10de, "NVIDIA GeForce RTX 4070"), Some(Upscaler::Dlss));
        assert_eq!(made_for(0x10de, "NVIDIA GeForce GTX 1660"), None);
        assert_eq!(made_for(0x1002, "AMD Radeon RX 9070 XT"), Some(Upscaler::Fsr4));
        assert_eq!(made_for(0x1002, "AMD Radeon RX 6900 XT"), None);
        assert_eq!(made_for(0x8086, "Intel(R) Arc(TM) B580 Graphics"), Some(Upscaler::Xess));
    }

    #[test]
    fn the_choices_put_in_place_leave_a_profile_s_saves_alone() {
        let d = crate::home::tests::scratch("done");
        let (exe, to) = (d.join("TotK-NS2E-Setup-0.6.0.exe"), d.join("game"));
        std::fs::write(&exe, "program").unwrap();
        let save = to.join("profile/saves/save/slot_00/progress.sav");
        std::fs::create_dir_all(save.parent().unwrap()).unwrap();
        std::fs::write(&save, "hours").unwrap();
        std::fs::write(d.join("g.nup"), "x").unwrap();
        let version = exe.parent().unwrap().to_path_buf();
        // (own, but no release: no program copied, no shortcut made, nothing remembered of the player's)
        let s = Start { exe: &exe, version: &version, profile: &to, release: None, own: true, args: &[] };
        let mut c = chosen(&[true, false, false]);
        (c.game, c.folder, c.portable) = (d.join("g.nup"), Some(to.clone()), true);
        let next = done(&s, &c, false, false, Kept::default(), false).unwrap();
        assert!(matches!(next, Next::Stop(0)));
        let p = Profile::read(&to.join("profile")).unwrap().unwrap();
        assert_eq!((p.licenses(), p.upscalers), (vec![Vendor::Nvidia], vec![Upscaler::Dlss]));
        assert!(to.join("portable.txt").is_file() && to.join("data/setup.json").is_file());
        assert_eq!(std::fs::read_to_string(&save).unwrap(), "hours");
        // (a newer setup pointed at that folder starts from its choices, not from its own: portable stays, and DLSS)
        let there = held(&to, None).unwrap();
        assert_eq!(
            (there.game.as_deref(), there.portable, there.start),
            (Some(d.join("g.nup").as_path()), true, c.start)
        );
        assert_eq!(there.modules.iter().map(|m| m.on).collect::<Vec<_>>(), [true, false, false][..OFFERED.len()]);
        assert_eq!(held(&d.join("nothing"), None), None);
        std::fs::rename(d.join("g.nup"), d.join("moved.nup")).unwrap();
        assert_eq!(held(&to, None).unwrap().game, None, "a game file that is gone is chosen again");
        std::fs::rename(d.join("moved.nup"), d.join("g.nup")).unwrap();
        // (what no window shows is that game's too: its log left open, how long its build took)
        Kept { details: true, took: Some((300, false)), ..Kept::read(&to) }.write(&to);
        done(&s, &c, false, false, Kept::default(), false).unwrap();
        assert_eq!((Kept::read(&to).details, Kept::read(&to).took), (true, Some((300, false))));
        // (while it is held, by a game or a build, nothing changes)
        let held = ProfileLock::take(&to.join("profile")).unwrap().unwrap();
        c.portable = false;
        assert!(done(&s, &c, false, false, Kept::default(), false).is_err());
        assert!(to.join("portable.txt").is_file());
        drop(held);
        done(&s, &c, false, false, Kept::default(), false).unwrap();
        assert!(!to.join("portable.txt").exists());
        assert_eq!(std::fs::read_to_string(&save).unwrap(), "hours");
        let _ = std::fs::remove_dir_all(&d);
    }
}
