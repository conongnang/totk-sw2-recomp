//! The setup options' tools that ask before they act: the game removed (remove.rs), moved (relocate.rs), and a save
//! brought in (saves.rs), each with its pages.

use crate::home;
use crate::kept::Kept;
use crate::relocate;
use crate::remove::{self, Where};
use crate::saves::{self, Save};
use crash::flow::Page;
use std::path::{Path, PathBuf};
use ui::{Confirm, FolderSaid, Row};

fn size(bytes: u64) -> String {
    match bytes {
        b if b >= 1_000_000_000 => format!("{:.1} GB", b as f64 / 1e9),
        b => format!("{} MB", b.div_ceil(1_000_000)),
    }
}

/// The first of `paths`, and how many more.
fn some(paths: &[PathBuf]) -> String {
    let names: Vec<_> = paths.iter().take(4).map(|p| p.display().to_string()).collect();
    let more = paths.len().saturating_sub(names.len());
    names.join("\n") + &if more > 0 { format!("\nand {more} more") } else { String::new() }
}

/// A page with "Open the folder" and "Close".
fn ended(title: &str, text: &str, block: &str, folder: &Path) {
    let there = folder.is_dir();
    let buttons: &[&str] = if there { &["Open the folder", "Close"] } else { &["Close"] };
    let page = Page { title, text, block: Some(block).filter(|b| !b.is_empty()), buttons };
    if crate::after::ui().page(&page) == Ok(Some(0)) && there {
        crash::desk::open_folder(&folder.display().to_string());
    }
}

/// The game in `home` removed, once the player accepted the list; whether it was. What is said when it was not.
pub fn remove(home: &Path) -> Result<bool, String> {
    let plan = remove::plan(&Where::here(home))?;
    let (goes, players) = plan.bytes();
    let mut facts: Vec<(&str, String)> =
        plan.goes.iter().filter(|g| g.bytes() > 0).map(|g| (g.what, size(g.bytes()))).collect();
    facts.push(("In all", size(goes)));
    let facts: Vec<_> = facts.iter().map(|(k, v)| (*k, v.as_str())).collect();
    let at = home.display().to_string();
    let row = Row {
        text: format!("Remove my saves, settings and mods too ({})", size(players)),
        detail: "Off: they stay in the folder, and a game set up there again goes on with them.".into(),
        place: String::new(),
        on: false,
    };
    let asked = Confirm {
        title: "TotK NS2E: remove the game?",
        lines: &[
            &format!("This removes TotK NS2E from {at}, with its shortcuts."),
            "Your copy of the game (.nup) and every file the setup did not make stay where they are.",
        ],
        facts: &facts,
        accept: "Remove the game",
        decline: "Keep it",
    };
    let ui = crate::after::ui();
    let Ok(Some(on)) = ui.confirm_rows(&asked, &[row], false) else { return Ok(false) };
    let players = on == [true];
    if players {
        let profile = plan.profile.display().to_string();
        let newest = saves::find(&saves::of(&plan.profile)).into_iter().next().map(|s| s.said());
        let newest = newest.unwrap_or_else(|| "none".into());
        let sure = Confirm {
            title: "TotK NS2E: remove your saves too?",
            lines: &["Your saves, their backups, your settings and your mods would be gone for good. No copy is kept."],
            facts: &[("Folder", &profile), ("Saves", newest.lines().next().unwrap_or_default())],
            accept: "Remove them for good",
            decline: "Go back",
        };
        if ui.confirm(&sure) != Ok(true) {
            return Ok(false);
        }
    }
    let held = remove::hold(&plan)?;
    crate::setup::shortcuts(home, (false, false));
    let done = remove::remove(&plan, players, held);
    let mut text = format!("The game is removed: {} freed.", size(done.bytes));
    if home.is_dir() {
        text += if players {
            " What is left in its folder is not the setup's."
        } else {
            " Your saves, settings and mods are still in its folder."
        };
    }
    if !done.left.is_empty() {
        text += " These files were in use and stayed (this program can't remove itself while it runs). Delete them by \
                 hand once this window is closed:";
    }
    ended("TotK NS2E: the game is removed", &text, &some(&done.left), home);
    Ok(true)
}

