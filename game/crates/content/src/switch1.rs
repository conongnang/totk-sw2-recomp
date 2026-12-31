//! Mods made for the Switch 1 game in the Switch 2 Edition of Tears of the Kingdom: what of them the game reads.
//!
//! The Switch 2 Edition's RomFS is the Switch 1 game 1.4.3's with its upgrade pack laid over it. The pack carries a
//! Switch 2 copy of every platform file: the Switch 1 name's `.Nin_NX_NVN.` becomes `.Nin_Ounce_NVN2.` (the heap table,
//! the resource size table, the UI layout archives, the shader archives, the effects), and the game reads the Switch 2
//! copy. A 1.4.3 mod that ships a Switch 1 platform file has it served at its Switch 1 path, where the game never looks:
//! [`report`] says so, a line a mod, naming the Switch 2 file the game reads instead. Such a file is not moved to the
//! Switch 2 name: the two copies differ (layouts rebuilt, shaders and effects built for NVN 2).
//!
//! **The shared ones.** Of the game's 1,614 such pairs 17 are one file under two names: the fonts (`Font/Font`), one
//! layout (`Boot`) and 15 effects. A mod's Switch 1 copy of one of those is a Switch 2 copy as well: [`serve_shared`]
//! serves it at both names. A translation with letters the game's fonts lack brings its fonts this way.
//!
//! **The texture heap.** HD texture packs made for emulators grow `TextureHeap` and its parent in their own Switch 1
//! heap table (`System/HeapSize/Product.Nin_NX_NVN.HeapDef.byml.zs`): 1.4.3's is 506,880 KiB, too little for their
//! textures (TotK Recomp's `runtime/resolution.c` grows it to what such a table asks). The Switch 2 Edition's own table
//! (`Product.Nin_Ounce_NVN2.HeapDef`) has 4,587,520 KiB, larger than any such pack asks (about 3.8 GiB), so nothing
//! needs growing: [`report`] compares the two and says when a pack would want more.

use crate::byml::{Document, Node};
use crate::layers::{self, Builder, Table};
use crate::merge::Rom;
use crate::restbl::SizeHost;

/// The Switch 1 platform files' part of a name.
const NX: &str = ".nin_nx_nvn.";
/// The Switch 2 platform files' part.
const OUNCE: &str = ".Nin_Ounce_NVN2.";
/// The heap table at its Switch 1 path.
pub const HEAPDEF_NX: &str = "System/HeapSize/Product.Nin_NX_NVN.HeapDef.byml.zs";
/// The heap table at the Switch 2 Edition's path, the one the game reads.
pub const HEAPDEF_OUNCE: &str = "System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs";
/// The heap table read at most (decoded): the game's is under 2 KiB.
const HEAPDEF_MAX: usize = 1 << 20;
/// Names said a mod, at most.
const NAMED: usize = 3;

/// The Switch 2 name of a Switch 1 platform file (`.Nin_NX_NVN.` in any case), `None` for another name.
#[must_use]
pub fn ounce_name(rel: &str) -> Option<String> {
    let at = rel.to_ascii_lowercase().find(NX)?;
    Some(format!("{}{OUNCE}{}", &rel[..at], &rel[at + NX.len()..]))
}

/// A heap's size (KiB) in a decoded heap table: `Heaps/<name>/Size`.
#[must_use]
pub fn heap_kib(heapdef: &[u8], name: &str) -> Option<i64> {
    let doc = Document::read(heapdef).ok()?;
    match doc.root?.as_dict()?.get("Heaps")?.get(name)?.get("Size")? {
        Node::Int(v) => Some(i64::from(*v)),
        Node::UInt(v) => Some(i64::from(*v)),
        Node::Int64(v) => Some(*v),
        _ => None,
    }
}

/// Each file the layers have at a Switch 1 platform path served at the Switch 2 path too, where the game's own two files
/// are the same bytes: what each layer has at the Switch 1 path becomes its copy at the Switch 2 one, unless it has a
/// file of its own there. The pairs (as they are spelled) that gained a copy.
pub fn serve_shared(b: &mut Builder<'_>, rom: &dyn Rom) -> Vec<(String, String)> {
    let pairs: Vec<(String, String)> = b
        .table()
        .iter()
        .filter(|(_, e)| !e.is_dir() && e.top().is_some())
        .filter_map(|(_, e)| Some((e.rel().to_owned(), ounce_name(e.rel())?)))
        .collect();
    let mut out = Vec::new();
    for (nx, ounce) in pairs {
        // (their stored sizes first: nearly every pair differs there, and nothing is read)
        let size = rom.game_size(&nx);
        if size.is_none() || size != rom.game_size(&ounce) {
            continue;
        }
        let game = rom.game(&nx);
        if game.is_some() && game == rom.game(&ounce) && b.share(&layers::key(&nx), &layers::key(&ounce), &ounce) > 0 {
            out.push((nx, ounce));
        }
    }
    out
}

