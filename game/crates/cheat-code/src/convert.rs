//! A cheat's opcodes as the instructions to run at each place of the game's code.

use crate::{branch, cond_branch, offset, ops, reads_pc, stored};
use std::collections::BTreeMap;

/// The most instructions of a code cave.
const CAVE_MAX: usize = 64;
const NOP: u32 = 0xD503_201F;
const RET: u32 = 0xD65F_03C0;

/// The game's main module, as the cheats' addresses see it.
pub struct Space<'a> {
    /// The word at an offset from main's start.
    pub word: &'a dyn Fn(u64) -> u32,
    /// The end of its code.
    pub text_end: u64,
    /// The start of what follows it: the zeros between hold the cheats' code caves.
    pub code_end: u64,
}

/// What a cheat is.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Converted {
    /// It writes no code: the cheat VM's.
    Data,
    /// It writes back only the game's own instructions: switching the other cheat off does that.
    Restore,
    /// It writes code: at each offset, the instructions to run in place of the game's one, while its buttons (0:
    /// none needed) are held. One alone runs as if at that place; more branch only among themselves.
    Code {
        /// The buttons' mask.
        buttons: u32,
        /// The instructions, by offset.
        sites: BTreeMap<u64, Vec<u32>>,
    },
}

type Writes = BTreeMap<u64, u32>;

/// What the cheat of `words` is in the game of `main`, or why it cannot be built in.
pub fn convert(words: &[u32], main: &Space<'_>) -> Result<Converted, String> {
    let ops = ops(words).map_err(|w| format!("opcode {w:08X} is cut short"))?;
    // (each opcode's writes into the code; None: it writes none)
    let mut code = Vec::new();
    for op in &ops {
        let into = op[0] >> 28 == 0 && (op[0] >> 20) & 0xF == 0 && offset(op) < main.code_end;
        code.push(if into {
            Some(stored(op).ok_or_else(|| format!("it writes part of an instruction at main+{:X}", offset(op)))?)
        } else {
            None
        });
    }
    if code.iter().all(Option::is_none) {
        return Ok(Converted::Data);
    }
    let gather = |from: &[Option<Vec<(u64, u32)>>]| -> Option<Writes> {
        from.iter().map(Option::as_ref).collect::<Option<Vec<_>>>().map(|w| w.into_iter().flatten().copied().collect())
    };
    let own = |w: &Writes| w.iter().all(|(&at, &x)| (main.word)(at) == x);
    if let Some(writes) = gather(&code) {
        if own(&writes) {
            return Ok(Converted::Restore);
        }
        return Ok(Converted::Code { buttons: 0, sites: sites(&writes, main)? });
    }
    // (8 <buttons>, writes, 21000000, the game's own instructions, 20000000: on while the buttons are held)
    let kind = |op: &[u32]| (op[0] >> 28, (op[0] >> 24) & 0xF);
    if let [first, .., last] = ops[..]
        && first[0] >> 28 == 8
        && kind(last) == (2, 0)
        && let Some(other) = ops.iter().position(|op| kind(op) == (2, 1))
        && let (Some(held), Some(else_)) = (gather(&code[1..other]), gather(&code[other + 1..ops.len() - 1]))
        && !held.is_empty()
        && held.keys().eq(else_.keys())
        && own(&else_)
    {
        return Ok(Converted::Code { buttons: first[0] & 0x0FFF_FFFF, sites: sites(&held, main)? });
    }
    Err("it mixes writes into the game's code with other opcodes".into())
}

/// The instructions to run at each place `writes` changes: a write where the game has zeros is a code cave's, run at
/// the place that goes there.
fn sites(writes: &Writes, main: &Space<'_>) -> Result<BTreeMap<u64, Vec<u32>>, String> {
    let cave = |at: u64| writes.contains_key(&at) && (main.word)(at) == 0;
    let mut out = BTreeMap::new();
    for (&at, &word) in writes {
        if cave(at) || word == (main.word)(at) {
            continue;
        }
        if at >= main.text_end {
            return Err(format!("main+{at:X} is past the end of the code"));
        }
        let code = match branch(word, at) {
            Some(to) if cave(to) => cave_body(writes, &cave, to, at + 4, word >> 31 == 1)?,
            _ if reads_pc(word) => return Err(format!("its instruction at main+{at:X} reads its own address")),
            _ => vec![word],
        };
        out.insert(at, code);
    }
    if out.is_empty() {
        return Err("none of its writes is reached from the game's code".into());
    }
    Ok(out)
}

/// The code cave at `start`, up to its return to `back`: a RET when a BL called it (`call`), else a B there.
fn cave_body(
    writes: &Writes,
    cave: &dyn Fn(u64) -> bool,
    start: u64,
    back: u64,
    call: bool,
) -> Result<Vec<u32>, String> {
    let mut body = Vec::new();
    let mut at = start;
    loop {
        if !cave(at) {
            return Err(format!("its code cave runs on to main+{at:X}, which it does not write"));
        }
        let word = writes[&at];
        if (call && word == RET) || (!call && word >> 31 == 0 && branch(word, at) == Some(back)) {
            break;
        }
        body.push(word);
        at += 4;
        if body.len() > CAVE_MAX {
            return Err(format!("its code cave has more than {CAVE_MAX} instructions"));
        }
    }
    // (moved to the place that goes there: only branches inside it still go where they went)
    for (k, &word) in body.iter().enumerate() {
        let from = start + 4 * k as u64;
        let inside = match branch(word, from) {
            Some(to) => word >> 31 == 0 && (start..=at).contains(&to),
            None => cond_branch(word, from).is_none_or(|to| (start..=at).contains(&to)),
        };
        // (BR, BLR, RET and their kin; an exception; an instruction that reads its address)
        if !inside || reads_pc(word) || word & 0xFE00_0000 == 0xD600_0000 || word & 0xFF00_0000 == 0xD400_0000 {
            return Err(format!("its code cave has an instruction that cannot be moved ({word:08X})"));
        }
    }
    // (one branch alone would read as one of the place itself)
    if body.is_empty() || (body.len() == 1 && (branch(body[0], 0).or(cond_branch(body[0], 0))).is_some()) {
        body = vec![NOP];
    }
    Ok(body)
}
