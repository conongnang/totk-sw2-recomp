//! The setup window ([`crate::Ui::setup`]): what it opens with, what it asks of the builder, and how it ends.

use crate::windows::{ModuleItem, PcItem, SetupWindow};
use crate::{PAGE_GUARD, Place, grow};
use slint::winit_030::winit::event::WindowEvent;
use slint::winit_030::{EventResult, WinitWindowAccessor};
use slint::{ComponentHandle, Model};
use std::cell::{Cell, RefCell};
use std::path::{Path, PathBuf};
use std::rc::Rc;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex, mpsc};
use std::time::{Duration, Instant};

/// An upscaler the setup offers.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Module {
    /// Its name.
    pub name: String,
    /// What it is and which cards it runs on.
    pub what: String,
    /// Its download's size, said; or that it is there, and its version.
    pub size: String,
    /// It is built into the game already.
    pub installed: bool,
    /// What ticking it accepts, said in full (empty: nothing).
    pub licence: String,
    /// The licence's page.
    pub url: String,
    /// Whether it is chosen already. Never for one whose licence the player has not accepted.
    pub on: bool,
}

/// What the setup window opens with.
#[derive(Clone, Debug, Default)]
pub struct Setup {
    /// The setup options of a game that is set up (its tools, Save), not the first run.
    pub options: bool,
    /// The game file chosen before.
    pub game: Option<PathBuf>,
    /// Where the game goes, for the player to choose (none: decided already, not shown).
    pub folder: Option<PathBuf>,
    /// The upscalers offered.
    pub modules: Vec<Module>,
    /// "Keep everything in this folder": ticked.
    pub portable: bool,
    /// "Start the game when it's ready": ticked (the first run's).
    pub start: bool,
    /// The shortcuts' ticks: on the desktop, in the Start menu.
    pub shortcuts: (bool, bool),
    /// "Leave part of the PC free while it builds": ticked.
    pub spare: bool,
    /// "Bring a save from another program": ticked (the first run's; the setup options have a button).
    pub bring: bool,
    /// How long a whole build takes here, said; and with a part of the PC left free (empty: not said).
    pub takes: (String, String),
    /// What the portable tick means for this folder, said under it.
    pub portable_what: String,
    /// Where the game is built and the room there, said; whether that is too little.
    pub place: (String, bool),
    /// Why nothing can be built here at all (a folder that can't be written), empty when it can.
    pub blocked: String,
    /// Said at the window's foot as it opens (why it did, when the player did not ask for it).
    pub note: String,
}

/// What the player chose.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Chosen {
    /// The game's .nup (or a dump folder), checked.
    pub game: PathBuf,
    /// Where the game goes, checked ([`Setup::folder`]).
    pub folder: Option<PathBuf>,
    /// Whether each of [`Setup::modules`] is on.
    pub modules: Vec<bool>,
    /// "Keep everything in this folder".
    pub portable: bool,
    /// "Start the game when it's ready" (the first run's; the setup options' buttons say it).
    pub start: bool,
    /// The shortcuts wanted: on the desktop, in the Start menu.
    pub shortcuts: (bool, bool),
    /// "Leave part of the PC free while it builds".
    pub spare: bool,
    /// "Bring a save from another program".
    pub bring: bool,
}

/// How the setup window ended.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum SetupEnd {
    /// Cancelled or closed: the choices as they stood (the paths unchecked), for the next time; nothing done.
    Closed(Chosen),
    /// These choices, then build and play.
    Play(Chosen),
    /// These choices saved, nothing started.
    Save(Chosen),
    /// A tool ended it ([`ToolEnd::Leave`]).
    Left,
}

/// A tool of the setup window.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Tool {
    /// The built game's files checked and put back.
    Repair,
    /// The builder's own files deleted (asked first).
    Clear,
    /// The last build's log shown.
    Log,
    /// The game's folder opened.
    GameFolder,
    /// The saves' folder opened.
    Saves,
    /// The game removed (asked first).
    Remove,
    /// The game moved to a folder the player chooses.
    Move,
    /// A save of another program's brought in.
    Bring,
    /// A mod the player chooses put into the profile.
    AddMod,
    /// The upscalers' files taken from these ZIPs or files.
    Import(Vec<PathBuf>),
}

