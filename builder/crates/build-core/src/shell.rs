//! What the setup asks of Windows about the player's folders and drives, and its shortcuts: the folders Windows names
//! (the desktop may be redirected, to OneDrive or another drive), what kind of drive a path is on, and `.lnk` files
//! made, read back and removed. On Linux the same folders by the XDG rules, and desktop entries (`.desktop`) for the
//! shortcuts: the applications menu's in `$XDG_DATA_HOME/applications`.

use std::path::{Path, PathBuf};

/// Another place for the desktop and the Start menu's programs, `<this>/Desktop` and `<this>/Programs`: the tests',
/// which never write to the player's own.
pub const SHORTCUTS_VAR: &str = "TOTK_NS2E_SHORTCUTS_DIR";

/// A folder of the player's that Windows knows by name.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Known {
    /// The desktop.
    Desktop,
    /// The Start menu's programs, this user's.
    Programs,
    /// Downloads.
    Downloads,
    /// Documents.
    Documents,
}

/// Where `which` is on this PC.
pub fn known(which: Known) -> Option<PathBuf> {
    if let Some(dir) = std::env::var_os(SHORTCUTS_VAR).filter(|d| !d.is_empty()).map(PathBuf::from) {
        return match which {
            Known::Desktop => Some(dir.join("Desktop")),
            Known::Programs => Some(dir.join("Programs")),
            _ => None,
        };
    }
    imp::known(which)
}

/// The kind of drive a path is on.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum DriveKind {
    /// One in the PC (or not told).
    #[default]
    Fixed,
    /// A stick or a card.
    Removable,
    /// Another computer's.
    Network,
    /// A disc.
    Disc,
}

/// The drive a path is on: its kind, and its file system's name in capitals (`NTFS`, `EXFAT`; empty when not told).
pub fn drive(path: &Path) -> (DriveKind, String) {
    imp::drive(path)
}

/// The file name of a shortcut called `name`: Windows' `.lnk`, else a desktop entry.
pub fn shortcut_name(name: &str) -> String {
    format!("{name}.{}", if cfg!(windows) { "lnk" } else { "desktop" })
}

/// A shortcut made at `link` ([`shortcut_name`]'s) to `program`, started in its folder, with its icon and `about` as
/// its tip. (Linux: the icon is the one `.png` of the link's name beside the program, when there is one, and the entry
/// has the setup options as an action.)
pub fn make_shortcut(link: &Path, program: &Path, about: &str) -> std::io::Result<()> {
    imp::make_shortcut(link, program, about)
}

/// What a window's taskbar button shows.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Progress {
    /// Nothing.
    None,
    /// How far a build is, 0 to 1.
    At(f32),
    /// It stopped: a red button.
    Stopped,
}

/// The progress on this program's taskbar buttons; used on the windows' own thread alone.
pub struct Taskbar(imp::Taskbar);

impl Taskbar {
    /// None when Windows has no taskbar to show it on, and elsewhere.
    pub fn new() -> Option<Taskbar> {
        imp::Taskbar::new().map(Taskbar)
    }

    /// Shows `p` on the button of the window `hwnd`.
    pub fn show(&self, hwnd: isize, p: Progress) {
        self.0.show(hwnd, p);
    }
}

/// Windows' own quiet "done" sound, as the player set it (none where they turned it off).
pub fn chime() {
    imp::chime();
}

/// The program the shortcut at `link` starts.
pub fn shortcut_target(link: &Path) -> Option<PathBuf> {
    imp::shortcut_target(link)
}

/// The shortcut at `link` removed, only when it is one to `program`: whether it went.
pub fn remove_shortcut(link: &Path, program: &Path) -> bool {
    let same = |a: &Path, b: &Path| a.to_string_lossy().eq_ignore_ascii_case(&b.to_string_lossy());
    std::fs::symlink_metadata(link).is_ok_and(|m| m.is_file())
        && shortcut_target(link).is_some_and(|t| same(&t, program))
        && std::fs::remove_file(link).is_ok()
}