/// The game in `home` moved to a folder the player chooses; whether it was. What is said when it was not. `say`: how far
/// it is, in the window.
pub fn relocate(home: &Path, say: &dyn Fn(String)) -> Result<bool, String> {
    let Some(to) = ui::choose_folder("Choose where the game goes").map(|f| home::within(&f)) else { return Ok(false) };
    let portable = home.join(build_core::portable::MARKER).is_file();
    let cache = build_driver::layout::cache_root(build_driver::env_os);
    let warned = match home::judge(&to, false, portable, &home::Pc::here(), &home::look(&to, &cache, portable), None) {
        FolderSaid::Bad(why) => return Err(why),
        FolderSaid::Warn(text) => text,
        FolderSaid::Good(_) => String::new(),
    };
    let plan = relocate::plan(&Where::here(home), &to)?;
    let (from, there) = (home.display().to_string(), to.display().to_string());
    let asked = Confirm {
        title: "TotK NS2E: move the game?",
        lines: &[
            "The game is copied with its saves, settings and mods, every copied file is checked, and only then the old \
             one is removed. If anything goes wrong before that, it stays as it is. This can take some minutes.",
            "Your copy of the game (.nup) stays where it is.",
            &warned,
        ][..if warned.is_empty() { 2 } else { 3 }],
        facts: &[("From", &from), ("To", &there), ("To copy", &size(plan.bytes()))],
        accept: "Move it",
        decline: "Leave it",
    };
    if crate::after::ui().confirm(&asked) != Ok(true) {
        return Ok(false);
    }
    let links = crate::setup::shortcuts_there(home);
    let all = size(plan.bytes());
    let moving =
        |n: u64| format!("Moving the game: {} of {all} copied and checked. Please leave this window open.", size(n));
    say(moving(0));
    let done = relocate::relocate(&plan, &|n| say(moving(n)), || {
        say("The copy is whole. Removing the old one...".into());
        let k = Kept { folder: Some(to.clone()), old: Some(home.join(home::program_name())), ..Kept::read(home) };
        k.write(&to);
        if Kept::read(&to) == k { Ok(()) } else { Err("The game's new folder could not be remembered.".into()) }
    })?;
    crate::setup::shortcuts(home, (false, false));
    let failed = crate::setup::shortcuts(&to, links);
    let mut text = format!("The game is in {there} now: start it there");
    text += if links == (false, false) { "." } else { ", or from its shortcut." };
    for f in &failed {
        text += &format!(" {f}");
    }
    if !done.left.is_empty() {
        text += " These files were in use and stayed in the old folder. The old program goes by itself the next time \
                 you start the game:";
    }
    ended("TotK NS2E: the game is moved", &text, &some(&done.left), &to);
    Ok(true)
}

/// A save found, as the player sees it.
fn row(s: &Save, on: bool) -> Row {
    let name = if s.program.is_empty() { "The folder you chose" } else { &s.program };
    Row { text: name.into(), detail: s.said(), place: s.dir.display().to_string(), on }
}

/// A save chosen among those found on this PC, or in a folder the player names, and brought into `profile`. What came
/// of it ("" when the player left it).
pub fn bring(profile: &Path) -> String {
    let roaming = std::env::var_os("APPDATA").filter(|v| !v.is_empty()).map(PathBuf::from);
    let mut found = roaming.map(|r| saves::known(&r)).unwrap_or_default();
    let mut said = String::new();
    loop {
        let mut rows: Vec<Row> = found.iter().enumerate().map(|(i, s)| row(s, i == 0)).collect();
        rows.push(Row {
            text: "Another folder...".into(),
            detail: "TotK Recomp's folder, an emulator's data folder, or a save a console's save manager wrote.".into(),
            place: String::new(),
            on: found.is_empty(),
        });
        let first =
            if said.is_empty() { "Choose the save to copy. The one it comes from is not changed." } else { &said };
        let has = "The save you have here is replaced by it, and kept as a backup in profile\\save-backups.";
        let asked = Confirm {
            title: "TotK NS2E: bring a save",
            lines: &[first, has][..1 + usize::from(saves::has(profile))],
            facts: &[],
            accept: "Continue",
            decline: "Cancel",
        };
        let Ok(Some(on)) = crate::after::ui().confirm_rows(&asked, &rows, true) else { return String::new() };
        let i = on.iter().position(|o| *o).unwrap_or(found.len());
        if let Some(s) = found.get(i) {
            match saves::bring(profile, &s.dir) {
                Ok(None) => return "The save is here: choose Continue or Load in the game.".into(),
                Ok(Some(b)) => {
                    return format!(
                        "The save is here: choose Continue or Load in the game. The one before it is kept in {}.",
                        b.display()
                    );
                }
                Err(why) => said = why,
            }
            continue;
        }
        let Some(dir) = ui::choose_folder("Choose the folder with the save") else { continue };
        let there = saves::find(&dir);
        said = String::new();
        if there.is_empty() {
            said = format!("There is no save of this game in {}. Choose another folder.", dir.display());
        }
        found.retain(|f| !there.iter().any(|t| t.dir == f.dir));
        found.splice(0..0, there);
    }
}