/// What a tool came to.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum ToolEnd {
    /// Said in the window, which stays.
    Note(String),
    /// The window closes ([`SetupEnd::Left`]).
    Leave,
}

/// What was found of this PC ([`SetupHost::pc`]).
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct PcFound {
    /// What each module is to its card ("Made for your card", or nothing), in [`Setup::modules`]' order.
    pub fits: Vec<String>,
    /// The PC against what the game needs, a sentence each; none: nothing to say.
    pub said: Vec<FolderSaid>,
    /// Why the game can't be built or started here at all (empty: it can).
    pub blocked: String,
}

/// What was found of a folder for the game: what to say, and whether the game can go there.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum FolderSaid {
    /// It can.
    Good(String),
    /// It can, but the player should know this.
    Warn(String),
    /// It can't.
    Bad(String),
}

/// What the game in a folder was set up with ([`SetupHost::held`]), as [`Setup`] has it.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Held {
    /// Its game file, when it is still there.
    pub game: Option<PathBuf>,
    /// The upscalers, in [`Setup::modules`]' order.
    pub modules: Vec<Module>,
    /// "Keep everything in this folder".
    pub portable: bool,
    /// "Start the game when it's ready".
    pub start: bool,
    /// Its shortcuts: on the desktop, in the Start menu.
    pub shortcuts: (bool, bool),
    /// "Leave part of the PC free while it builds".
    pub spare: bool,
}

/// What answers for a chosen game file ([`SetupHost::check`]).
pub type Check = dyn Fn(&Path) -> Result<String, String> + Send + Sync;
/// What judges a folder ([`SetupHost::folder`]).
pub type Judge = dyn Fn(&Path, bool) -> FolderSaid + Send + Sync;
/// What reads the choices of the game in a folder ([`SetupHost::held`]).
pub type Holds = dyn Fn(&Path) -> Option<Held> + Send + Sync;
/// What does a tool's work, given a way to say in the window how far it is ([`SetupHost::tool`]).
pub type Work = dyn Fn(Tool, &dyn Fn(String)) -> ToolEnd + Send + Sync;
/// A tool started, with what is said while it is at work.
type Run = Rc<dyn Fn(Tool, &str)>;

/// What the setup window asks of the builder, each on a thread of its own.
#[derive(Clone)]
pub struct SetupHost {
    /// Whether the file at a path is the game this builder builds: what to say, right or wrong.
    pub check: Arc<Check>,
    /// Whether the game can go in a folder (`portable`: with everything the builder keeps).
    pub folder: Arc<Judge>,
    /// What the game set up in a folder has; none where there is no game. An update of it starts from its own choices.
    pub held: Arc<Holds>,
    /// The folder for the game when the player chose this one in the file chooser (one that holds other things: a new
    /// folder in it).
    pub within: Arc<dyn Fn(&Path) -> PathBuf + Send + Sync>,
    /// This PC looked at.
    pub pc: Arc<dyn Fn() -> PcFound + Send + Sync>,
    /// How much the builder's files take, said (the setup options).
    pub usage: Arc<dyn Fn() -> String + Send + Sync>,
    /// A tool pressed.
    pub tool: Arc<Work>,
}

/// A path as it is typed or pasted: Explorer's "Copy as path" puts it in quotes.
fn typed(path: &str) -> PathBuf {
    PathBuf::from(path.trim().trim_matches('"').trim())
}

/// The folder the player chooses in Windows' own window, for a tool; none when they left it.
pub fn choose_folder(title: &str) -> Option<PathBuf> {
    rfd::FileDialog::new().set_title(title).pick_folder()
}

/// The file the player chooses, of one kind (`what`, its extensions), for a tool; none when they left it.
pub fn choose_file(title: &str, what: &str, extensions: &[&str]) -> Option<PathBuf> {
    rfd::FileDialog::new().set_title(title).add_filter(what, extensions).pick_file()
}

// (what a thread's answer runs once it is back on the UI thread: a closure of that thread's own can't travel)
type Picked = Rc<dyn Fn(bool, Vec<PathBuf>)>;
thread_local! {
    static LEAVE: RefCell<Option<Rc<dyn Fn()>>> = const { RefCell::new(None) };
    static PICKED: RefCell<Option<Picked>> = const { RefCell::new(None) };
}