#[cfg(not(windows))]
mod imp {
    use super::{DriveKind, Known, Progress};
    use std::io::Error;
    use std::path::{Path, PathBuf};

    pub(super) struct Taskbar;
    impl Taskbar {
        pub(super) fn new() -> Option<Taskbar> {
            None
        }
        pub(super) fn show(&self, _: isize, _: Progress) {}
    }
    pub(super) fn chime() {}

    pub(super) fn known(which: Known) -> Option<PathBuf> {
        let whole = |k: &str| std::env::var_os(k).map(PathBuf::from).filter(|p| p.is_absolute());
        let home = whole("HOME")?;
        let key = match which {
            Known::Programs => {
                return Some(whole("XDG_DATA_HOME").unwrap_or_else(|| home.join(".local/share")).join("applications"));
            }
            Known::Desktop => "XDG_DESKTOP_DIR",
            Known::Downloads => "XDG_DOWNLOAD_DIR",
            Known::Documents => "XDG_DOCUMENTS_DIR",
        };
        let config = whole("XDG_CONFIG_HOME").unwrap_or_else(|| home.join(".config"));
        let said = std::fs::read_to_string(config.join("user-dirs.dirs")).unwrap_or_default();
        user_dir(&said, key, &home)
    }

    /// The folder `key` names in `user-dirs.dirs`' text: a whole path or one from `$HOME`. The home folder itself is
    /// how that file says there is none.
    pub(super) fn user_dir(text: &str, key: &str, home: &Path) -> Option<PathBuf> {
        let value = text.lines().find_map(|l| l.trim().strip_prefix(key)?.strip_prefix('='))?.trim().trim_matches('"');
        let dir = match value.strip_prefix("$HOME") {
            Some(rest) => home.join(rest.trim_start_matches('/')),
            None => PathBuf::from(value),
        };
        (dir.is_absolute() && dir != home).then_some(dir)
    }

    pub(super) fn drive(_: &Path) -> (DriveKind, String) {
        (DriveKind::Fixed, String::new())
    }

    /// `text` as a desktop entry's string value has it.
    fn value(text: &str) -> String {
        text.replace('\\', "\\\\").replace('\n', "\\n").replace('\r', "\\r").replace('\t', "\\t")
    }

    /// `program` as an entry's `Exec` names it: quoted, `%` doubled, then a string value.
    fn exec(program: &str) -> String {
        let mut quoted = String::from("\"");
        for c in program.chars() {
            match c {
                '"' | '`' | '$' | '\\' => quoted.extend(['\\', c]),
                '%' => quoted.push_str("%%"),
                c => quoted.push(c),
            }
        }
        value(&(quoted + "\""))
    }

    /// The program of an `Exec` [`exec`] wrote.
    fn program_of(exec: &str) -> Option<String> {
        // (the string value first, then the quotes)
        let mut plain = String::new();
        let mut it = exec.chars();
        while let Some(c) = it.next() {
            plain.push(match c {
                '\\' => match it.next()? {
                    'n' => '\n',
                    'r' => '\r',
                    't' => '\t',
                    c => c,
                },
                c => c,
            });
        }
        let mut it = plain.strip_prefix('"')?.chars();
        let mut program = String::new();
        loop {
            match it.next()? {
                '"' => return Some(program),
                '\\' => program.push(it.next()?),
                '%' => program.push(it.next().filter(|c| *c == '%')?),
                c => program.push(c),
            }
        }
    }

