//! A DualSense's or DualShock 4's touchpad kept from moving the desktop's mouse while the game is in front (Linux).
//!
//! The kernel's driver (`hid-playstation`) gives the touchpad as an input device of its own, which the desktop takes for a
//! laptop's: a finger on it moves the pointer and a click is a mouse click, in the game too. Held here (`EVIOCGRAB`), its
//! events come to this process alone, which reads none. The game's own reading of the controller is another way
//! (SDL's, from the HID node), so the touchpad's click still opens the map. The kernel ends the hold when the file is
//! closed, so a builder that dies leaves nothing behind.

use std::path::{Path, PathBuf};

/// The touchpads in `class` (`/sys/class/input`): each event node's name, and its device's folder, which is another
/// each time it is plugged in.
#[must_use]
pub fn touchpads_in(class: &Path) -> Vec<(String, PathBuf)> {
    let text = |p: PathBuf| std::fs::read_to_string(p).unwrap_or_default();
    let mut all: Vec<_> = std::fs::read_dir(class)
        .into_iter()
        .flatten()
        .flatten()
        .filter_map(|e| {
            let name = e.file_name().into_string().ok().filter(|n| n.starts_with("event"))?;
            let device = e.path().join("device");
            (text(device.join("id/vendor")).trim() == "054c" && text(device.join("name")).trim().ends_with("Touchpad"))
                .then(|| device.canonicalize().ok().map(|d| (name, d)))?
        })
        .collect();
    all.sort();
    all
}

#[cfg(target_os = "linux")]
pub use hold::Hold;

#[cfg(target_os = "linux")]
#[allow(unsafe_code)]
mod hold {
    use super::{Path, PathBuf, touchpads_in};
    use std::fs::File;
    use std::os::fd::AsRawFd;
    use std::os::unix::fs::OpenOptionsExt;
    use std::time::{Duration, Instant};

    /// `EVIOCGRAB` and `EVIOCGKEY(96)` (linux/input.h).
    const GRAB: u32 = 0x4004_4590;
    const KEYS: u32 = 0x8060_4518;

    /// The touchpads held.
    #[derive(Default)]
    pub struct Hold {
        held: Vec<(PathBuf, File)>,
        looked: Option<Instant>,
        /// (a device that could not be opened is said once)
        said: Option<PathBuf>,
    }

    impl Hold {
        /// Every touchpad there is held, or none: called at each poll, it looks for new ones once a second.
        pub fn set(&mut self, want: bool) {
            if !want {
                self.held.clear();
                self.looked = None;
                return;
            }
            if self.looked.is_some_and(|t| t.elapsed() < Duration::from_secs(1)) {
                return;
            }
            self.looked = Some(Instant::now());
            let there = touchpads_in(Path::new("/sys/class/input"));
            self.held.retain(|(d, _)| there.iter().any(|(_, at)| at == d));
            for (name, device) in there {
                if self.held.iter().any(|(d, _)| *d == device) {
                    continue;
                }
                match take(&Path::new("/dev/input").join(&name)) {
                    Ok(Some(f)) => self.held.push((device, f)),
                    Ok(None) => self.looked = None, // (a finger is on it: tried again at the next poll)
                    Err(e) if self.said.as_ref() != Some(&device) => {
                        tracing::warn!(target: crate::pads::TARGET, "pads: a controller's touchpad still moves the mouse: {name}: {e}");
                        self.said = Some(device);
                    }
                    Err(_) => {}
                }
            }
        }
    }

    /// One held; `None` while it is touched or pressed, as the desktop would never hear of the release.
    fn take(node: &Path) -> std::io::Result<Option<File>> {
        let f = File::options().read(true).custom_flags(libc::O_NONBLOCK | libc::O_CLOEXEC).open(node)?;
        let mut keys = [0u8; 96];
        // SAFETY: EVIOCGKEY writes at most the 96 bytes its number names.
        if unsafe { libc::ioctl(f.as_raw_fd(), KEYS as _, keys.as_mut_ptr()) } < 0 {
            return Err(std::io::Error::last_os_error());
        }
        if keys.iter().any(|&b| b != 0) {
            return Ok(None);
        }
        // SAFETY: EVIOCGRAB takes its argument by value.
        if unsafe { libc::ioctl(f.as_raw_fd(), GRAB as _, 1) } < 0 {
            return Err(std::io::Error::last_os_error());
        }
        Ok(Some(f))
    }
}

#[cfg(all(test, unix))]
mod tests {
    use super::touchpads_in;

    #[test]
    fn only_sony_s_touchpads_are_found_and_a_replugged_one_is_another() {
        let root = std::env::temp_dir().join(format!("pad-touch-{}", std::process::id()));
        let class = root.join("class");
        std::fs::create_dir_all(&class).unwrap();
        let plug = |event: &str, input: &str, vendor: &str, name: &str| {
            let device = root.join(input);
            std::fs::create_dir_all(device.join("id")).unwrap();
            std::fs::write(device.join("id/vendor"), format!("{vendor}\n")).unwrap();
            std::fs::write(device.join("name"), format!("{name}\n")).unwrap();
            std::fs::create_dir_all(class.join(event)).unwrap();
            std::os::unix::fs::symlink(&device, class.join(event).join("device")).unwrap();
        };
        plug("event20", "input40", "054c", "DualSense Wireless Controller");
        plug("event21", "input41", "054c", "DualSense Wireless Controller Motion Sensors");
        plug("event5", "input9", "06cb", "Laptop Touchpad");
        plug("mouse2", "input43", "054c", "DualSense Wireless Controller Touchpad");
        assert!(touchpads_in(&class).is_empty());
        plug("event22", "input42", "054c", "DualSense Wireless Controller Touchpad");
        let first = touchpads_in(&class);
        assert_eq!(first.len(), 1);
        assert_eq!(first[0].0, "event22");
        std::fs::remove_dir_all(class.join("event22")).unwrap();
        plug("event22", "input50", "054c", "DualSense Wireless Controller Touchpad");
        assert_ne!(touchpads_in(&class), first);
        std::fs::remove_dir_all(&root).unwrap();
        assert!(touchpads_in(&class).is_empty());
    }
}