/// The window opened with `setup`, its end sent on `tx` once (on the UI thread).
pub(crate) fn open(p: &SetupWindow, setup: &Setup, host: &SetupHost, tx: mpsc::Sender<SetupEnd>) {
    let items: Vec<ModuleItem> = setup
        .modules
        .iter()
        .map(|m| ModuleItem {
            name: m.name.as_str().into(),
            what: m.what.as_str().into(),
            size: m.size.as_str().into(),
            installed: m.installed,
            fits: "".into(),
            licence: m.licence.as_str().into(),
            url: m.url.as_str().into(),
            on: m.on,
        })
        .collect();
    let modules = Rc::new(slint::VecModel::from(items));
    p.set_options(setup.options);
    p.set_linux(cfg!(not(windows)));
    p.set_modules(modules.clone().into());
    p.set_place(if setup.blocked.is_empty() { &setup.place.0 } else { &setup.blocked }.as_str().into());
    p.set_place_short(setup.place.1 || !setup.blocked.is_empty());
    p.set_blocked(!setup.blocked.is_empty());
    p.set_portable(setup.portable);
    p.set_portable_what(setup.portable_what.as_str().into());
    p.set_start_after(setup.start);
    p.set_desktop(setup.shortcuts.0);
    p.set_menu(setup.shortcuts.1);
    p.set_spare(setup.spare);
    p.set_bring(setup.bring);
    p.set_takes(setup.takes.0.as_str().into());
    p.set_takes_spare(setup.takes.1.as_str().into());
    p.set_dropping(false);
    p.set_pick_folder(setup.folder.is_some());
    p.set_folder(setup.folder.as_ref().map(|f| f.display().to_string()).unwrap_or_default().into());
    p.set_folder_state(0);
    p.set_usage("".into());
    p.set_note(setup.note.as_str().into());
    p.set_busy(false);
    p.invoke_reset();
    p.set_path(setup.game.as_ref().map(|g| g.display().to_string()).unwrap_or_default().into());
    let check = checked(p, host);
    let c = check.clone();
    p.on_path_edited(move || c());
    asked_of_the_pc(p, host, setup.options);
    let folder = folder_checked(p, host);
    let (f, weak) = (folder.clone(), p.as_weak());
    p.on_folder_edited(move || f());
    p.on_portable_toggled(move || {
        if weak.upgrade().is_some_and(|p| p.get_pick_folder()) {
            folder();
        }
    });

    let m = modules.clone();
    p.on_set_module(move |i, on| {
        if let Some(mut item) = m.row_data(i as usize) {
            item.on = on;
            m.set_row_data(i as usize, item);
        }
    });
    p.on_open_url(|url| {
        std::thread::spawn(move || crash::desk::open(&url));
    });

    let answered = Rc::new(Cell::new(false));
    let weak = p.as_weak();
    let end = Rc::new(move |e: SetupEnd| {
        if !answered.replace(true) {
            let _ = tx.send(e);
            if let Some(p) = weak.upgrade() {
                let _ = p.hide();
            }
        }
    });
    let run = tools(p, host, end.clone());
    files(p, run, check);
    folder_chooser(p, host);

    let shown = Instant::now();
    let (weak, e) = (p.as_weak(), end.clone());
    p.on_done(move |how| {
        let Some(p) = weak.upgrade() else { return };
        if shown.elapsed() < PAGE_GUARD {
            return;
        }
        match how {
            0 => e(SetupEnd::Closed(chosen(&p))),
            _ if !p.invoke_can_go() => {}
            1 => e(SetupEnd::Play(chosen(&p))),
            _ => e(SetupEnd::Save(chosen(&p))),
        }
    });
    let weak = p.as_weak();
    p.window().on_close_requested(move || {
        let Some(p) = weak.upgrade() else { return slint::CloseRequestResponse::HideWindow };
        if p.get_busy() {
            return slint::CloseRequestResponse::KeepWindowShown;
        }
        end(SetupEnd::Closed(chosen(&p)));
        slint::CloseRequestResponse::HideWindow
    });
    p.invoke_path_edited();
    p.invoke_portable_toggled();
    let _ = p.show();
    let high = Rc::new(std::cell::Cell::new(0));
    let (weak, set) = (p.as_weak(), high.clone());
    p.on_wants_more(move || {
        let weak = weak.clone();
        grow(move || weak.upgrade(), SetupWindow::get_wanted, set.clone(), false);
    });
    let weak = p.as_weak();
    grow(move || weak.upgrade(), SetupWindow::get_wanted, high, true);
}