    pub(super) fn make_shortcut(link: &Path, program: &Path, about: &str) -> std::io::Result<()> {
        use std::os::unix::fs::PermissionsExt;
        let text = |p: &Path| p.to_str().map(String::from).ok_or_else(|| Error::other("its path is not Unicode"));
        let name = link.file_stem().and_then(|n| n.to_str()).unwrap_or("TotK NS2E");
        let folder = program.parent().unwrap_or(Path::new("/"));
        let icon = folder.join(format!("{name}.png"));
        let icon = if icon.is_file() { format!("Icon={}\n", value(&text(&icon)?)) } else { String::new() };
        let run = exec(&text(program)?);
        let entry = format!(
            "[Desktop Entry]\nType=Application\nName={}\nComment={}\nExec={run} --output user\nPath={}\n{icon}\
             Terminal=false\nCategories=Game;\nActions=setup;\n\n\
             [Desktop Action setup]\nName=Setup options\nExec={run} setup --output user\n",
            value(name),
            value(about),
            value(&text(folder)?),
        );
        crate::fsx::write_if_changed(link, entry.as_bytes()).map_err(|e| Error::other(e.to_string()))?;
        // (a desktop asks before it starts an entry that is no program)
        std::fs::set_permissions(link, std::fs::Permissions::from_mode(0o755))
    }

    pub(super) fn shortcut_target(link: &Path) -> Option<PathBuf> {
        let text = std::fs::read_to_string(link).ok()?;
        text.lines().find_map(|l| l.strip_prefix("Exec=")).and_then(program_of).map(PathBuf::from)
    }
}

#[cfg(windows)]
#[allow(unsafe_code)]
mod imp {
    use super::{DriveKind, Known, Progress};
    use std::os::windows::ffi::{OsStrExt, OsStringExt};
    use std::path::{Path, PathBuf};
    use windows::Win32::System::Com::{
        CLSCTX_INPROC_SERVER, COINIT_APARTMENTTHREADED, CoCreateInstance, CoInitializeEx, CoTaskMemFree,
        CoUninitialize, IPersistFile, STGM_READ,
    };
    use windows::Win32::UI::Shell::{
        FOLDERID_Desktop, FOLDERID_Documents, FOLDERID_Downloads, FOLDERID_Programs, IShellLinkW, ITaskbarList3,
        KF_FLAG_DEFAULT, SHGetKnownFolderPath, ShellLink, TBPF_ERROR, TBPF_NOPROGRESS, TBPF_NORMAL, TaskbarList,
    };
    use windows::core::{Interface, PCWSTR};

    /// (COM is started on the windows' thread by winit, for its drag and drop, and stays so)
    pub(super) struct Taskbar(ITaskbarList3);

    impl Taskbar {
        pub(super) fn new() -> Option<Taskbar> {
            // SAFETY: the shell's own object, made and used on one thread with COM started.
            unsafe {
                let t: ITaskbarList3 = CoCreateInstance(&TaskbarList, None, CLSCTX_INPROC_SERVER).ok()?;
                t.HrInit().ok()?;
                Some(Taskbar(t))
            }
        }

        pub(super) fn show(&self, hwnd: isize, p: Progress) {
            let window = windows::Win32::Foundation::HWND(hwnd as *mut _);
            // SAFETY: plain calls with a window handle; one that is gone is an error code, dropped: only the button's
            // colour is at stake.
            unsafe {
                let (state, at) = match p {
                    Progress::None => (TBPF_NOPROGRESS, None),
                    Progress::At(f) => (TBPF_NORMAL, Some((f.clamp(0.0, 1.0) * 1000.0) as u64)),
                    Progress::Stopped => (TBPF_ERROR, Some(1000)),
                };
                let _ = self.0.SetProgressState(window, state);
                if let Some(at) = at {
                    let _ = self.0.SetProgressValue(window, at, 1000);
                }
            }
        }
    }

    pub(super) fn chime() {
        use windows_sys::Win32::System::Diagnostics::Debug::MessageBeep;
        const MB_ICONASTERISK: u32 = 0x40;
        // SAFETY: a plain call; the sound plays on its own.
        unsafe { MessageBeep(MB_ICONASTERISK) };
    }

    fn wide(p: &Path) -> Vec<u16> {
        p.as_os_str().encode_wide().chain([0]).collect()
    }