/// A mod the player chooses, a folder or an archive, put into `profile` and switched on, and what came of it on a page.
pub fn add_mod(version: &Path, profile: &Path) {
    let mut said = String::new();
    let mut file = true;
    loop {
        let row =
            |text: &str, detail: &str, on| Row { text: text.into(), detail: detail.into(), place: String::new(), on };
        let rows = [
            row(
                "A .zip or .lsmod file",
                "As it was downloaded. Unpack a .7z or .rar file first and choose its folder.",
                file,
            ),
            row(
                "A folder",
                "The mod's own folder, or one with it inside, such as the atmosphere folder a mod for the console comes in.",
                !file,
            ),
        ];
        let first = if said.is_empty() {
            "Mods for this game, and mods for the first Switch's version that only change the game's files (texts, \
             fonts, models, textures), are copied into your profile. Nothing you choose is changed."
        } else {
            &said
        };
        let asked = Confirm {
            title: "TotK NS2E: add a mod",
            lines: &[first],
            facts: &[],
            accept: "Choose...",
            decline: "Cancel",
        };
        let Ok(Some(on)) = crate::after::ui().confirm_rows(&asked, &rows, true) else { return };
        file = on.first() == Some(&true);
        let chosen = if file {
            ui::choose_file("Choose the mod's file", "Mods", &["zip", "lsmod"])
        } else {
            ui::choose_folder("Choose the mod's folder")
        };
        let Some(path) = chosen else { continue };
        let cache = build_driver::layout::cache_root(build_driver::env_os);
        // (adding a mod plays nothing and grants nothing)
        let play = |_: build_driver::modhook::PlayRequest| std::process::ExitCode::FAILURE;
        let confirm = |_: &build_driver::modhook::Confirmation| false;
        let out = build_driver::modhook::Output::User;
        let cx = build_driver::modhook::BuilderCx::resolve(version, Some(profile), cache, out, &play, &confirm);
        match build_driver::modhook::add_chosen(&path, &cx) {
            Ok(text) => return ended("TotK NS2E: the mod is added", &text, "", &profile.join("mods")),
            Err(why) => said = format!("This could not be added: {why}"),
        }
    }
}

/// What is new in this version, from the release's notes: their own text, without its marks.
pub fn news() -> String {
    const NOTES: &str = include_str!("../../../../.github/release-notes.md");
    let part = NOTES.split("## What's new").nth(1).unwrap_or_default();
    let part = part.split("\n## ").next().unwrap_or_default();
    let mut out = String::new();
    for line in part.trim().lines() {
        // (a line is wrapped by hand in the notes, and by the window here)
        match line.trim() {
            "" => out.push_str("\n\n"),
            l if l.starts_with("- ") => {
                out.truncate(out.trim_end().len());
                out.push_str("\n\n");
                out.push_str(&l[2..]);
            }
            l => {
                if !out.is_empty() && !out.ends_with('\n') {
                    out.push(' ');
                }
                out.push_str(l);
            }
        }
    }
    unlinked(&out.replace("**", "").replace('`', ""))
}

/// `[text](address)` as its text.
fn unlinked(s: &str) -> String {
    let mut out = String::new();
    let mut rest = s;
    while let Some(mid) = rest.find("](") {
        let (Some(open), Some(end)) = (rest[..mid].rfind('['), rest[mid..].find(')')) else { break };
        out.push_str(&rest[..open]);
        out.push_str(&rest[open + 1..mid]);
        rest = &rest[mid + end + 1..];
    }
    out + rest
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_news_are_the_notes_words_alone() {
        assert_eq!(unlinked("a [b c](https://x/y) d [e](f)."), "a b c d e.");
        assert_eq!(unlinked("a ](b"), "a ](b");
        let n = news();
        assert!(n.len() > 40, "the release's notes have a \"What's new\"");
        for mark in ["**", "](", "$repository", "##", "\n\n\n"] {
            assert!(!n.contains(mark), "{mark}: {n}");
        }
    }

    #[test]
    fn what_is_left_is_named_shortly() {
        let p: Vec<PathBuf> = (0..6).map(|n| PathBuf::from(format!("f{n}"))).collect();
        assert_eq!(some(&p), "f0\nf1\nf2\nf3\nand 2 more");
        assert_eq!((some(&p[..1]), some(&[])), ("f0".into(), String::new()));
        assert_eq!((size(1), size(2_500_000_000)), ("1 MB".into(), "2.5 GB".into()));
    }
}
