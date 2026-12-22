//! The flags of the cheats that change the game's code. The build compiled each cheat's instructions beside the game's
//! own (`lift::whole::cheats`), and the lifted code tests its byte here at each place, every time it runs. The build's
//! list (`cheat_code.txt` in the game folder) says which cheat has which; the cheats mod sets them
//! (`cheat_code::flags`).

use std::path::Path;
use std::sync::atomic::AtomicU8;

/// Each cheat's byte, by its flag: 1 while it is on.
#[unsafe(no_mangle)]
#[allow(non_upper_case_globals)]
pub static hos_cheat_on: [AtomicU8; cheat_code::FLAGS_MAX] = [const { AtomicU8::new(0) }; cheat_code::FLAGS_MAX];

/// The most of the list read: far above what a build's cheats take.
const FILE_BYTES_MAX: u64 = 16 << 20;

/// The build's list handed to the cheats mod with the flags: on the host's main thread at `game_init`. Without a list
/// that can be read no such cheat is offered.
pub fn install(game_dir: &Path) {
    let path = game_dir.join(cheat_code::table::FILE);
    let small = std::fs::metadata(&path).is_ok_and(|m| m.len() <= FILE_BYTES_MAX);
    let text = if small { std::fs::read_to_string(&path).unwrap_or_default() } else { String::new() };
    let table = cheat_code::Table::read(&text).unwrap_or_else(|why| {
        host_sys::log::warn(&format!("cheats: {} cannot be read: {why}", path.display()));
        cheat_code::Table::default()
    });
    cheat_code::flags::install(table, &hos_cheat_on);
}