    pub(super) fn known(which: Known) -> Option<PathBuf> {
        let id = match which {
            Known::Desktop => FOLDERID_Desktop,
            Known::Programs => FOLDERID_Programs,
            Known::Downloads => FOLDERID_Downloads,
            Known::Documents => FOLDERID_Documents,
        };
        // SAFETY: the call gives a NUL-terminated string of the shell's own, read once and freed as its documentation
        // says.
        unsafe {
            let p = SHGetKnownFolderPath(&id, KF_FLAG_DEFAULT, None).ok()?;
            let path = PathBuf::from(std::ffi::OsString::from_wide(p.as_wide()));
            CoTaskMemFree(Some(p.as_ptr().cast()));
            Some(path)
        }
    }

    pub(super) fn drive(path: &Path) -> (DriveKind, String) {
        use windows_sys::Win32::Storage::FileSystem::{GetDriveTypeW, GetVolumeInformationW, GetVolumePathNameW};
        // (winbase.h's DRIVE_*)
        const REMOVABLE: u32 = 2;
        const REMOTE: u32 = 4;
        const CDROM: u32 = 5;
        let name = wide(path);
        let (mut root, mut fs) = ([0u16; 512], [0u16; 64]);
        // SAFETY: each call reads NUL-terminated strings of ours and writes at most the lengths given.
        unsafe {
            if GetVolumePathNameW(name.as_ptr(), root.as_mut_ptr(), root.len() as u32) == 0 {
                return (DriveKind::Fixed, String::new());
            }
            let kind = match GetDriveTypeW(root.as_ptr()) {
                REMOVABLE => DriveKind::Removable,
                REMOTE => DriveKind::Network,
                CDROM => DriveKind::Disc,
                _ => DriveKind::Fixed,
            };
            let none = std::ptr::null_mut();
            let ok = GetVolumeInformationW(
                root.as_ptr(),
                none,
                0,
                std::ptr::null_mut(),
                std::ptr::null_mut(),
                std::ptr::null_mut(),
                fs.as_mut_ptr(),
                fs.len() as u32,
            );
            let n = fs.iter().position(|&c| c == 0).unwrap_or(0);
            let fs = if ok != 0 { String::from_utf16_lossy(&fs[..n]).to_uppercase() } else { String::new() };
            (kind, fs)
        }
    }

    /// `f` with COM started on this thread (left as it was where another part started it another way).
    fn with_com<T>(f: impl FnOnce() -> windows::core::Result<T>) -> std::io::Result<T> {
        // SAFETY: started and ended in pairs on this thread; every COM object of `f` is dropped before the end.
        let started = unsafe { CoInitializeEx(None, COINIT_APARTMENTTHREADED) }.is_ok();
        let r = f();
        if started {
            // SAFETY: as above.
            unsafe { CoUninitialize() };
        }
        r.map_err(|e| std::io::Error::other(e.to_string()))
    }

    pub(super) fn make_shortcut(link: &Path, program: &Path, about: &str) -> std::io::Result<()> {
        let (to, at) = (wide(program), wide(link));
        let folder = wide(program.parent().unwrap_or(Path::new("")));
        let about: Vec<u16> = about.encode_utf16().chain([0]).collect();
        // SAFETY: every string is ours and NUL-terminated for the length of the calls.
        with_com(|| unsafe {
            let l: IShellLinkW = CoCreateInstance(&ShellLink, None, CLSCTX_INPROC_SERVER)?;
            l.SetPath(PCWSTR(to.as_ptr()))?;
            l.SetWorkingDirectory(PCWSTR(folder.as_ptr()))?;
            l.SetIconLocation(PCWSTR(to.as_ptr()), 0)?;
            l.SetDescription(PCWSTR(about.as_ptr()))?;
            l.cast::<IPersistFile>()?.Save(PCWSTR(at.as_ptr()), true)
        })
    }

