//! `cheat_code.txt`: the code cheats of a build. The read stage makes it from the profile's cheat files, the lift
//! places its sites and writes it to gen/ with those it could not place marked so, and the build puts that in the
//! game folder for the cheats mod.
//!
//! Tab-separated: `cheat <flag> <content> <buttons> <name>`, then its `site <flag> <offset> <word> <words>` lines
//! (the game's own word there, then the cheat's); `restore <content> <name>` for one that only puts the game's code
//! back; `left <content> <why> <name>` for one not built. Numbers but the flags are hexadecimal.

use crate::FLAGS_MAX;
use std::fmt::Write as _;

/// The file's name, in gen/ and in the game folder.
pub const FILE: &str = "cheat_code.txt";
const HEAD: &str = "# cheat_code.txt 1\n";

/// What a cheat changes at one place.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Site {
    /// The instruction's offset from main's start.
    pub offset: u64,
    /// The game's own instruction there.
    pub own: u32,
    /// The instructions run in its place ([`crate::Converted::Code`]).
    pub code: Vec<u32>,
}

/// What became of a cheat.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum What {
    /// Built in.
    Built {
        /// Its flag.
        flag: u16,
        /// The buttons that must be held for it, 0 none.
        buttons: u32,
        /// Its places.
        sites: Vec<Site>,
    },
    /// It only puts the game's own code back.
    Restore,
    /// Not built, and why.
    Left(String),
}

/// A cheat that writes the game's code.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Cheat {
    /// Its words' number ([`crate::content`]).
    pub content: u64,
    /// Its name, for a reader of the file.
    pub name: String,
    /// What became of it.
    pub what: What,
}

/// The table.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Table {
    /// The cheats, in the files' order.
    pub cheats: Vec<Cheat>,
}

impl Table {
    /// The cheat with these words' number.
    #[must_use]
    pub fn get(&self, content: u64) -> Option<&Cheat> {
        self.cheats.iter().find(|c| c.content == content)
    }

    /// The file's text.
    #[must_use]
    pub fn text(&self) -> String {
        let mut out = String::from(HEAD);
        for c in &self.cheats {
            let name = c.name.replace(|c: char| c.is_control(), " ");
            let _ = match &c.what {
                What::Built { flag, buttons, sites } => {
                    let _ = writeln!(out, "cheat\t{flag}\t{:x}\t{buttons:x}\t{name}", c.content);
                    for s in sites {
                        let code: Vec<String> = s.code.iter().map(|w| format!("{w:08x}")).collect();
                        let _ = writeln!(out, "site\t{flag}\t{:x}\t{:08x}\t{}", s.offset, s.own, code.join(" "));
                    }
                    Ok(())
                }
                What::Restore => writeln!(out, "restore\t{:x}\t{name}", c.content),
                What::Left(why) => writeln!(out, "left\t{:x}\t{why}\t{name}", c.content),
            };
        }
        out
    }

    /// A file's text read back, or the line that is wrong.
    pub fn read(text: &str) -> Result<Table, String> {
        let mut t = Table::default();
        if text.is_empty() {
            return Ok(t);
        }
        let body = text.strip_prefix(HEAD).ok_or("its first line is not this version's")?;
        for (n, line) in body.lines().enumerate() {
            line_into(&mut t, line).ok_or_else(|| format!("line {}: {line:?}", n + 2))?;
        }
        Ok(t)
    }
}

fn line_into(t: &mut Table, line: &str) -> Option<()> {
    let hex = |s: &str| u64::from_str_radix(s, 16).ok();
    let word = |s: &str| u32::from_str_radix(s, 16).ok();
    let f: Vec<&str> = line.split('\t').collect();
    let (content, name, what) = match f[..] {
        ["cheat", flag, content, buttons, name] => {
            let flag = flag.parse().ok().filter(|&f| usize::from(f) < FLAGS_MAX)?;
            (content, name, What::Built { flag, buttons: word(buttons)?, sites: Vec::new() })
        }
        ["site", flag, offset, own, code] => {
            let What::Built { flag: of, sites, .. } = &mut t.cheats.last_mut()?.what else { return None };
            if flag.parse() != Ok(*of) {
                return None;
            }
            let code = code.split(' ').map(word).collect::<Option<Vec<_>>>()?;
            sites.push(Site { offset: hex(offset)?, own: word(own)?, code });
            return Some(());
        }
        ["restore", content, name] => (content, name, What::Restore),
        ["left", content, why, name] => (content, name, What::Left(why.to_owned())),
        _ => return None,
    };
    t.cheats.push(Cheat { content: hex(content)?, name: name.to_owned(), what });
    Some(())
}
