//! Every window and state with made-up content, each drawn to a PNG and never opened (no game, no build, no desktop):
//! `cargo run -p ui --example shots -- <folder>`. A picture's name says the window, its state, and the screen it is
//! drawn for (its height in pixels, and Windows' scale): a window is no larger there than lib.rs's `fit` makes it.

use slint::platform::software_renderer::{RepaintBufferType, SoftwareRenderer};
use slint::platform::{Platform, Renderer, WindowAdapter, WindowEvent, WindowProperties};
use slint::{ComponentHandle, LogicalSize, PhysicalSize, Rgb8Pixel, WindowSize};
use std::cell::{Cell, RefCell};
use std::path::Path;
use std::rc::Rc;

#[allow(missing_docs, clippy::all)]
mod windows {
    slint::include_modules!();
}
use windows::{ModuleItem, PageWindow, PcItem, ProgressWindow, RowItem, SetupWindow};

/// A window with no screen: its size, and the size it asks for.
struct Paper {
    window: slint::Window,
    renderer: SoftwareRenderer,
    size: Cell<PhysicalSize>,
    wants: Cell<LogicalSize>,
}

impl WindowAdapter for Paper {
    fn window(&self) -> &slint::Window {
        &self.window
    }
    fn size(&self) -> PhysicalSize {
        self.size.get()
    }
    fn set_size(&self, size: WindowSize) {
        let scale = self.window.scale_factor();
        self.size.set(size.to_physical(scale));
        self.window.dispatch_event(WindowEvent::Resized { size: size.to_logical(scale) });
    }
    fn renderer(&self) -> &dyn Renderer {
        &self.renderer
    }
    fn update_window_properties(&self, p: WindowProperties<'_>) {
        self.wants.set(p.layout_constraints().preferred);
    }
}

thread_local! {
    static LAST: RefCell<Option<Rc<Paper>>> = const { RefCell::new(None) };
}

struct NoScreen;

impl Platform for NoScreen {
    fn create_window_adapter(&self) -> Result<Rc<dyn WindowAdapter>, slint::PlatformError> {
        let p = Rc::new_cyclic(|me: &std::rc::Weak<Paper>| Paper {
            window: slint::Window::new(me.clone()),
            renderer: SoftwareRenderer::new_with_repaint_buffer_type(RepaintBufferType::NewBuffer),
            size: Cell::new(PhysicalSize::new(800, 600)),
            wants: Cell::new(LogicalSize::new(800.0, 600.0)),
        });
        LAST.with(|l| *l.borrow_mut() = Some(p.clone()));
        Ok(p)
    }
}

/// The screens each window is drawn for: (width, height, scale).
const SCREENS: [(u32, u32, f32); 5] =
    [(1920, 1080, 1.0), (1366, 768, 1.0), (1920, 1080, 1.5), (1920, 1080, 2.0), (3840, 2160, 2.0)];

/// The window `make` makes, drawn for each screen into `dir`; `after` runs once it has its size.
fn shot<W: ComponentHandle>(dir: &Path, name: &str, make: impl Fn() -> W, after: impl Fn(&W, f32)) {
    for (sw, sh, scale) in SCREENS {
        let w = make();
        let paper = LAST.with(|l| l.borrow().clone()).expect("a window was made");
        paper.window.dispatch_event(WindowEvent::ScaleFactorChanged { scale_factor: scale });
        w.show().expect("shown");
        // (the size it asks for, then the screen's room: lib.rs's fit, with a 48 px taskbar and a 40 px title bar. Asked
        // twice, as text that wraps asks for its height once it has its width)
        for _ in 0..3 {
            after(&w, (sh as f32 / scale) - 88.0);
            slint::platform::update_timers_and_animations();
            let want = paper.wants.get();
            let (ww, wh) = (want.width.min(sw as f32 / scale), want.height.min(sh as f32 / scale - 88.0));
            paper.set_size(WindowSize::Logical(LogicalSize::new(ww, wh)));
        }
        let size = paper.size.get();
        let mut pixels = vec![Rgb8Pixel::default(); (size.width * size.height) as usize];
        paper.renderer.render(&mut pixels, size.width as usize);
        let at = dir.join(format!("{name}-{sh}p-{}.png", (scale * 100.0) as u32));
        let file = std::io::BufWriter::new(std::fs::File::create(&at).expect("the picture's file"));
        let mut png = png::Encoder::new(file, size.width, size.height);
        png.set_color(png::ColorType::Rgb);
        png.set_depth(png::BitDepth::Eight);
        let bytes: Vec<u8> = pixels.iter().flat_map(|p| [p.r, p.g, p.b]).collect();
        png.write_header().and_then(|mut w| w.write_image_data(&bytes)).expect("the picture");
        println!("{} {}x{}", at.display(), size.width, size.height);
        let _ = w.hide();
    }
}

