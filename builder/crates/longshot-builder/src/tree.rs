//! Folders of the player's walked, copied and emptied file by file, for the setup's Move and Remove (relocate.rs,
//! remove.rs). A link (a symbolic link, a junction, any reparse point) is never gone into, never copied and never
//! removed: what it leads to is another folder's, and the link itself was not made by the setup.

use std::io;
use std::path::{Component, Path, PathBuf};

/// A file and its size.
pub type Sized = (PathBuf, u64);

/// What is under a folder.
#[derive(Clone, Debug, Default)]
pub struct Tree {
    /// Its files.
    pub files: Vec<Sized>,
    /// Its folders and it, each after the ones in it.
    pub dirs: Vec<PathBuf>,
    /// The links in it, not gone into.
    pub links: Vec<PathBuf>,
}

impl Tree {
    /// Another folder's added.
    pub fn add(&mut self, other: Tree) {
        self.files.extend(other.files);
        self.dirs.extend(other.dirs);
        self.links.extend(other.links);
    }
}

fn link(m: &std::fs::Metadata) -> bool {
    #[cfg(windows)]
    {
        use std::os::windows::fs::MetadataExt;
        const FILE_ATTRIBUTE_REPARSE_POINT: u32 = 0x400;
        m.file_attributes() & FILE_ATTRIBUTE_REPARSE_POINT != 0
    }
    #[cfg(not(windows))]
    m.is_symlink()
}

/// Whether `p` itself is a link.
pub fn is_link(p: &Path) -> bool {
    std::fs::symlink_metadata(p).is_ok_and(|m| link(&m))
}

/// Whether `p` can be reached from `root` through folders alone: it is under it, by names only, and neither `root` nor
/// anything from there to `p` is a link.
pub fn plain(root: &Path, p: &Path) -> bool {
    let Ok(rest) = p.strip_prefix(root) else { return false };
    let mut at = root.to_path_buf();
    if is_link(&at) {
        return false;
    }
    for c in rest.components() {
        let Component::Normal(name) = c else { return false };
        at.push(name);
        if is_link(&at) {
            return false;
        }
    }
    true
}

/// Everything under `dir` (it, when it is a file); nothing when it is not there.
pub fn walk(dir: &Path) -> Tree {
    let mut t = Tree::default();
    into(dir, &mut t);
    t
}

fn into(p: &Path, t: &mut Tree) {
    let Ok(m) = std::fs::symlink_metadata(p) else { return };
    if link(&m) {
        t.links.push(p.to_path_buf());
    } else if m.is_dir() {
        for e in std::fs::read_dir(p).into_iter().flatten().flatten() {
            into(&e.path(), t);
        }
        t.dirs.push(p.to_path_buf());
    } else if m.is_file() {
        t.files.push((p.to_path_buf(), m.len()));
    }
}

/// The file `p` under `root` removed. Refused through a link, whenever it was put there.
pub fn remove_file(root: &Path, p: &Path) -> io::Result<()> {
    if !plain(root, p) {
        return Err(io::Error::other("a link is on the way to it"));
    }
    let m = std::fs::symlink_metadata(p)?;
    if !m.is_file() {
        return Err(io::Error::other("it is not a file"));
    }
    // (Windows removes no read-only file)
    #[cfg(windows)]
    if m.permissions().readonly() {
        let mut w = m.permissions();
        #[expect(clippy::permissions_set_readonly_false, reason = "Windows' attribute alone, on a file about to go")]
        w.set_readonly(false);
        let _ = std::fs::set_permissions(p, w);
    }
    std::fs::remove_file(p)
}

/// The folder `p` under `root` removed when nothing is in it.
pub fn remove_empty(root: &Path, p: &Path) -> bool {
    plain(root, p) && std::fs::remove_dir(p).is_ok()
}

#[cfg(test)]
pub mod tests {
    use super::*;
    use crate::home::tests::scratch;

    /// `link` made to lead to the folder `to`: a junction on Windows, which any user can make.
    pub fn lead(link: &Path, to: &Path) {
        std::fs::create_dir_all(link.parent().unwrap()).unwrap();
        #[cfg(windows)]
        {
            // (cmd takes `/x` of a path for an option)
            let named = |p: &Path| p.display().to_string().replace('/', "\\");
            let mut c = std::process::Command::new("cmd");
            c.args(["/c", "mklink", "/J", &named(link), &named(to)]).stdout(std::process::Stdio::null());
            assert!(c.status().unwrap().success(), "a junction");
        }
        #[cfg(unix)]
        std::os::unix::fs::symlink(to, link).unwrap();
        assert!(is_link(link));
    }

    #[test]
    fn a_link_is_seen_not_followed_and_nothing_is_removed_through_it() {
        let d = scratch("tree");
        let (home, other) = (d.join("home"), d.join("other"));
        std::fs::create_dir_all(home.join("a/b")).unwrap();
        std::fs::create_dir_all(&other).unwrap();
        std::fs::write(home.join("a/b/f"), "12").unwrap();
        std::fs::write(other.join("photo.jpg"), "x").unwrap();
        lead(&home.join("a/out"), &other);
        let t = walk(&home);
        assert_eq!(t.files, [(home.join("a").join("b").join("f"), 2)]);
        assert_eq!(t.links, [home.join("a").join("out")]);
        assert_eq!(t.dirs.last(), Some(&home));
        assert!(plain(&home, &home.join("a/b/f")) && !plain(&home, &home.join("a/out/photo.jpg")));
        assert!(!plain(&home, &home.join("a/../../other/photo.jpg")) && !plain(&home, &other.join("photo.jpg")));
        assert!(remove_file(&home, &home.join("a/out/photo.jpg")).is_err());
        assert!(remove_file(&home, &home.join("a/out")).is_err() && !remove_empty(&home, &home.join("a/out")));
        assert!(!remove_empty(&home, &home.join("a")), "not empty");
        assert!(other.join("photo.jpg").is_file());
        // (a root that is a link itself: nothing under it either)
        lead(&d.join("way"), &home);
        assert!(remove_file(&d.join("way"), &d.join("way/a/b/f")).is_err() && walk(&d.join("way")).files.is_empty());
        remove_file(&home, &home.join("a/b/f")).unwrap();
        assert!(remove_empty(&home, &home.join("a/b")));
        std::fs::remove_dir(home.join("a/out")).or_else(|_| std::fs::remove_file(home.join("a/out"))).unwrap();
        std::fs::remove_dir(d.join("way")).or_else(|_| std::fs::remove_file(d.join("way"))).unwrap();
        let _ = std::fs::remove_dir_all(&d);
    }
}