/// The choices as they stand in the window.
fn chosen(p: &SetupWindow) -> Chosen {
    Chosen {
        game: typed(&p.get_path()),
        folder: p.get_pick_folder().then(|| typed(&p.get_folder())),
        modules: p.get_modules().iter().map(|m| m.on).collect(),
        portable: p.get_portable(),
        start: p.get_start_after(),
        shortcuts: (p.get_desktop(), p.get_menu()),
        spare: p.get_spare(),
        bring: p.get_bring(),
    }
}

/// The window's choices made those of the game in the folder chosen.
fn take(p: &SetupWindow, held: Held) {
    if let Some(game) = held.game {
        p.set_path(game.display().to_string().into());
        p.invoke_path_edited();
    }
    p.set_portable(held.portable);
    p.set_start_after(held.start);
    p.set_desktop(held.shortcuts.0);
    p.set_menu(held.shortcuts.1);
    p.set_spare(held.spare);
    let modules = p.get_modules();
    for (i, h) in held.modules.into_iter().enumerate() {
        if let Some(mut m) = modules.row_data(i) {
            (m.size, m.installed, m.on) = (h.size.into(), h.installed, h.on);
            modules.set_row_data(i, m);
        }
    }
}

/// The check of the folder, as [`checked`]'s of the game file. A folder with a game in it brings that game's choices,
/// once each time it is chosen: what the player changes after that stays.
fn folder_checked(p: &SetupWindow, host: &SetupHost) -> Rc<dyn Fn()> {
    let ticket = Arc::new(AtomicU64::new(0));
    let taken: Arc<Mutex<PathBuf>> = Arc::default();
    let (weak, judge, held) = (p.as_weak(), host.folder.clone(), host.held.clone());
    Rc::new(move || {
        let Some(p) = weak.upgrade() else { return };
        let mine = ticket.fetch_add(1, Ordering::SeqCst) + 1;
        let (path, portable) = (typed(&p.get_folder()), p.get_portable());
        if path.as_os_str().is_empty() {
            p.set_folder_state(0);
            return;
        }
        p.set_folder_state(1);
        p.set_folder_said("Checking the folder...".into());
        let (weak, judge, ticket) = (p.as_weak(), judge.clone(), ticket.clone());
        let (held, taken) = (held.clone(), taken.clone());
        std::thread::spawn(move || {
            std::thread::sleep(Duration::from_millis(250));
            if ticket.load(Ordering::SeqCst) != mine {
                return;
            }
            let new = *taken.lock().unwrap() != path;
            let held = if new { held(&path) } else { None };
            let (state, said) = mark(judge(&path, held.as_ref().map_or(portable, |h| h.portable)));
            let _ = weak.upgrade_in_event_loop(move |p| {
                if ticket.load(Ordering::SeqCst) == mine {
                    *taken.lock().unwrap() = path;
                    if let Some(h) = held {
                        take(&p, h);
                    }
                    p.set_folder_said(said.into());
                    p.set_folder_state(state);
                }
            });
        });
    })
}

/// The check of the game file: on a thread, the newest path's answer alone taken; one being typed is checked once it
/// rests.
fn checked(p: &SetupWindow, host: &SetupHost) -> Rc<dyn Fn()> {
    let ticket = Arc::new(AtomicU64::new(0));
    let (weak, check) = (p.as_weak(), host.check.clone());
    Rc::new(move || {
        let Some(p) = weak.upgrade() else { return };
        let mine = ticket.fetch_add(1, Ordering::SeqCst) + 1;
        let path = typed(&p.get_path());
        if path.as_os_str().is_empty() {
            p.set_state(0);
            return;
        }
        p.set_state(1);
        p.set_said("Checking the file...".into());
        let (weak, check, ticket) = (p.as_weak(), check.clone(), ticket.clone());
        std::thread::spawn(move || {
            std::thread::sleep(Duration::from_millis(250));
            if ticket.load(Ordering::SeqCst) != mine {
                return;
            }
            let (state, said) = match check(&path) {
                Ok(t) => (2, t),
                Err(t) => (3, t),
            };
            let _ = weak.upgrade_in_event_loop(move |p| {
                if ticket.load(Ordering::SeqCst) == mine {
                    p.set_said(said.into());
                    p.set_state(state);
                }
            });
        });
    })
}

