//! Cheat files of another build of the game, brought to this one's addresses.
//!
//! The Switch 1 game (1.4.3) and the Switch 2 Edition are two builds of one source: their functions are nearly the
//! same, in another order. So a 1.4.3 cheat works here once each place it writes is looked up in a table of the places
//! the known cheat files write (`port_<build>.txt`). A cheat with a place that is not in it is refused, never guessed.

use crate::{branch, cond_branch, offset, ops, reads_pc};
use std::collections::BTreeMap;

/// A place of the game's code in both builds.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Place {
    /// The other build's instruction.
    theirs: u32,
    /// Its offset here.
    to: u64,
    /// The instruction here.
    ours: u32,
    /// The register the instruction makes its value in, there and here, where they differ.
    register: Option<(u32, u32)>,
}

/// The table for one other build's cheat files.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Port {
    /// The other build, as its cheat file is named (16 hex digits in capitals).
    pub from: &'static str,
    /// What to call it.
    pub name: &'static str,
    /// The end of its code and the start of what follows (the zeros between hold the cheats' code caves).
    caves: std::ops::Range<u64>,
    /// How far this build's zeros are from them.
    cave_delta: u64,
    code: BTreeMap<u64, Place>,
    data: BTreeMap<u64, u64>,
}

/// Why a cheat of another build is not brought over.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Refused {
    /// The opcode is cut short.
    CutShort(u32),
    /// A place that is not in the table.
    Unknown(u64),
    /// An instruction or an opcode whose address cannot be brought over.
    Cannot(u32),
}

impl std::fmt::Display for Refused {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::CutShort(w) => write!(f, "opcode {w:08X} is cut short"),
            Self::Unknown(at) => write!(f, "where main+{at:X} is in this version of the game is not known"),
            Self::Cannot(w) => write!(f, "{w:08X} cannot be brought to this version of the game"),
        }
    }
}

/// The tables for the build whose id starts with the 16 hex digits `build` (either case).
#[must_use]
pub fn for_build(build: &str) -> Option<&'static Port> {
    static NS2E: std::sync::LazyLock<Port> = std::sync::LazyLock::new(|| {
        let (code, data) = read(include_str!("port_277178b7dba1b6d4.txt")).expect("the shipped table");
        Port {
            from: "277178B7DBA1B6D4",
            name: "1.4.3 (Nintendo Switch)",
            caves: 0x2BB_9C00..0x2BB_A000,
            cave_delta: 0x2C9_C000 - 0x2BB_A000,
            code,
            data,
        }
    });
    build.get(..16)?.eq_ignore_ascii_case("6FC84352F8FF2990").then_some(&*NS2E)
}

const NOP: u32 = 0xD503_201F;

type Tables = (BTreeMap<u64, Place>, BTreeMap<u64, u64>);

fn read(text: &str) -> Option<Tables> {
    let (mut code, mut data) = Tables::default();
    let at = |s: &str| u64::from_str_radix(s, 16).ok();
    let word = |s: &str| u32::from_str_radix(s, 16).ok();
    for line in text.lines().filter(|l| !l.is_empty() && !l.starts_with('#')) {
        let f: Vec<&str> = line.split('\t').take_while(|f| !f.starts_with('#')).collect();
        match f[..] {
            ["code", from, theirs, to, ours, register] => {
                let register = match register.split_once(':') {
                    Some((a, b)) => Some((a.parse().ok()?, b.parse().ok()?)),
                    None => None,
                };
                code.insert(at(from)?, Place { theirs: word(theirs)?, to: at(to)?, ours: word(ours)?, register });
            }
            ["data", from, to] => {
                data.insert(at(from)?, at(to)?);
            }
            _ => return None,
        }
    }
    Some((code, data))
}

impl Port {
    /// The cheat file's name in the other build.
    #[must_use]
    pub fn file_name(&self) -> String {
        format!("{}.txt", self.from)
    }