/// The lines said of the files the layers serve at a Switch 1 platform path whose Switch 2 copy the game has, a line a
/// mod (its folder, how many, the first few with the file the game reads instead), and of a Switch 1 heap table's
/// texture heap against the game's own, and of a text archive the game has none of (a translation for another version of
/// the game). Each is logged too.
pub fn report(table: &Table, host: &dyn SizeHost) -> Vec<String> {
    // (by mod: its folder, the files)
    let mut by_mod: Vec<(String, Vec<(String, String)>)> = Vec::new();
    let mut lines = Vec::new();
    for (_, e) in table.iter() {
        let (Some(top), false) = (e.top(), e.is_dir()) else { continue };
        let folder = mod_folder(&top.host.to_string_lossy(), e.rel());
        if is_texts(e.rel()) && host.game_file(e.rel()).is_none() {
            lines.push(format!(
                "mods: {folder}: {}: the game has no text file of this name: the mod's text is for another version of the \
                 game, or a language it does not have, and is not shown",
                e.rel()
            ));
            continue;
        }
        let Some(ounce) = ounce_name(e.rel()) else { continue };
        let Some((ounce, _)) = host.game_file(&ounce) else { continue };
        if table.find(&layers::key(&ounce)).and_then(|o| o.top()).is_some_and(|o| o.host == top.host) {
            continue; // (served there too: serve_shared)
        }
        if crate::restbl::is_size_table(&layers::key(e.rel())) {
            continue; // (used: the size table's fit raises the game's entries to it)
        }
        match by_mod.iter_mut().find(|(f, _)| *f == folder) {
            Some((_, files)) => files.push((e.rel().to_owned(), ounce)),
            None => by_mod.push((folder, vec![(e.rel().to_owned(), ounce)])),
        }
        if e.rel().eq_ignore_ascii_case(HEAPDEF_NX)
            && let Some(line) = texture_heap(host, e.served())
        {
            lines.push(line);
        }
    }
    for (folder, files) in &by_mod {
        let named: Vec<String> = files.iter().take(NAMED).map(|(nx, o)| format!("{nx} (the game reads {o})")).collect();
        lines.push(format!(
            "mods: {folder}: {} Switch 1 platform file{} the Switch 2 Edition does not read, its own copy in their place: \
             {}{}",
            files.len(),
            if files.len() == 1 { "" } else { "s" },
            named.join(", "),
            if files.len() > NAMED { ", ..." } else { "" }
        ));
    }
    for l in &lines {
        host_sys::log::info(l);
    }
    lines
}

/// What a mod's Switch 1 heap table asks of the texture heap, against the Switch 2 Edition's own table.
fn texture_heap(host: &dyn SizeHost, served: Option<&std::path::Path>) -> Option<String> {
    let mine = heap_kib(&host.host_zs(served?)?, "TextureHeap")?;
    let (spelled, _) = host.game_file(HEAPDEF_OUNCE)?;
    let game = host.game_zs(&spelled).filter(|raw| raw.len() <= HEAPDEF_MAX)?;
    let game = heap_kib(&game, "TextureHeap")?;
    Some(if mine <= game {
        format!(
            "mods: a Switch 1 heap table asks for a texture heap of {mine} KiB; the Switch 2 Edition's own has {game} \
             KiB: nothing to grow"
        )
    } else {
        format!(
            "mods: a Switch 1 heap table asks for a texture heap of {mine} KiB, more than the Switch 2 Edition's {game} \
             KiB: the texture heap is not grown (the pack's textures may stream out sooner)"
        )
    })
}

/// Whether a RomFS path is a text archive's (`Mals/<language>.Product.<n>.sarc.zs`).
#[must_use]
pub fn is_texts(rel: &str) -> bool {
    let k = layers::key(rel);
    k.starts_with("mals/") && k.ends_with(".sarc.zs")
}