/// The window's state and words of `said`.
fn mark(said: FolderSaid) -> (i32, String) {
    match said {
        FolderSaid::Good(t) => (2, t),
        FolderSaid::Warn(t) => (4, t),
        FolderSaid::Bad(t) => (3, t),
    }
}

fn model<T: Clone + 'static>(items: Vec<T>) -> slint::ModelRc<T> {
    Rc::new(slint::VecModel::from(items)).into()
}

/// What takes a moment to know, filled in when it is: each upscaler against this PC's card, and how much the builder's
/// files take.
fn asked_of_the_pc(p: &SetupWindow, host: &SetupHost, options: bool) {
    // (the setup options say only what is wrong, once it is known)
    let looking = PcItem { state: 1, text: "Looking at this PC...".into() };
    p.set_pc(model(if options { Vec::new() } else { vec![looking] }));
    let (weak, pc) = (p.as_weak(), host.pc.clone());
    std::thread::spawn(move || {
        let found = pc();
        let _ = weak.upgrade_in_event_loop(move |p| {
            let of = |said| {
                let (state, text) = mark(said);
                PcItem { state, text: text.into() }
            };
            p.set_pc(model(found.said.into_iter().map(of).collect()));
            if !found.blocked.is_empty() && !p.get_blocked() {
                p.set_place(found.blocked.into());
                p.set_place_short(true);
                p.set_blocked(true);
            }
            let modules = p.get_modules();
            for (i, text) in found.fits.into_iter().enumerate() {
                if let Some(mut m) = modules.row_data(i) {
                    m.fits = text.into();
                    modules.set_row_data(i, m);
                }
            }
        });
    });
    if options {
        let (weak, usage) = (p.as_weak(), host.usage.clone());
        std::thread::spawn(move || {
            let said = usage();
            let _ = weak.upgrade_in_event_loop(move |p| p.set_usage(said.into()));
        });
    }
}

/// The tools: each at work on a thread, the window waiting for it, what it says at the window's foot.
fn tools(p: &SetupWindow, host: &SetupHost, end: Rc<dyn Fn(SetupEnd)>) -> Run {
    LEAVE.with(|l| *l.borrow_mut() = Some(Rc::new(move || end(SetupEnd::Left))));
    let (weak, tool) = (p.as_weak(), host.tool.clone());
    let run: Run = Rc::new(move |t: Tool, saying: &str| {
        let Some(p) = weak.upgrade() else { return };
        p.set_busy(true);
        p.set_note(saying.into());
        let (weak, tool) = (weak.clone(), tool.clone());
        std::thread::spawn(move || {
            let at_work = weak.clone();
            let done = tool(t, &move |text| {
                let _ = at_work.upgrade_in_event_loop(move |p| p.set_note(text.into()));
            });
            let _ = weak.upgrade_in_event_loop(move |p| {
                p.set_busy(false);
                match done {
                    ToolEnd::Note(text) => p.set_note(text.into()),
                    ToolEnd::Leave => {
                        if let Some(f) = LEAVE.with(|l| l.borrow().clone()) {
                            f();
                        }
                    }
                }
            });
        });
    });
    let r = run.clone();
    p.on_tool(move |name| match name.as_str() {
        "repair" => r(Tool::Repair, "Checking the game's files..."),
        "clear" => r(Tool::Clear, "Measuring the builder's files..."),
        "game" => r(Tool::GameFolder, ""),
        "saves" => r(Tool::Saves, ""),
        "bring" => r(Tool::Bring, "Looking for saves..."),
        "add-mod" => r(Tool::AddMod, "Adding the mod..."),
        "move" => r(Tool::Move, ""),
        "remove" => r(Tool::Remove, "Listing the game's files..."),
        _ => r(Tool::Log, ""),
    });
    run
}

