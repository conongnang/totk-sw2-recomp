//! The profile's cheat files read for the build: each cheat that writes the game's code becomes instructions the lift
//! compiles beside the game's own, behind a flag (`cheat_code`). Every mod's file is read, switched on or off, so that
//! switching a mod or a cheat needs no build; no flag is on until the player switches its cheat on.

use crate::nso::Nso;
use cheat_code::table::{Cheat, Site, What};
use cheat_code::{Converted, FLAGS_MAX, Port, Space, Table};
use std::path::{Path, PathBuf};

/// The largest cheat file read (the cheats mod's own limit).
const FILE_BYTES_MAX: u64 = 4 << 20;

/// The folders in `dir`, by name, but the hidden ones.
fn folders(dir: &Path) -> Vec<(String, PathBuf)> {
    let mut out: Vec<(String, PathBuf)> = std::fs::read_dir(dir)
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| e.path().is_dir())
        .filter_map(|e| Some((e.file_name().into_string().ok()?, e.path())))
        .filter(|(n, _)| !n.starts_with('.'))
        .collect();
    out.sort();
    out
}

/// The mods of `mods` (a profile's `mods/`) that may bring cheats, as the game finds them (`api`'s
/// `ModApi::cheat_files`): each folder there and in `contents/<title>/`, but a manifest mod's.
fn cheat_mods(mods: &Path) -> Vec<(String, PathBuf)> {
    let mut out = Vec::new();
    for (name, dir) in folders(mods) {
        if name.eq_ignore_ascii_case("contents") {
            out.extend(folders(&dir).iter().flat_map(|(_, title)| folders(title)));
        } else {
            out.push((name, dir));
        }
    }
    out.retain(|(_, dir)| !dir.join("mod.toml").exists());
    out
}

/// The file `name` of `dir`, whatever its case.
fn file(dir: &Path, name: &str) -> Option<PathBuf> {
    let mut found: Vec<PathBuf> = std::fs::read_dir(dir)
        .ok()?
        .flatten()
        .filter(|e| e.file_name().to_str().is_some_and(|n| n.eq_ignore_ascii_case(name)))
        .map(|e| e.path())
        .collect();
    found.sort();
    found.into_iter().next()
}

/// The game's built-in code cheats (`cheat_code::builtin`) and those of the profile at `profile` (`None`: no more) for
/// the game of `main`, each with a flag of its own.
/// What was read, and each cheat not built with why, goes to `log`.
#[must_use]
pub fn collect(main: &Nso, profile: Option<&Path>, log: &mut dyn FnMut(String)) -> Table {
    let mut table = Table::default();
    let id = main.build_id.get(..16).unwrap_or_default().to_ascii_uppercase();
    let port = cheat_code::port::for_build(&id).filter(|p| fits(main, p, log));
    if let Some(text) = port.and_then(|_| cheat_code::builtin::text(&id)) {
        add(&mut table, main, "built-in", text.as_bytes(), None, log);
    }
    let Some(profile) = profile else { return table };
    for (name, dir) in cheat_mods(&profile_mods::mods(&profile_mods::Layout::new(profile))) {
        let dir = dir.join("cheats");
        let own = file(&dir, &format!("{id}.txt")).map(|f| (f, None));
        let Some((path, port)) = own.or_else(|| port.and_then(|p| Some((file(&dir, &p.file_name())?, Some(p))))) else {
            continue;
        };
        let small = std::fs::metadata(&path).is_ok_and(|m| m.len() <= FILE_BYTES_MAX);
        let Some(text) = small.then(|| std::fs::read(&path).ok()).flatten() else {
            log(format!("cheats: {name}: {} cannot be read", path.display()));
            continue;
        };
        add(&mut table, main, &name, &text, port, log);
    }
    table
}

/// Whether the game's instructions are where the table of `port` says: else no address of its is one here.
fn fits(main: &Nso, port: &Port, log: &mut dyn FnMut(String)) -> bool {
    let wrong = port.places().find(|&(at, word)| word_at(main, at) != word);
    if let Some((at, _)) = wrong {
        log(format!("cheats: main+{at:X} is not as the {} table has it: its cheats are left out", port.name));
    }
    wrong.is_none()
}