fn modules(on: usize, card: usize, built: bool) -> slint::ModelRc<ModuleItem> {
    let all = [
        (
            "NVIDIA DLSS",
            "For GeForce RTX cards. Also DLAA and DLSS's sharper anti-aliasing at full resolution.",
            "71 MB",
        ),
        ("AMD FSR 4", "Best on Radeon RX 9000; lighter models run on older Radeon cards.", "36 MB"),
        ("Intel XeSS", "Best on Intel Arc; runs on other recent cards too.", "78 MB"),
    ];
    let items: Vec<ModuleItem> = all
        .iter()
        .enumerate()
        .map(|(i, (name, what, size))| ModuleItem {
            name: (*name).into(),
            what: (*what).into(),
            size: if built && i == on { "Installed (2.4.0)".into() } else { format!("{size} download").into() },
            installed: built && i == on,
            fits: if i == card { "Made for your card".into() } else { "".into() },
            licence: format!(
                "{name} needs the vendor's own files, under the vendor's licence: https://example.com/a/long/path/to/the/\
                 licence/at/its/pinned/commit/LICENSE.txt. The files are the vendor's, not TotK NS2E's; they stay on this \
                 PC, in the builder's cache and the game folder. Never share a game folder built with them."
            )
            .into(),
            url: "https://example.com".into(),
            on: i == on,
        })
        .collect();
    Rc::new(slint::VecModel::from(items)).into()
}

fn setup(options: bool, path: &str, state: i32, said: &str) -> SetupWindow {
    let w = SetupWindow::new().expect("a window");
    w.set_options(options);
    w.set_modules(modules(if options { 1 } else { 9 }, 1, options));
    w.set_path(path.into());
    w.set_state(state);
    w.set_said(said.into());
    w.set_portable_what(
        "The builder's files and the shader cache stay here, not in your user folder, so you can move the folder or put \
         it on another drive."
            .into(),
    );
    w.set_pick_folder(!options);
    w.set_folder("C:\\Users\\Sam\\Games\\TotK NS2E".into());
    w.set_folder_state(2);
    w.set_folder_said(
        "212 GB free on D:, and 48 GB on C: for the builder's files. About 30 GB is needed in all.".into(),
    );
    if !options {
        w.set_pc(pc(&[(2, "This PC has what the game needs: AMD Radeon RX 9070 XT with 16 GB, 32 GB of memory.")]));
        w.set_takes("The build takes about 5 to 15 minutes on this PC.".into());
    }
    if options {
        w.set_place("In D:\\Games\\TotK NS2E. 212 GB free there and 48 GB on C:; about 30 GB is needed.".into());
        w.set_usage("They take 14.2 GB.".into());
    }
    w
}

fn pc(said: &[(i32, &str)]) -> slint::ModelRc<PcItem> {
    let items: Vec<PcItem> = said.iter().map(|(state, text)| PcItem { state: *state, text: (*text).into() }).collect();
    Rc::new(slint::VecModel::from(items)).into()
}

const GOOD: &str = "This is the right game: version 1.4.3.";
const NUP: &str = "D:\\Dumps\\Tears of the Kingdom Nintendo Switch 2 Edition 1.4.3.nup";

