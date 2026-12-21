//! A folder removed with everything in it, where the standard library gives up. Without a feature: build-core, and so
//! the game, removes by it too.

use std::path::Path;

/// ERROR_REPARSE_POINT_ENCOUNTERED: what `std::fs::remove_dir_all` gives on Windows for a tree with an entry it will not
/// open. It opens each with `OBJ_DONT_REPARSE`, which refuses one a filter driver (a cloud folder's, a disk tool's)
/// made a reparse point, and the whole removal stops there (issue #14: every build stopped at its work folder's exefs).
const REPARSE_POINT_ENCOUNTERED: i32 = 4395;

/// `std::fs::remove_dir_all`, and where Windows refuses it for a reparse point, the tree removed an entry at a time by
/// its path: a link or a junction is removed itself, never followed.
pub fn remove_dir_all(dir: &Path) -> std::io::Result<()> {
    remove_dir_all_after(std::fs::remove_dir_all(dir), dir)
}

fn remove_dir_all_after(first: std::io::Result<()>, dir: &Path) -> std::io::Result<()> {
    match first {
        Err(e) if e.raw_os_error() == Some(REPARSE_POINT_ENCOUNTERED) => remove_by_path(dir),
        done => done,
    }
}

fn remove_by_path(path: &Path) -> std::io::Result<()> {
    // (a link's own metadata: a link or a junction to a folder is no folder here, so it is not gone into)
    if std::fs::symlink_metadata(path)?.is_dir() {
        for entry in std::fs::read_dir(path)? {
            remove_by_path(&entry?.path())?;
        }
        return std::fs::remove_dir(path);
    }
    match std::fs::remove_file(path) {
        // (Windows removes a junction or a link to a folder as a folder: the link alone)
        Err(e) if cfg!(windows) => std::fs::remove_dir(path).map_err(|_| e),
        done => done,
    }
}

#[cfg(test)]
mod tests {
    /// (issue #14) A tree Windows refuses to remove for a reparse point is removed by its paths, a link in it without
    /// what it points to; any other error is said as it was, with nothing removed.
    #[test]
    fn a_tree_refused_for_a_reparse_point_is_removed_and_links_are_not_followed() {
        let d = std::env::temp_dir().join(format!("build-tools-reparse-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        let (tree, kept) = (d.join("exefs"), d.join("kept"));
        std::fs::create_dir_all(tree.join("sub/deep")).unwrap();
        std::fs::create_dir_all(&kept).unwrap();
        for f in [tree.join("main"), tree.join("sub/deep/rtld"), kept.join("file")] {
            std::fs::write(f, "x").unwrap();
        }
        #[cfg(unix)]
        std::os::unix::fs::symlink(&kept, tree.join("sub/link")).unwrap();
        let refused = |code| Err(std::io::Error::from_raw_os_error(code));
        let other = super::remove_dir_all_after(refused(5), &tree).unwrap_err();
        assert_eq!(other.raw_os_error(), Some(5));
        assert!(tree.join("sub/deep/rtld").is_file(), "another error removes nothing");
        super::remove_dir_all_after(refused(super::REPARSE_POINT_ENCOUNTERED), &tree).unwrap();
        assert!(!tree.exists());
        assert!(kept.join("file").is_file(), "what the link points to stays");
        std::fs::remove_dir_all(&d).unwrap();
    }
}