    /// Each place of the code here with the instruction the table says is there.
    pub fn places(&self) -> impl Iterator<Item = (u64, u32)> + '_ {
        self.code.values().map(|p| (p.to, p.ours))
    }

    /// The cheat of `words` with its addresses, and the instructions it writes, as this build has them.
    pub fn translate(&self, words: &[u32]) -> Result<Vec<u32>, Refused> {
        let mut out = Vec::with_capacity(words.len());
        for op in ops(words).map_err(Refused::CutShort)? {
            let mut new = op.to_vec();
            let nib = |shift: u32| (op[0] >> shift) & 0xF;
            let main = nib(20) == 0;
            match op[0] >> 28 {
                0 if main && offset(op) < self.caves.end => self.store(op, &mut new)?,
                0 | 1 if main => self.data(op, &mut new)?,
                5 if main && nib(12) == 0 => self.data(op, &mut new)?,
                // (the forms that name main in another place of the opcode: A's types 3 to 5, C0's 0 and 1)
                0xA if matches!(nib(8), 3..=5) && nib(4) == 0 => return Err(Refused::Cannot(op[0])),
                0xC if nib(24) == 0 && matches!(nib(8), 0 | 1) && nib(4) == 0 => return Err(Refused::Cannot(op[0])),
                _ => {}
            }
            out.append(&mut new);
        }
        Ok(out)
    }

    fn data(&self, op: &[u32], new: &mut [u32]) -> Result<(), Refused> {
        let to = *self.data.get(&offset(op)).ok_or(Refused::Unknown(offset(op)))?;
        set_offset(new, to);
        Ok(())
    }

    fn store(&self, op: &[u32], new: &mut [u32]) -> Result<(), Refused> {
        let writes = crate::stored(op).ok_or(Refused::Cannot(op[0]))?;
        let mut last = None;
        // (the words in memory's order; at width 8 the opcode has the second one first)
        let slots: &[usize] = if writes.len() == 2 { &[3, 2] } else { &[2] };
        for (&(at, word), &slot) in writes.iter().zip(slots) {
            let to = self.place(at)?;
            // (two instructions in one opcode must still be one after the other)
            match last {
                None => set_offset(new, to),
                Some(before) if before + 4 == to => {}
                Some(_) => return Err(Refused::Unknown(at)),
            }
            last = Some(to);
            new[slot] = self.word(at, word, to)?;
        }
        Ok(())
    }

    /// Where the instruction at `at` is here.
    fn place(&self, at: u64) -> Result<u64, Refused> {
        if self.caves.contains(&at) {
            return Ok(at + self.cave_delta);
        }
        self.code.get(&at).map(|p| p.to).ok_or(Refused::Unknown(at))
    }

    /// Where a branch at `at` to `target` goes here. A cave also goes back to the instruction after the one that called
    /// it, which is the one after it here too.
    fn target(&self, at: u64, target: u64) -> Result<u64, Refused> {
        let after = target.checked_sub(4).filter(|_| self.caves.contains(&at)).and_then(|t| self.code.get(&t));
        match (self.place(target), after) {
            (Err(_), Some(p)) => Ok(p.to + 4),
            (place, _) => place,
        }
    }

    /// The instruction `word`, written at `at` there, as it must be at `to` here.
    fn word(&self, at: u64, word: u32, to: u64) -> Result<u32, Refused> {
        let place = self.code.get(&at);
        // (the game's own instruction put back: here it is this build's own)
        if let Some(p) = place
            && p.theirs == word
        {
            return Ok(p.ours);
        }
        // (a branch never taken, where the other build asks the opposite: here it is always taken)
        if let Some(p) = place
            && word == NOP
            && opposite(p.theirs, p.ours)
            && let Some(target) = cond_branch(p.ours, to)
        {
            return Ok(0x1400_0000 | (((target as i64 - to as i64) / 4) as u32 & 0x03FF_FFFF));
        }
        if let Some(target) = branch(word, at) {
            let words = (self.target(at, target)? as i64 - to as i64) / 4;
            return Ok((word & 0xFC00_0000) | (words as u32 & 0x03FF_FFFF));
        }
        // (a conditional branch stays only inside a cave, which moves whole)
        let inside = |t: u64| self.caves.contains(&at) && self.caves.contains(&t);
        if reads_pc(word) || cond_branch(word, at).is_some_and(|t| !inside(t)) {
            return Err(Refused::Cannot(word));
        }
        Ok(match place.and_then(|p| p.register) {
            Some((a, b)) if word != NOP && word & 0x1F == a => (word & !0x1F) | b,
            _ => word,
        })
    }
}

/// Whether two conditional branches on a register (CBZ and CBNZ, TBZ and TBNZ) go on opposite answers.
fn opposite(a: u32, b: u32) -> bool {
    let kind = |w: u32| w & 0x7E00_0000;
    matches!(kind(a), 0x3400_0000 | 0x3600_0000) && kind(a) == kind(b) && (a ^ b) & 0x0100_0000 != 0
}

fn set_offset(op: &mut [u32], to: u64) {
    op[0] = (op[0] & !0xFF) | (to >> 32) as u32;
    op[1] = to as u32;
}
