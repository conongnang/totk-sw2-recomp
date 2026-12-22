//! The profile's cheats that write the game's code (`cheat_code::Table`), as edits of the functions they change: each
//! place tests its cheat's flag, `hos_cheat_on[n]`, and runs the cheat's instructions while it is on
//! (`edits::FunctionEdits::cheats`). The cheats mod sets the flags while the game runs.
//!
//! A cheat is placed whole or not at all, and one that does not fit is the cheat's failure, never the build's: gen/'s
//! `cheat_code.txt` lists it as left out, with why.

use build_core::{Error, IoContext, Result, fsx};
use cfg::plan::Plan;
use cheat_code::Table;
use cheat_code::table::{FILE, Site, What};
use std::path::Path;

/// The game's array of the cheats' flags.
pub const FLAGS: &str = "hos_cheat_on";

/// The cheats of `table` put into `edits`; the table with those that do not fit marked so, and a note each.
pub fn place(
    table: &Table,
    image: &image::Image,
    plan: &Plan,
    edits: &mut edits::Edits,
    notes: &mut Vec<String>,
) -> Table {
    let mut out = table.clone();
    let base = image.module("main").map_or(image.base(), |m| m.base);
    let mut placed = 0usize;
    for cheat in &mut out.cheats {
        let What::Built { flag, sites, .. } = &cheat.what else { continue };
        let mut at = Vec::new();
        let why = sites.iter().find_map(|s| match functions(s, base + s.offset, image, plan, edits) {
            Ok(entries) => {
                at.extend(entries.into_iter().map(|e| (e, base + s.offset, s.code.clone())));
                None
            }
            Err(why) => Some(format!("main+{:X}: {why}", s.offset)),
        });
        if let Some(why) = why {
            notes.push(format!("cheats: {}: not built: {why}", cheat.name));
            cheat.what = What::Left(why);
            continue;
        }
        placed += 1;
        for (entry, pc, code) in at {
            let f = edits.entry(entry).or_default();
            f.why.push(format!("cheat {flag} at {pc:08x}"));
            f.cheats.entry(pc).or_default().push((*flag, code));
        }
    }
    if placed > 0 {
        notes.push(format!("cheats: {placed} cheats that change the game's code, each behind a flag"));
    }
    out
}

/// The functions with the instruction of `site` at `pc`, or why the cheat cannot be there.
fn functions(
    site: &Site,
    pc: u64,
    image: &image::Image,
    plan: &Plan,
    edits: &edits::Edits,
) -> std::result::Result<Vec<u64>, &'static str> {
    if image.insn(pc) != Some(site.own) {
        return Err("a mod's patch or another version of the game has other code there");
    }
    let entries: Vec<u64> = plan
        .functions
        .iter()
        .filter(|(e, f)| !plan.plt.contains_key(e) && f.runs.iter().any(|r| r.contains(&pc)))
        .map(|(&e, _)| e)
        .collect();
    if entries.is_empty() {
        return Err("no function the game runs has that code");
    }
    let hooked = |f: &edits::FunctionEdits| {
        [&f.after, &f.replace, &f.branch].iter().any(|m| m.contains_key(&pc)) || f.allow.contains_key(&pc)
    };
    if entries.iter().filter_map(|e| edits.get(e)).any(hooked) {
        return Err("the game's own changes are at that place");
    }
    let alone = site.code.len() == 1;
    for &word in &site.code {
        let insn = a64::decode(word).ok_or("not an instruction")?;
        let to = |offset: i64| pc.wrapping_add_signed(offset);
        let ok = match insn.flow() {
            a64::Flow::Next => crate::single(word, pc).is_some(),
            a64::Flow::Return => alone,
            // (a branch goes on in the function, or to another one; a call to one)
            a64::Flow::Jump { offset } | a64::Flow::CondJump { offset } => {
                !alone
                    || plan.entries.contains(&to(offset))
                    || entries.iter().all(|e| plan.functions[e].runs.iter().any(|r| r.contains(&to(offset))))
            }
            a64::Flow::Call { offset } => alone && plan.entries.contains(&plan.callee(to(offset))),
            _ => false,
        };
        if !ok {
            return Err("an instruction that cannot be put there");
        }
    }
    Ok(entries)
}

/// gen/'s `cheat_code.txt` written, or taken out when there is no cheat.
pub fn write(gen_dir: &Path, table: &Table) -> Result<()> {
    let path = gen_dir.join(FILE);
    if table.cheats.is_empty() {
        return fsx::remove_file(&path);
    }
    fsx::write_if_changed(&path, table.text().as_bytes()).map(|_| ())
}

/// gen/'s `cheat_code.txt` read back: the last lift's cheats, as it placed them (no file: none).
pub fn read(gen_dir: &Path) -> Result<Table> {
    let path = gen_dir.join(FILE);
    match std::fs::read_to_string(&path) {
        Ok(text) => Table::read(&text).map_err(|e| Error::format(FILE, e)),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(Table::default()),
        Err(e) => Err(e).at(&path),
    }
}