    pub(super) fn shortcut_target(link: &Path) -> Option<PathBuf> {
        let at = wide(link);
        let mut to = [0u16; 1024];
        // SAFETY: as in make_shortcut; GetPath writes at most the slice it is given.
        with_com(|| unsafe {
            let l: IShellLinkW = CoCreateInstance(&ShellLink, None, CLSCTX_INPROC_SERVER)?;
            l.cast::<IPersistFile>()?.Load(PCWSTR(at.as_ptr()), STGM_READ)?;
            l.GetPath(&mut to, std::ptr::null_mut(), 0)
        })
        .ok()?;
        let n = to.iter().position(|&c| c == 0)?;
        (n > 0).then(|| PathBuf::from(std::ffi::OsString::from_wide(&to[..n])))
    }
}

#[cfg(all(test, windows))]
mod tests {
    use super::*;

    #[test]
    fn a_shortcut_names_its_program_and_only_its_own_is_removed() {
        let d = std::env::temp_dir().join(format!("totk-shortcut-{}-é", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(d.join("Desktop")).unwrap();
        let (program, other) = (d.join("TotK-NS2E.exe"), d.join("other.exe"));
        std::fs::write(&program, b"").unwrap();
        std::fs::write(&other, b"").unwrap();
        let link = d.join("Desktop/TotK NS2E.lnk");
        make_shortcut(&link, &program, "The game").unwrap();
        assert_eq!(shortcut_target(&link).unwrap().file_name().unwrap(), "TotK-NS2E.exe");
        assert!(!remove_shortcut(&link, &other) && link.is_file(), "another program's stays");
        assert!(remove_shortcut(&link, &program) && !link.exists());
        std::fs::write(&link, b"not a shortcut").unwrap();
        assert!(!remove_shortcut(&link, &program) && link.is_file(), "a file that is none stays");
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn a_drive_says_its_kind_and_file_system() {
        let (kind, fs) = drive(&std::env::temp_dir());
        assert!(kind == DriveKind::Fixed && !fs.is_empty(), "{kind:?} {fs}");
    }
}

#[cfg(all(test, not(windows)))]
mod linux_tests {
    use super::*;

    #[test]
    fn a_desktop_entry_names_its_program_and_only_its_own_is_removed() {
        let d = std::env::temp_dir().join(format!("totk-shortcut-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        for folder in ["TotK NS2E", "a \"b\" $c `d` 100% \\ é"] {
            let home = d.join(folder);
            std::fs::create_dir_all(&home).unwrap();
            let (program, link) = (home.join("TotK-NS2E"), d.join(shortcut_name("TotK NS2E")));
            std::fs::write(home.join("TotK NS2E.png"), b"").unwrap();
            make_shortcut(&link, &program, "The game").unwrap();
            assert_eq!(shortcut_target(&link).as_deref(), Some(program.as_path()));
            assert!(std::fs::read_to_string(&link).unwrap().contains("\nIcon=/"));
            assert!(!remove_shortcut(&link, &d.join("other")) && link.is_file(), "another program's stays");
            assert!(remove_shortcut(&link, &program) && !link.exists());
        }
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn the_player_s_folders_are_read_as_xdg_user_dirs_writes_them() {
        let text =
            "# made\nXDG_DESKTOP_DIR=\"$HOME/Bureau\"\nXDG_DOWNLOAD_DIR=\"/data/dl\"\nXDG_DOCUMENTS_DIR=\"$HOME/\"\n";
        let of = |key| imp::user_dir(text, key, Path::new("/home/p"));
        assert_eq!(of("XDG_DESKTOP_DIR"), Some("/home/p/Bureau".into()));
        assert_eq!(of("XDG_DOWNLOAD_DIR"), Some("/data/dl".into()));
        assert_eq!(of("XDG_DOCUMENTS_DIR"), None, "the home folder: none");
        assert_eq!(of("XDG_MUSIC_DIR"), None);
    }
}