/// A mod's folder from one of its files' host path: the part before its `romfs` folder, or before the file's RomFS path
/// (a data folder has no `romfs`).
fn mod_folder(host: &str, rel: &str) -> String {
    let lower = host.to_ascii_lowercase().replace('\\', "/");
    let end = lower.rfind("/romfs/").or_else(|| lower.strip_suffix(&layers::key(rel))?.strip_suffix('/').map(str::len));
    end.map_or_else(|| host.to_owned(), |at| host[..at].to_owned())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::layers::Layers;
    use crate::restbl::tests::FakeSizes;
    use std::path::{Path, PathBuf};

    #[test]
    fn the_switch_2_name_of_a_switch_1_platform_file() {
        assert_eq!(
            ounce_name("UI/LayoutArchive/Common.Product.143.Nin_NX_NVN.blarc.zs").as_deref(),
            Some("UI/LayoutArchive/Common.Product.143.Nin_Ounce_NVN2.blarc.zs")
        );
        assert_eq!(ounce_name("Mals/USen.Product.142.sarc.zs"), None);
    }

    /// A heap table with `TextureHeap` of `kib` (a BYML v7 document made by this crate's writer).
    fn heapdef(kib: i32) -> Vec<u8> {
        let mut heap = crate::byml::Dict::new();
        heap.insert("Size", Node::Int(kib));
        let mut heaps = crate::byml::Dict::new();
        heaps.insert("TextureHeap", Node::Dict(heap));
        let mut root = crate::byml::Dict::new();
        root.insert("Heaps", Node::Dict(heaps));
        Document { big_endian: false, version: 7, root: Some(Node::Dict(root)) }.write().unwrap()
    }

    #[test]
    fn a_mods_folder_is_named_with_and_without_a_romfs() {
        assert_eq!(mod_folder("/p/mods/hd/romfs/UI/a.zs", "UI/a.zs"), "/p/mods/hd");
        assert_eq!(mod_folder("D:\\p\\mods\\Words\\Mals\\USen.sarc.zs", "Mals/USen.sarc.zs"), "D:\\p\\mods\\Words");
    }

    #[test]
    fn texts_for_another_version_are_said() {
        host_sys::fake::reset();
        let h = FakeSizes::default();
        let layers = Box::new(Layers::new());
        let mut b = layers.builder();
        let rel = "Mals/USen.Product.110.sarc.zs";
        b.add(
            &crate::layers::key(rel),
            Path::new("/p/mods/pl/romfs/Mals/USen.Product.110.sarc.zs"),
            rel,
            1,
            0,
            false,
            1,
        );
        let lines = report(b.table(), &h);
        assert!(lines.len() == 1 && lines[0].starts_with("mods: /p/mods/pl: Mals/USen.Product.110"), "{lines:?}");
    }

    #[test]
    fn a_switch_1_platform_file_is_said_with_the_texture_heap() {
        host_sys::fake::reset();
        let mut h = FakeSizes::default();
        h.game.insert(HEAPDEF_OUNCE.into(), heapdef(4_587_520));
        h.game.insert("UI/LayoutArchive/Common.Product.143.Nin_Ounce_NVN2.blarc.zs".into(), vec![0; 4]);
        h.game.insert("System/Resource/ResourceSizeTable.Product.143.Nin_Ounce_NVN2.rsizetable.zs".into(), vec![0; 4]);
        let layers = Box::new(Layers::new());
        let mut b = layers.builder();
        let files: [(&str, Vec<u8>); 4] = [
            // (the size table's fit takes it: not said)
            ("System/Resource/ResourceSizeTable.Product.143.Nin_NX_NVN.rsizetable.zs", vec![0; 4]),
            (HEAPDEF_NX, heapdef(3_900_000)),
            ("UI/LayoutArchive/Common.Product.143.Nin_NX_NVN.blarc.zs", vec![0; 4]),
            ("Shader/Only.Product.143.Nin_NX_NVN.bfsha", vec![0; 4]), // (no Switch 2 copy: not said)
        ];
        for (rel, bytes) in files {
            let host = PathBuf::from(format!("/p/mods/hd/romfs/{rel}"));
            h.host.insert(host.clone(), bytes.clone());
            b.add(&crate::layers::key(rel), Path::new(&host), rel, bytes.len() as u64, 0, false, 0);
        }
        let lines = report(b.table(), &h);
        assert_eq!(lines.len(), 2, "{lines:?}");
        assert!(lines[0].contains("3900000 KiB") && lines[0].contains("nothing to grow"), "{}", lines[0]);
        assert!(lines[1].starts_with("mods: /p/mods/hd: 2 Switch 1 platform files"), "{}", lines[1]);
        assert!(lines[1].contains("(the game reads System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs)"));
        let more = {
            let mut h2 = FakeSizes::default();
            h2.game.insert(HEAPDEF_OUNCE.into(), heapdef(100));
            h2.host.insert(PathBuf::from("/x"), heapdef(200));
            texture_heap(&h2, Some(Path::new("/x"))).unwrap()
        };
        assert!(more.contains("is not grown"), "{more}");
    }
}
