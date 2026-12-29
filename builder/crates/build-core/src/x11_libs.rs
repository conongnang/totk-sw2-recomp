//! The libraries a window on X11 needs and a Linux PC may not have. winit, under the builder's windows
//! (builder/crates/ui), opens libxkbcommon-x11 by name and panics without it: v0.7.1's AppImage showed nothing on such a
//! PC (AppImage's catalog found it on Ubuntu 22.04). SDL, under the game's own window, does without it.
//!
//! A release's AppImage carries it with the two it goes with (scripts/release_github.py), and the setup puts them beside
//! the program in the game's folder ([`put_beside`]), where the player starts it from then on. They are used only where
//! the system has none, and only on X11: a PC whose windows opened before opens them with the same libraries.
//!
//! How: a library that is loaded already answers a later `dlopen` of its soname, so the carried ones are opened by their
//! paths before winit asks for them by name. All three or none: libxkbcommon-x11 reads libxkbcommon's own structures, so
//! the two must be of one version.
#![allow(unsafe_code)]

use std::path::{Path, PathBuf};

/// The library winit asks for.
const WANTED: &str = "libxkbcommon-x11.so.0";
/// The carried libraries by their sonames, each after those it needs.
pub const FILES: [&str; 3] = ["libxcb-xkb.so.1", "libxkbcommon.so.0", WANTED];
/// Their licences, which go where they go.
pub const LICENCES: &str = "licences.txt";
/// Their folder beside the program, in the game's folder.
pub const BESIDE: &str = "TotK NS2E libs";

/// The folder of the libraries the program `exe` carries: beside it, or its AppImage's `usr/lib/totk-ns2e`.
#[must_use]
pub fn carried(exe: &Path) -> Option<PathBuf> {
    let dir = exe.parent()?;
    let image = dir.ends_with("usr/bin").then(|| dir.with_file_name("lib").join("totk-ns2e"));
    let whole = |d: &PathBuf| FILES.iter().all(|f| d.join(f).is_file());
    [Some(dir.join(BESIDE)), image].into_iter().flatten().find(whole)
}

/// The libraries `exe` carries copied beside the program in `dir`, with their licences; nothing when it carries none (a
/// developer's build, RecompLauncher's, Windows').
pub fn put_beside(exe: &Path, dir: &Path) -> std::io::Result<()> {
    let Some(from) = carried(exe) else { return Ok(()) };
    let to = dir.join(BESIDE);
    if from == to {
        return Ok(());
    }
    std::fs::create_dir_all(&to)?;
    for name in FILES.into_iter().chain([LICENCES]) {
        match std::fs::read(from.join(name)) {
            Ok(bytes) => crate::fsx::write_if_changed(&to.join(name), &bytes)
                .map_err(|e| std::io::Error::other(e.to_string()))?,
            Err(e) if name == LICENCES && e.kind() == std::io::ErrorKind::NotFound => false,
            Err(e) => return Err(e),
        };
    }
    Ok(())
}

/// Whether winit's windows go to X11 in this environment: a display, and no Wayland (which it takes first).
#[cfg(any(target_os = "linux", test))]
fn on_x11(get: &dyn Fn(&str) -> Option<std::ffi::OsString>) -> bool {
    let set = |k: &str| get(k).is_some_and(|v| !v.is_empty());
    set("DISPLAY") && !set("WAYLAND_DISPLAY") && !set("WAYLAND_SOCKET")
}

/// [`ready`] for the program `exe` in the environment `get`; `open` loads a library by its name or path, for good.
#[cfg(any(target_os = "linux", test))]
fn ready_with(
    exe: &Path,
    get: &dyn Fn(&str) -> Option<std::ffi::OsString>,
    open: &mut dyn FnMut(&Path) -> Result<(), String>,
) -> Result<(), String> {
    if !on_x11(get) || open(Path::new(WANTED)).is_ok() {
        return Ok(());
    }
    let why = match carried(exe) {
        None => String::new(),
        Some(dir) => match FILES.iter().try_for_each(|f| open(&dir.join(f))) {
            Ok(()) => return Ok(()),
            Err(e) => format!(" (the one that comes with TotK NS2E can't be used: {e})"),
        },
    };
    Err(format!(
        "this PC has no libxkbcommon-x11, which a window on X11 needs{why}. Install it (the package libxkbcommon-x11-0 \
         on Debian, Ubuntu, Mint and openSUSE, libxkbcommon-x11 on Fedora and Arch), then start TotK NS2E again"
    ))
}

/// What a window on X11 needs loaded, before the first one opens; why no window can open when it is not there. Nothing
/// to do on Wayland or on Windows.
pub fn ready() -> Result<(), String> {
    #[cfg(target_os = "linux")]
    {
        let exe = std::env::current_exe().unwrap_or_default();
        ready_with(&exe, &|k| std::env::var_os(k), &mut open)
    }
    #[cfg(not(target_os = "linux"))]
    Ok(())
}