fn setups(dir: &Path) {
    let none = |_: &SetupWindow, _: f32| {};
    shot(dir, "setup-first", || setup(false, "", 0, ""), none);
    shot(dir, "setup-checking", || setup(false, NUP, 1, "Checking the file..."), none);
    shot(
        dir,
        "setup-wrong-file",
        || {
            setup(
                false,
                "D:\\Dumps\\other.nup",
                3,
                "This is build e0f3ccfa. This builder supports the Nintendo Switch 2 Edition, version 1.4.3 (program \
                 0400F2C0115B6001, build 6fc84352), with its upgrade pack.",
            )
        },
        none,
    );
    shot(
        dir,
        "setup-ready",
        || {
            let w = setup(false, NUP, 2, GOOD);
            w.set_modules(modules(1, 1, false));
            w.set_portable(true);
            w
        },
        none,
    );
    for (name, state, said) in [
        (
            "setup-folder-warn",
            4,
            "This folder is synchronised by OneDrive, which would upload the whole game and can hold its files while they are written. Better a folder outside it.",
        ),
        ("setup-folder-bad", 3, "This folder holds other things. Choose an empty folder, or a new one in it."),
    ] {
        shot(
            dir,
            name,
            || {
                let w = setup(false, NUP, 2, GOOD);
                w.set_folder_state(state);
                w.set_folder_said(said.into());
                w
            },
            none,
        );
    }
    shot(
        dir,
        "setup-pc-short",
        || {
            let w = setup(false, NUP, 2, GOOD);
            w.set_pc(pc(&[
                (
                    4,
                    "Radeon RX 5700 XT has no mesh shaders: grass, leaves and many effects will be missing. The game is \
                     made for a GeForce RTX 20, a Radeon RX 6000, an Intel Arc, or a newer card.",
                ),
                (
                    4,
                    "This PC has 8 GB of memory; the game needs 16. It may stop or stutter: close other programs, and \
                     let Windows manage the page file.",
                ),
            ]));
            w.set_spare(true);
            w.set_takes_spare("The build takes about 15 to 45 minutes on this PC.".into());
            w
        },
        none,
    );
    shot(
        dir,
        "setup-pc-old",
        || {
            let why = "This PC's processor can't run the game: it has no AVX2. An Intel Core of the 4th generation (2013) \
                       or an AMD Ryzen, or a newer one, is needed.";
            let w = setup(false, NUP, 2, GOOD);
            w.set_pc(pc(&[(3, why)]));
            w.set_blocked(true);
            w.set_place_short(true);
            w.set_place(why.into());
            w
        },
        none,
    );
    shot(dir, "setup-drop", || setup(false, "", 0, ""), |w, _| w.set_dropping(true));
    shot(dir, "setup-licence", || setup(false, NUP, 2, GOOD), |w, _| w.set_asked(1));
    shot(
        dir,
        "setup-blocked",
        || {
            let w = setup(false, NUP, 2, GOOD);
            w.set_blocked(true);
            w.set_place_short(true);
            w.set_place(
                "Nothing can be written in C:\\Program Files\\TotK NS2E. Move the program to a folder of your own, such \
                 as D:\\Games\\TotK NS2E, and start it there."
                    .into(),
            );
            w
        },
        none,
    );
    shot(
        dir,
        "setup-missing-file",
        || {
            let w = setup(false, NUP, 3, "There is no such file. Browse to your .nup, or paste its path.");
            w.set_note(
                "Your copy of the game is not where it was. Choose it again: nothing is built again for that.".into(),
            );
            w
        },
        none,
    );
    shot(dir, "options", || setup(true, NUP, 2, GOOD), none);
    shot(dir, "options-end", || setup(true, NUP, 2, GOOD), |w, _| w.invoke_to_end());
    shot(
        dir,
        "options-busy",
        || {
            let w = setup(true, NUP, 2, GOOD);
            w.set_busy(true);
            w.set_note("Checking the game's files...".into());
            w
        },
        none,
    );
}

fn progresses(dir: &Path) {
    let made = |step: &str, detail: &str, left: &str, f: f32| {
        let w = ProgressWindow::new().expect("a window");
        w.set_step(step.into());
        w.set_detail(detail.into());
        w.set_left(left.into());
        w.set_fraction(f);
        w
    };
    let none = |_: &ProgressWindow, _: f32| {};
    shot(dir, "progress-start", || made("Unpacking the builder's tools (once for this release)", "", "", 0.0), none);
    let compiling = || made("Compiling the game", "Step 3 of 5", "about 9 min left", 0.564);
    shot(dir, "progress", compiling, none);
    shot(
        dir,
        "progress-download",
        || {
            made(
                "Reading the game files",
                "Step 1 of 5, downloading NVIDIA DLSS: 43 of 71 MB",
                "about 14 min left",
                0.03,
            )
        },
        none,
    );
    shot(dir, "progress-end", || made("Starting the game", "", "", 1.0), none);
    shot(
        dir,
        "progress-details",
        || {
            let w = compiling();
            w.set_details_open(true);
            let lines: Vec<String> = (412..440)
                .map(|i| format!("  lifted_{i:03}.ll                {:7.1} s  Compiled", 20.0 + f64::from(i % 7)))
                .collect();
            let lines: Vec<slint::SharedString> = lines.iter().map(|l| l.as_str().into()).collect();
            w.set_log(Rc::new(slint::VecModel::from(lines)).into());
            w.set_log_at(0.6);
            w.set_log_part(0.05);
            w
        },
        |w, most| w.set_log_rows(ui::LogText::rows_for(most) as i32),
    );
    shot(dir, "progress-cancel", compiling, |w, _| w.set_asking(true));
}