fn word_at(main: &Nso, at: u64) -> u32 {
    let b = usize::try_from(at).ok().and_then(|o| main.image.get(o..o.checked_add(4)?));
    b.map_or(0, |b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]))
}

fn add(table: &mut Table, main: &Nso, name: &str, text: &[u8], port: Option<&Port>, log: &mut dyn FnMut(String)) {
    let word = |at: u64| word_at(main, at);
    let [code, rodata, _] = &main.segments;
    let space = Space { word: &word, text_end: code.offset + code.size, code_end: rodata.offset };
    let (mut built, mut known) = (0usize, 0usize);
    for cheat in cheat_code::parse(text, name) {
        // (one that cannot be brought over is said by the game, which does the same)
        let words = match port.map(|p| p.translate(&cheat.words)) {
            Some(Ok(w)) => w,
            Some(Err(_)) => continue,
            None => cheat.words,
        };
        let content = cheat_code::content(&words);
        if table.get(content).is_some() {
            known += 1;
            continue;
        }
        let flags = table.cheats.iter().filter(|c| matches!(c.what, What::Built { .. })).count();
        let what = match cheat_code::convert(&words, &space) {
            Ok(Converted::Data) => continue,
            Ok(Converted::Restore) => What::Restore,
            Ok(Converted::Code { .. }) if flags >= FLAGS_MAX => {
                What::Left(format!("past the {FLAGS_MAX} a build takes"))
            }
            Ok(Converted::Code { buttons, sites }) => {
                built += 1;
                let sites = sites.into_iter().map(|(offset, code)| Site { offset, own: word(offset), code });
                What::Built { flag: flags as u16, buttons, sites: sites.collect() }
            }
            Err(why) => What::Left(why),
        };
        if let What::Left(why) = &what {
            log(format!("cheats: {name}/{}: not built: {why}", cheat.name));
        }
        table.cheats.push(Cheat { content, name: cheat.name, what });
    }
    let from = port.map_or_else(String::new, |p| format!(" (made for {}, brought over)", p.name));
    let again = if known > 0 { format!(", {known} more built already") } else { String::new() };
    log(format!("cheats: {name}: {built} cheats that change the game's code built in{from}{again}"));
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn each_mods_file_gives_its_code_cheats_a_flag_once() {
        let mut main = Nso::parse("main".into(), &crate::nso::tests::synthetic(0xe0, false)).unwrap();
        main.build_id = "0123456789abcdef0123456789abcdef01234567".into();
        let id = main.build_id[..16].to_ascii_lowercase();
        let dir = std::env::temp_dir().join(format!("longshot-cheats-{}", std::process::id()));
        let mods = profile_mods::mods(&profile_mods::Layout::new(&dir));
        let put = |m: &str, text: &str| {
            let d = mods.join(m).join("cheats");
            std::fs::create_dir_all(&d).unwrap();
            std::fs::write(d.join(format!("{id}.TXT")), text).unwrap();
        };
        let own = word_at(&main, 0x48);
        put(
            "a",
            &format!(
                "[On]\n04000000 00000048 52800060\n[Back]\n04000000 00000048 {own:08X}\n[Data]\n04100000 00000000 00000001\n"
            ),
        );
        put("contents/0100F2C0115B6000/b", "[Same]\n04000000 00000048 52800060\n[Two]\n04000000 00000048 52800020\n");
        put("manifest", "[Never]\n04000000 00000048 52800040\n");
        std::fs::write(mods.join("manifest/mod.toml"), "").unwrap();
        let table = collect(&main, Some(&dir), &mut |_| {});
        std::fs::remove_dir_all(&dir).unwrap();
        let flags: Vec<(&str, Option<u16>)> = table
            .cheats
            .iter()
            .map(|c| (c.name.as_str(), if let What::Built { flag, .. } = c.what { Some(flag) } else { None }))
            .collect();
        assert_eq!(flags, [("On", Some(0)), ("Back", None), ("Two", Some(1))]);
        assert_eq!(collect(&main, None, &mut |_| {}), Table::default());
    }
}