/// The system's file chooser, off this thread, one at a time (the window waits for it): the game file, or an
/// upscaler's files.
fn files(p: &SetupWindow, run: Run, check: Rc<dyn Fn()>) {
    let weak = p.as_weak();
    let took: Picked = Rc::new(move |import, files| {
        let Some(p) = weak.upgrade() else { return };
        if import {
            run(Tool::Import(files), "Checking the files...");
        } else if let Some(f) = files.first() {
            p.set_path(f.display().to_string().into());
            check();
        }
    });
    PICKED.with(|l| *l.borrow_mut() = Some(took.clone()));
    drops(p, took);
    let weak = p.as_weak();
    p.on_browse(move |import| {
        if let Some(p) = weak.upgrade() {
            p.set_busy(true);
        }
        let weak = weak.clone();
        std::thread::spawn(move || {
            let d = rfd::FileDialog::new();
            let files = if import {
                d.set_title("Choose the vendor's ZIP, or the files themselves")
                    .add_filter("ZIP or DLL", &["zip", "dll"])
                    .add_filter("All files", &["*"])
                    .pick_files()
            } else {
                d.set_title("Choose your copy of the game (.nup)")
                    .add_filter("Game file (.nup)", &["nup"])
                    .add_filter("All files", &["*"])
                    .pick_file()
                    .map(|f| vec![f])
            };
            let _ = weak.upgrade_in_event_loop(move |p| {
                p.set_busy(false);
                if let (Some(files), Some(f)) = (files, PICKED.with(|l| l.borrow().clone())) {
                    f(import, files);
                }
            });
        });
    });
}

/// What files dropped together are: an upscaler's (its ZIP, its DLLs) when all of them are, else the game, the first.
fn dropped(files: &[PathBuf]) -> bool {
    let vendors = |f: &PathBuf| f.extension().is_some_and(|e| ["zip", "dll"].iter().any(|v| e.eq_ignore_ascii_case(v)));
    files.iter().all(vendors)
}

/// Files dropped on the window, taken as the choosers' are. Windows gives each file of a drop as an event of its own,
/// one right after the other: taken together a moment later.
fn drops(p: &SetupWindow, took: Picked) {
    let files = Rc::new(RefCell::new(Vec::<PathBuf>::new()));
    let (weak, place) = (p.as_weak(), Place::default());
    p.window().on_winit_window_event(move |win, event| {
        let Some(p) = weak.upgrade() else { return EventResult::Propagate };
        match event {
            WindowEvent::Moved(to) if place.left(win, (to.x, to.y)) => p.invoke_again(),
            WindowEvent::HoveredFile(_) => p.set_dropping(true),
            WindowEvent::HoveredFileCancelled => p.set_dropping(false),
            WindowEvent::DroppedFile(f) => {
                p.set_dropping(false);
                files.borrow_mut().push(f.clone());
                let (files, took) = (files.clone(), took.clone());
                slint::Timer::single_shot(Duration::from_millis(100), move || {
                    let files = files.take();
                    if !files.is_empty() && p.invoke_open_to_files() {
                        took(dropped(&files), files);
                    }
                });
            }
            _ => {}
        }
        EventResult::Propagate
    });
}

/// The folder chooser, off this thread, one at a time.
fn folder_chooser(p: &SetupWindow, host: &SetupHost) {
    let (weak, within) = (p.as_weak(), host.within.clone());
    p.on_browse_folder(move || {
        if let Some(p) = weak.upgrade() {
            p.set_busy(true);
        }
        let (weak, within) = (weak.clone(), within.clone());
        std::thread::spawn(move || {
            let to = rfd::FileDialog::new().set_title("Choose where the game goes").pick_folder().map(|f| within(&f));
            let _ = weak.upgrade_in_event_loop(move |p| {
                p.set_busy(false);
                if let Some(f) = to {
                    p.set_folder(f.display().to_string().into());
                    p.invoke_folder_edited();
                }
            });
        });
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_drop_is_the_game_or_an_upscaler_s_files() {
        let of = |names: &[&str]| dropped(&names.iter().map(PathBuf::from).collect::<Vec<_>>());
        assert!(of(&["D:\\a.ZIP"]) && of(&["a.dll", "b.dll"]));
        assert!(!of(&["D:\\game.nup"]) && !of(&["a.dll", "game.nup"]) && !of(&["D:\\dump folder"]));
    }

    #[test]
    fn a_path_pasted_from_explorer_loses_its_quotes() {
        assert_eq!(typed(" \"D:\\Games\\a b.nup\" "), PathBuf::from("D:\\Games\\a b.nup"));
    }
}