fn pages(dir: &Path) {
    rows(dir);
    let page = |name: &str, heading: &str, text: &str, block: &str, buttons: &[&str]| {
        shot(
            dir,
            name,
            || {
                let w = PageWindow::new().expect("a window");
                w.set_heading(heading.into());
                w.set_text(text.into());
                w.set_block(block.into());
                let b: Vec<slint::SharedString> = buttons.iter().map(|b| (*b).into()).collect();
                w.set_buttons(Rc::new(slint::VecModel::from(b)).into());
                w
            },
            |w, most| w.set_most(most),
        );
    };
    let error = ["Show the log", "Save report", "Open the log folder", "Save diagnostics", "Close"];
    page(
        "error",
        "The game could not be built",
        "There is no room left on drive D:. Free about 12 GB there and start TotK NS2E again: it goes on from where it \
         stopped.",
        "",
        &error,
    );
    let log: Vec<String> = (0..60).map(|i| format!("  lifted_{i:03}.ll      21.4 s  Compiled")).collect();
    page(
        "log",
        "The build's log",
        "Its last lines; Copy takes all of it. Your name and home folder are taken out of what is copied.",
        &log.join("\n"),
        &["Copy", "Open the log folder", "Close"],
    );
    page(
        "left-out",
        "An upscaler was left out",
        "AMD FSR 4 is left out of this build: its files could not be downloaded (curl failed). The game works without it. \
         To try again, open the setup options and choose Save and play.",
        "",
        &["Continue"],
    );
    page(
        "ready",
        "The game is ready",
        "Start it now, or any time later with the program in its folder or a shortcut.",
        "",
        &["Play", "Close"],
    );
    page(
        "clear",
        "Clear the builder's files?",
        "The builder's files take 14.2 GB: compiled code, unpacked tools and prepared shaders. They can all be made again, \
         and the next build then takes as long as the first. The game, your saves, settings, mods and the upscalers' files \
         stay, and so does what was used within the hour.",
        "",
        &["Clear them", "Keep them"],
    );
    let message = crash::facts::message(crash::Verdict::Crash, crash::Stage::Play, crash::Cause::GpuDriver, true);
    page(
        "crash",
        "The game crashed",
        &message,
        "",
        &["Report automatically", "Report manually", "Open the log folder", "Save diagnostics", "Close"],
    );
}