/// The library `at` loaded, and kept for the process: winit finds it by its soname.
#[cfg(target_os = "linux")]
fn open(at: &Path) -> Result<(), String> {
    use std::os::unix::ffi::OsStrExt;
    let name = std::ffi::CString::new(at.as_os_str().as_bytes()).map_err(|e| e.to_string())?;
    // SAFETY: a NUL-ended name; the library is never closed.
    let lib = unsafe { libc::dlopen(name.as_ptr(), libc::RTLD_NOW | libc::RTLD_LOCAL) };
    if !lib.is_null() {
        return Ok(());
    }
    // SAFETY: dlerror's text is this thread's, valid until its next call of the loader; copied here.
    let said = unsafe {
        let e = libc::dlerror();
        if e.is_null() { None } else { Some(std::ffi::CStr::from_ptr(e).to_string_lossy().into_owned()) }
    };
    Err(said.unwrap_or_else(|| at.display().to_string()))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::ffi::OsString;

    fn scratch(name: &str) -> PathBuf {
        let d = Path::new(env!("CARGO_MANIFEST_DIR"))
            .join("../../../target/test-scratch")
            .join(format!("x11-libs-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    fn libs(dir: &Path) {
        std::fs::create_dir_all(dir).unwrap();
        for f in FILES.into_iter().chain([LICENCES]) {
            std::fs::write(dir.join(f), f).unwrap();
        }
    }

    fn x11(k: &str) -> Option<OsString> {
        (k == "DISPLAY").then(|| ":0".into())
    }

    /// What `ready_with` opens, in order, on a system whose own libraries are `system`.
    fn opened(
        exe: &Path,
        get: &dyn Fn(&str) -> Option<OsString>,
        system: &[&str],
        broken: &str,
    ) -> (Vec<PathBuf>, Result<(), String>) {
        let mut asked = Vec::new();
        let r = ready_with(exe, get, &mut |p| {
            asked.push(p.to_path_buf());
            let there = if p.is_absolute() { p.is_file() } else { system.iter().any(|s| p == Path::new(s)) };
            if there && !(p.is_absolute() && p.ends_with(broken)) { Ok(()) } else { Err(format!("no {}", p.display())) }
        });
        (asked, r)
    }

    #[test]
    fn the_system_s_library_is_used_where_it_has_one_and_none_on_wayland() {
        let d = std::path::absolute(scratch("system")).unwrap();
        let exe = d.join("TotK-NS2E");
        libs(&d.join(BESIDE));
        let (asked, r) = opened(&exe, &x11, &[WANTED], "none");
        assert_eq!((asked, r), (vec![PathBuf::from(WANTED)], Ok(())), "the carried ones stay closed");
        for wayland in ["WAYLAND_DISPLAY", "WAYLAND_SOCKET"] {
            let both = |k: &str| if k == wayland { Some("wayland-0".into()) } else { x11(k) };
            assert_eq!(opened(&exe, &both, &[], "none"), (vec![], Ok(())), "winit takes Wayland first");
        }
        // (an empty one is not set)
        let empty = |k: &str| if k == "WAYLAND_DISPLAY" { Some("".into()) } else { x11(k) };
        assert_eq!(opened(&exe, &empty, &[], "none").0.len(), 4);
        assert_eq!(opened(&exe, &|_| None, &[], "none"), (vec![], Ok(())), "no display at all: winit says it");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn the_carried_ones_are_opened_by_their_paths_each_after_what_it_needs() {
        let d = std::path::absolute(scratch("carried")).unwrap();
        // (beside the program, and in an AppImage)
        for (exe, dir) in
            [("game/TotK-NS2E", format!("game/{BESIDE}")), ("usr/bin/TotK-NS2E", "usr/lib/totk-ns2e".into())]
        {
            let (exe, dir) = (d.join(exe), d.join(dir));
            assert_eq!(carried(&exe), None);
            libs(&dir);
            let (asked, r) = opened(&exe, &x11, &["libxkbcommon.so.0"], "none");
            assert_eq!(r, Ok(()));
            let paths: Vec<PathBuf> = FILES.iter().map(|f| dir.join(f)).collect();
            assert_eq!(asked[1..], paths, "all three, the system's libxkbcommon left alone: they are of one version");
            // (one that is missing: none of them)
            std::fs::remove_file(dir.join("libxkbcommon.so.0")).unwrap();
            assert_eq!(carried(&exe), None);
        }
        // (a neighbour's lib folder is not the program's)
        libs(&d.join("lib/totk-ns2e"));
        assert_eq!(carried(&d.join("game/TotK-NS2E")), None);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_pc_without_it_is_told_what_to_install() {
        let d = std::path::absolute(scratch("missing")).unwrap();
        let exe = d.join("TotK-NS2E");
        let said = opened(&exe, &x11, &[], "none").1.unwrap_err();
        assert!(
            said.contains("libxkbcommon-x11-0") && said.contains("Fedora") && !said.contains("can't be used"),
            "{said}"
        );
        libs(&d.join(BESIDE));
        let said = opened(&exe, &x11, &[], "libxcb-xkb.so.1").1.unwrap_err();
        assert!(said.contains("can't be used: no ") && said.contains("libxcb-xkb.so.1"), "{said}");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn they_are_put_beside_the_program_and_stay_as_they_are_the_next_time() {
        let d = scratch("beside");
        let (exe, game) = (d.join("usr/bin/TotK-NS2E"), d.join("game"));
        std::fs::create_dir_all(&game).unwrap();
        put_beside(&exe, &game).unwrap();
        assert!(!game.join(BESIDE).exists(), "it carries none");
        libs(&d.join("usr/lib/totk-ns2e"));
        for _ in 0..2 {
            put_beside(&exe, &game).unwrap();
            for f in FILES.into_iter().chain([LICENCES]) {
                assert_eq!(std::fs::read(game.join(BESIDE).join(f)).unwrap(), f.as_bytes());
            }
        }
        // (the program there, started again: its own)
        put_beside(&game.join("TotK-NS2E"), &game).unwrap();
        assert_eq!(std::fs::read_dir(game.join(BESIDE)).unwrap().count(), 4);
        std::fs::remove_dir_all(&d).unwrap();
    }
}
