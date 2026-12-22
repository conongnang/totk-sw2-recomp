//! The running game's side: the table of its build and the flags the lifted code tests. `longshot-game` gives both at
//! the start; the cheats mod reads the one and sets the other.

use crate::table::Table;
use std::sync::OnceLock;
use std::sync::atomic::{AtomicU8, Ordering};

static BUILT: OnceLock<Table> = OnceLock::new();
static FLAGS: OnceLock<&'static [AtomicU8]> = OnceLock::new();

/// The build's table and the game's flag bytes (`hos_cheat_on`): once, before the mods start.
pub fn install(table: Table, flags: &'static [AtomicU8]) {
    // (a second start in one process keeps the first's: it is the same build)
    let _ = BUILT.set(table);
    let _ = FLAGS.set(flags);
}

/// The build's table (none installed: an empty one, no cheat of code built).
#[must_use]
pub fn built() -> &'static Table {
    static NONE: Table = Table { cheats: Vec::new() };
    BUILT.get().unwrap_or(&NONE)
}

/// Sets flag `n`: every place its cheat changes runs the cheat's instructions while it is on.
pub fn set(n: u16, on: bool) {
    if let Some(f) = FLAGS.get().and_then(|f| f.get(usize::from(n))) {
        f.store(u8::from(on), Ordering::Relaxed);
    }
}

/// Every flag off: the game's own code runs.
pub fn clear() {
    for f in FLAGS.get().into_iter().copied().flatten() {
        f.store(0, Ordering::Relaxed);
    }
}