/// The questions with rows to turn on, and the pages around them.
fn rows(dir: &Path) {
    let page = |name: &str, heading: &str, text: &str, block: &str, rows: &[(&str, &str, bool)], buttons: &[&str]| {
        shot(
            dir,
            name,
            || {
                let w = PageWindow::new().expect("a window");
                w.set_heading(heading.into());
                w.set_text(text.into());
                w.set_block(block.into());
                let r = |(text, detail, on): &(&str, &str, bool)| RowItem {
                    text: (*text).into(),
                    detail: detail.split("\nC:").next().unwrap_or_default().into(),
                    place: detail.split_once("\nC:").map(|(_, p)| format!("C:{p}")).unwrap_or_default().into(),
                    on: *on,
                };
                w.set_rows(Rc::new(slint::VecModel::from(rows.iter().map(r).collect::<Vec<_>>())).into());
                let b: Vec<slint::SharedString> = buttons.iter().map(|b| (*b).into()).collect();
                w.set_buttons(Rc::new(slint::VecModel::from(b)).into());
                w
            },
            |w, most| w.set_most(most),
        );
    };
    page(
        "remove",
        "Remove the game?",
        "This removes TotK NS2E from D:\\Games\\TotK NS2E, with its shortcuts.\n\nYour copy of the game (.nup) and every \
         file the setup did not make stay where they are.",
        "The built game       612 MB\nIts logs and caches  1.3 GB\nThe builder's files  14.2 GB\nThe program          \
         182 MB\nIn all               16.3 GB",
        &[(
            "Remove my saves, settings and mods too (48 MB)",
            "Off: they stay in the folder, and a game set up there again goes on with them.",
            false,
        )],
        &["Remove the game", "Keep it"],
    );
    page(
        "remove-saves",
        "Remove your saves too?",
        "Your saves, their backups, your settings and your mods would be gone for good. No copy is kept.",
        "Folder  D:\\Games\\TotK NS2E\\profile\nSaves   Slot 1: 2026-12-04 at 21:07",
        &[],
        &["Remove them for good", "Go back"],
    );
    page(
        "removed",
        "The game is removed",
        "The game is removed: 16.3 GB freed. Your saves, settings and mods are still in its folder. These files were in \
         use and stayed (this program can't remove itself while it runs). Delete them by hand once this window is closed:",
        "D:\\Games\\TotK NS2E\\TotK-NS2E.exe",
        &[],
        &["Open the folder", "Close"],
    );
    page(
        "move",
        "Move the game?",
        "The game is copied with its saves, settings and mods, every copied file is checked, and only then the old one is \
         removed. If anything goes wrong before that, it stays as it is. This can take some minutes.\n\nYour copy of the \
         game (.nup) stays where it is.",
        "From     C:\\Users\\Sam\\Games\\TotK NS2E\nTo       D:\\Games\\TotK NS2E\nTo copy  2.1 GB",
        &[],
        &["Move it", "Leave it"],
    );
    page(
        "save",
        "Bring a save",
        "Choose the save to copy. The one it comes from is not changed.\n\nThe save you have here is replaced by it, and \
         kept as a backup in profile\\save-backups.",
        "",
        &[
            (
                "Eden",
                "Slot 1: 2026-12-04 at 21:07\nSlot 0: 2026-12-04 at 20:55\nSlot 2: 2026-11-30 at 18:12\n\
                 C:\\Users\\Sam\\AppData\\Roaming\\eden\\nand\\user\\save\\0000000000000000\\0123456789ABCDEF0123456789ABCDEF\\\
                 0100F2C0115B6000",
                true,
            ),
            (
                "Ryujinx",
                "Slot 0: 2025-06-01 at 09:30\nC:\\Users\\Sam\\AppData\\Roaming\\Ryujinx\\bis\\user\\save\\0000000000000003\\0",
                false,
            ),
            (
                "Another folder...",
                "TotK Recomp's folder, an emulator's data folder, or a save a console's save manager wrote.",
                false,
            ),
        ],
        &["Continue", "Cancel"],
    );
    page(
        "mod",
        "Add a mod",
        "Mods for this game, and mods for the first Switch's version that only change the game's files (texts, fonts, \
         models, textures), are copied into your profile. Nothing you choose is changed.",
        "",
        &[
            (
                "A .zip or .lsmod file",
                "As it was downloaded. Unpack a .7z or .rar file first and choose its folder.",
                true,
            ),
            (
                "A folder",
                "The mod's own folder, or one with it inside, such as the atmosphere folder a mod for the console comes in.",
                false,
            ),
        ],
        &["Choose...", "Cancel"],
    );
    page(
        "mod-added",
        "The mod is added",
        "Words PL is added and switched on. The next start of the game has it. Its code module (exefs/subsdk9) is left \
         out: on a console it sends the game to the mod's files, which this game does itself. It replaces the game's text \
         in English (UK) and English (US). Its text is shown only while the game plays in one of these: set Game language \
         to that.",
        "",
        &[],
        &["Open the folder", "Close"],
    );
    page(
        "update",
        "The game is already set up",
        "The game is set up in D:\\Games\\TotK NS2E. This program updates it to version 0.6.0. Your saves, settings, mods \
         and choices stay as they are. The build takes about 5 to 15 minutes on this PC.",
        "",
        &[],
        &["Update the game there", "What's new", "Set up in another folder", "Cancel"],
    );
    let news = "0.6.0 fixes what you reported, and brings fixes from two related projects.\n\nFSR: the picture no longer \
                shakes while you stand still, as it did in Hyrule Field and Kakariko.\n\nSave backups: your last three \
                saves are kept as backups (how to put one back). A save that fails half way no longer loses the one before \
                it.\n\n";
    page("news", "What's new in this version", &news.repeat(4), "", &[], &["Back"]);
}

fn main() {
    let dir = std::env::args().nth(1).unwrap_or_else(|| {
        eprintln!("usage: shots <folder for the pictures>");
        std::process::exit(2);
    });
    let dir = Path::new(&dir);
    std::fs::create_dir_all(dir).expect("the pictures' folder");
    slint::platform::set_platform(Box::new(NoScreen)).expect("the platform");
    setups(dir);
    progresses(dir);
    pages(dir);
}
