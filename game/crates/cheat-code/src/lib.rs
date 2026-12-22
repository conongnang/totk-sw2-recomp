//! Cheats that write the game's code, built in behind flags.
//!
//! The game's code is compiled ahead of time, so a cheat cannot write new instructions into it while it runs. The
//! builder reads the profile's cheat files instead ([`parse`]), brings a file made for another build of the game to
//! this one's addresses ([`port`]), turns each cheat that writes code into the instructions to run at each place
//! ([`convert`]) and lists them ([`table`]). The lift compiles them beside the game's own instructions, each place
//! testing its cheat's flag (`hos_cheat_on[n]`); the cheats mod sets the flags while the game runs ([`flags`]), so a
//! cheat switches at once.
//!
//! The game finds a cheat in the table by its words ([`content`]), so it does not matter which mod brought it, and a
//! cheat edited since the build is seen as not built.
//!
//! The kinds of cheat, and a code cave run at the place that calls it, come from valentderah/totk-pc-recomp's
//! `tools/cheats.py`, under the MIT licence (LICENSE-MIT): Copyright (c) 2026 Valiantsin Dzerakh.

pub mod builtin;
pub mod convert;
pub mod flags;
pub mod key;
pub mod parse;
pub mod port;
pub mod table;

pub use convert::{Converted, Space, convert};
pub use key::{SwitchKey, fnv1a32};
pub use parse::{ParsedCheat, parse};
pub use port::Port;
pub use table::{Cheat, Site, Table};

/// The most code cheats a build takes: the length of the game's `hos_cheat_on`.
pub const FLAGS_MAX: usize = 1024;

/// A cheat's words as a number that names them (FNV-1a, 64 bits): the same words are the same cheat.
#[must_use]
pub fn content(words: &[u32]) -> u64 {
    words
        .iter()
        .flat_map(|w| w.to_le_bytes())
        .fold(0xcbf2_9ce4_8422_2325, |h, b| (h ^ u64::from(b)).wrapping_mul(0x0100_0000_01b3))
}

/// How many words the opcode at the start of `w` takes, as dmnt reads them; `None` when `w` ends before it does.
#[must_use]
pub fn op_len(w: &[u32]) -> Option<usize> {
    let f = *w.first()?;
    let nib = |shift: u32| (f >> shift) & 0xF;
    let wide = nib(24) == 8;
    let n = match f >> 28 {
        0 | 1 => 3 + usize::from(wide),
        3 => 1 + usize::from(nib(24) == 0),
        4 | 6 => 3,
        5 | 7 => 2,
        9 if nib(8) != 0 => 2 + usize::from(wide),
        0xA => 1 + usize::from(matches!(nib(8), 2 | 4 | 5)),
        // (C0: an address word for operand types 0 and 2, the value (two words at width 8) for 4; C1 to C3 one word)
        0xC if nib(24) == 0 => match nib(8) {
            4 => 2 + usize::from(nib(20) == 8),
            0 | 2 => 2,
            _ => 1,
        },
        _ => 1,
    };
    (n <= w.len()).then_some(n)
}

/// `words` as opcodes, or the first word of the one cut short.
pub fn ops(mut words: &[u32]) -> Result<Vec<&[u32]>, u32> {
    let mut out = Vec::new();
    while !words.is_empty() {
        let (op, rest) = words.split_at(op_len(words).ok_or(words[0])?);
        out.push(op);
        words = rest;
    }
    Ok(out)
}

/// The words opcode 0 (`op`) writes, each with its offset: one, or two at width 8 (the low half first in memory).
/// `None` for a write that is not of whole, aligned instructions.
fn stored(op: &[u32]) -> Option<Vec<(u64, u32)>> {
    let offset = offset(op);
    if !offset.is_multiple_of(4) {
        return None;
    }
    match (op[0] >> 24) & 0xF {
        4 => Some(vec![(offset, op[2])]),
        8 => Some(vec![(offset, op[3]), (offset + 4, op[2])]),
        _ => None,
    }
}

/// The address bits of an opcode of the forms 0, 1 and 5.
fn offset(op: &[u32]) -> u64 {
    (u64::from(op[0] & 0xFF) << 32) | u64::from(op[1])
}

/// Where the B or BL `word` at `at` goes.
#[must_use]
pub fn branch(word: u32, at: u64) -> Option<u64> {
    (word & 0x7C00_0000 == 0x1400_0000).then(|| at.wrapping_add_signed(i64::from(((word << 6) as i32) >> 6) * 4))
}

/// Where the conditional branch `word` at `at` goes (B.cond, CBZ, CBNZ, TBZ, TBNZ).
#[must_use]
pub fn cond_branch(word: u32, at: u64) -> Option<u64> {
    let words = if word & 0xFF00_0000 == 0x5400_0000 || word & 0x7E00_0000 == 0x3400_0000 {
        ((word << 8) as i32) >> 13
    } else if word & 0x7E00_0000 == 0x3600_0000 {
        ((word << 13) as i32) >> 18
    } else {
        return None;
    };
    Some(at.wrapping_add_signed(i64::from(words) * 4))
}

/// Whether `word` reads its own address and is no direct branch: ADR, ADRP, a literal load.
#[must_use]
pub fn reads_pc(word: u32) -> bool {
    word & 0x1F00_0000 == 0x1000_0000 || word & 0x3B00_0000 == 0x1800_0000
}

#[cfg(test)]
mod tests;
