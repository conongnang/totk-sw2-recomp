//! The builder's windows, under `--output user`: a build's progress, an error, the crash window and its pages, and the
//! setup (the first run's game file and upscalers, and the same changed later). Slint with only its winit back end and its software renderer (no Qt, no GPU:
//! a crash may have been the GPU's), two embedded fonts (Inter, and Noto Sans Black for headings), drawn in the Longshot Launcher's layout with TotK NS2E's teal (ui/windows.slint).
//!
//! The windows live on a thread of their own, which runs Slint's event loop (Slint's winit back end lets it run off the
//! main thread on Linux and Windows); [`Ui`] is a handle any thread calls. Nothing opens until a window is needed:
//!
//! - [`Ui::progress`] shows the progress window only once a build has gone on for [`PROGRESS_AFTER`] (a quick update
//!   flashes nothing); [`Ui::done`] closes it, as soon as the game is started.
//! - [`Ui::page`], [`Ui::error`], [`Ui::crash_window`], [`Ui::setup`] wait for the player.
//! - A window that can't open (no display; winit fails) is [`NoWindow`]: the caller says it in text instead (and keeps
//!   a crash record for the next start).
//!
//! Keys held or mashed as a page appears press nothing: a key's repeat, and any key or click in a page's first
//! [`PAGE_GUARD`], are ignored.

use crash::flow::{Choice, Desk, Page, Pages};
use std::sync::mpsc;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

mod log;
mod setup;
mod taskbar;
pub use log::{Details, LogText};
pub use setup::{
    Chosen, FolderSaid, Held, Module, PcFound, Setup, SetupEnd, SetupHost, Tool, ToolEnd, choose_file, choose_folder,
};

/// The windows ui/windows.slint makes (compiled by build.rs).
#[allow(missing_docs, clippy::all)]
mod windows {
    slint::include_modules!();
}
use slint::ComponentHandle;
use slint::Model;
use slint::winit_030::winit::event::WindowEvent;
use slint::winit_030::{EventResult, WinitWindowAccessor};
use windows::{PageWindow, ProgressWindow, RowItem, SetupWindow};

/// How long a build goes on before its progress window shows.
pub const PROGRESS_AFTER: Duration = Duration::from_millis(500);
/// A page's first moments, in which no key or click counts.
pub const PAGE_GUARD: Duration = Duration::from_millis(400);

/// A question for the player ([`Ui::confirm`]): what is asked, the facts the answer should rest on, and the two answers.
#[derive(Clone, Copy, Debug)]
pub struct Confirm<'a> {
    /// The window's title.
    pub title: &'a str,
    /// The question, a paragraph each.
    pub lines: &'a [&'a str],
    /// What the player decides by, name and value: the mod, its source, its code's hash, the permissions asked.
    pub facts: &'a [(&'a str, &'a str)],
    /// The button that says yes.
    pub accept: &'a str,
    /// The button that says no.
    pub decline: &'a str,
}

/// A row of a question the player can turn on ([`Ui::confirm_rows`]).
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Row {
    /// What it is.
    pub text: String,
    /// More about it, under it (empty: none).
    pub detail: String,
    /// Where it is: a path, in a line of its own, cut when it is too long (empty: none).
    pub place: String,
    /// Whether it is on as the window opens.
    pub on: bool,
}

impl Confirm<'_> {
    /// The facts as the window shows them, one a line, their values aligned.
    pub fn block(&self) -> String {
        let width = self.facts.iter().map(|(k, _)| k.chars().count()).max().unwrap_or(0);
        self.facts
            .iter()
            .map(|(k, v)| format!("{k}{}  {v}", " ".repeat(width - k.chars().count())))
            .collect::<Vec<_>>()
            .join("\n")
    }
}

/// The time left, for the player; empty while there is no estimate.
pub fn left_text(seconds: Option<u64>) -> String {
    match seconds {
        None => String::new(),
        Some(s) if s < 60 => "less than a minute left".into(),
        Some(s) if s < 90 * 60 => format!("about {} min left", s.div_ceil(60)),
        Some(s) => format!("about {} h {} min left", s / 3600, s % 3600 / 60),
    }
}

/// No window could open (no display, or the windowing system refused): say it in text instead.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct NoWindow(pub String);

impl std::fmt::Display for NoWindow {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "no window could open: {}", self.0)
    }
}

impl std::error::Error for NoWindow {}

/// The windows, on the UI thread.
struct Windows {
    progress: ProgressWindow,
    page: PageWindow,
    setup: SetupWindow,
}

thread_local! {
    static WINDOWS: std::cell::RefCell<Option<Windows>> = const { std::cell::RefCell::new(None) };
}

fn with<R>(f: impl FnOnce(&Windows) -> R) -> Option<R> {
    WINDOWS.with(|w| w.borrow().as_ref().map(f))
}

/// What Cancel in the progress window does.
type Cancel = Arc<dyn Fn() + Send + Sync>;

#[derive(Default)]
struct State {
    /// The UI thread: started, or why it could not be.
    started: Option<Result<(), NoWindow>>,
    /// The build's first step (the progress window's clock).
    first_step: Option<Instant>,
    /// The build is done: the progress window closed, not shown again.
    done: bool,
    /// The build ended while its window was behind others: the next page's taskbar button flashes.
    away: bool,
    /// The last line said in text (when there is no window).
    said: Option<(String, u32)>,
}

/// The builder's windows: a handle, cheap to clone, any thread's.
#[derive(Clone)]
pub struct Ui {
    state: Arc<Mutex<State>>,
    cancel: Arc<Mutex<Cancel>>,
    log: Arc<Mutex<LogText>>,
    details: Arc<Mutex<Details>>,
}

impl Default for Ui {
    fn default() -> Ui {
        Ui::new()
    }
}

/// Cancel's default, as Ctrl-C stops a build: the builder ends at once (its children with it: build_core's child.rs),
/// exit status 130.
fn cancel_as_ctrl_c() {
    std::process::exit(130);
}

impl Ui {
    /// The windows, none open yet.
    pub fn new() -> Ui {
        Ui {
            state: Arc::default(),
            cancel: Arc::new(Mutex::new(Arc::new(cancel_as_ctrl_c))),
            log: Arc::default(),
            details: Arc::default(),
        }
    }

    /// The windows, the UI thread started now: Err when no window can open.
    pub fn open() -> Result<Ui, NoWindow> {
        let ui = Ui::new();
        ui.start()?;
        Ok(ui)
    }

    /// What Cancel in the progress window (or closing it) does, instead of ending the builder at once.
    pub fn on_cancel(&self, f: impl Fn() + Send + Sync + 'static) {
        *self.cancel.lock().unwrap_or_else(|e| e.into_inner()) = Arc::new(f);
    }

    fn start(&self) -> Result<(), NoWindow> {
        let mut st = self.state.lock().unwrap_or_else(|e| e.into_inner());
        if let Some(r) = &st.started {
            return r.clone();
        }
        let (tx, rx) = mpsc::channel();
        let me = self.clone();
        // (Linux: what winit would panic without, before it asks for it)
        let r = build_core::x11_libs::ready().map_err(NoWindow).and_then(|()| {
            match std::thread::Builder::new().name("ui".into()).spawn(move || ui_thread(tx, &me)) {
                Ok(_) => rx.recv().unwrap_or_else(|_| Err(NoWindow("the window thread stopped".into()))),
                Err(e) => Err(NoWindow(e.to_string())),
            }
        });
        st.started = Some(r.clone());
        r
    }

    /// Whether windows can open (the UI thread started, or starts now).
    pub fn available(&self) -> bool {
        self.start().is_ok()
    }

    /// The build's step and how far the whole build is (0 to 1): [`Ui::progress`] with nothing more to say.
    pub fn step(&self, text: &str, fraction: f64) {
        self.progress(text, "", None, fraction);
    }

    /// The build's step, a line about it (`detail`), the seconds left when there is an estimate, and how far the whole
    /// build is (0 to 1). The progress window shows once the build has gone on for [`PROGRESS_AFTER`] since its first
    /// step; with no window, a line on stderr each time the step or the whole percent changes.
    pub fn progress(&self, text: &str, detail: &str, left: Option<u64>, fraction: f64) {
        let first = {
            let mut st = self.state.lock().unwrap_or_else(|e| e.into_inner());
            if st.done {
                return;
            }
            let first = st.first_step.is_none();
            st.first_step.get_or_insert_with(Instant::now);
            first
        };
        if self.start().is_err() {
            self.say(text, fraction);
            return;
        }
        let (text, detail, left) = (text.to_string(), detail.to_string(), left_text(left));
        let fraction = fraction.clamp(0.0, 1.0) as f32;
        let me = self.clone();
        let _ = slint::invoke_from_event_loop(move || {
            with(|w| {
                w.progress.invoke_say(text.into(), detail.into(), left.into(), fraction);
                taskbar::show(w.progress.window(), taskbar::Progress::At(fraction));
            });
            if first {
                slint::Timer::single_shot(PROGRESS_AFTER, move || {
                    if !me.state.lock().unwrap_or_else(|e| e.into_inner()).done {
                        with(|w| {
                            log::attach(&w.progress, &me.log, &me.details);
                            let _ = w.progress.show();
                            let (weak, log) = (w.progress.as_weak(), me.log.clone());
                            fit(move || {
                                let p = weak.upgrade()?;
                                if let Some((_, _, _, h)) = build_core::work_area() {
                                    let rows = LogText::rows_for(h as f32 / p.window().scale_factor() - TITLE_BAR);
                                    log.lock().unwrap_or_else(|e| e.into_inner()).set_rows(rows);
                                    p.set_log_rows(rows as i32);
                                }
                                taskbar::show(p.window(), taskbar::Progress::At(p.get_fraction()));
                                Some(p)
                            });
                        });
                    }
                });
            }
        });
    }

    /// A line of the build's log, for the progress window's Details: kept (the last [`LogText::MOST`]), drawn only
    /// while they are open.
    pub fn log_line(&self, line: String) {
        self.log.lock().unwrap_or_else(|e| e.into_inner()).push(line);
    }

    /// How the progress window's Details open, who keeps the choice, and the logs' folder ([`Details`]).
    pub fn details(&self, d: Details) {
        *self.details.lock().unwrap_or_else(|e| e.into_inner()) = d;
    }

    fn say(&self, text: &str, fraction: f64) {
        let pct = (fraction.clamp(0.0, 1.0) * 100.0).floor() as u32;
        let mut st = self.state.lock().unwrap_or_else(|e| e.into_inner());
        let now = (text.to_string(), pct);
        if st.said.as_ref() != Some(&now) {
            eprintln!("totk-ns2e: {text} ({pct} %)");
            st.said = Some(now);
        }
    }

    /// A build begins: its progress window shows again, after one that closed for a build before it.
    pub fn again(&self) {
        let mut st = self.state.lock().unwrap_or_else(|e| e.into_inner());
        (st.done, st.first_step) = (false, None);
    }

    /// The build is done (or the game starts): the progress window closes, and does not show again; with Windows' done
    /// sound when it was behind other windows.
    pub fn done(&self) {
        let started = {
            let mut st = self.state.lock().unwrap_or_else(|e| e.into_inner());
            st.done = true;
            matches!(st.started, Some(Ok(())))
        };
        if started {
            let me = self.clone();
            let _ = slint::invoke_from_event_loop(move || {
                with(|w| {
                    if taskbar::behind(w.progress.window()) {
                        build_core::shell::chime();
                        me.state.lock().unwrap_or_else(|e| e.into_inner()).away = true;
                    }
                    w.progress.hide().ok()
                });
            });
        }
    }

    /// A page, until a button is pressed (its index) or the window is closed (None). The progress window hides while
    /// it shows.
    pub fn page(&self, page: &Page) -> Result<Option<usize>, NoWindow> {
        let last = page.buttons.len().saturating_sub(1);
        self.page_with_keys(page, 0, last, &Rows::default())
    }

    /// [`Ui::page`] with the buttons Enter and Escape press (their indexes) while no button has the focus; a click, or
    /// Tab to a button and Enter, being the other ways to one.
    fn page_with_keys(&self, page: &Page, enter: usize, escape: usize, rows: &Rows) -> Result<Option<usize>, NoWindow> {
        self.start()?;
        let heading = {
            let t = ["TotK NS2E: ", "Longshot: "].iter().find_map(|p| page.title.strip_prefix(p)).unwrap_or(page.title);
            let mut c = t.chars();
            c.next().map(|f| f.to_uppercase().chain(c).collect::<String>()).unwrap_or_default()
        };
        let (title, text) = (page.title.to_string(), page.text.to_string());
        let block = page.block.unwrap_or("").to_string();
        let buttons: Vec<slint::SharedString> = page.buttons.iter().map(|b| (*b).into()).collect();
        let n = buttons.len();
        let (tx, rx) = mpsc::channel::<Option<usize>>();
        let me = self.clone();
        let rows = rows.clone();
        let r = slint::invoke_from_event_loop(move || {
            with(|w| {
                // (a page over a build that has not ended is why it stopped)
                let stopped = w.progress.window().is_visible();
                let behind = taskbar::behind(w.progress.window());
                let away = {
                    let mut st = me.state.lock().unwrap_or_else(|e| e.into_inner());
                    std::mem::take(&mut st.away) || behind
                };
                if behind {
                    build_core::shell::chime();
                }
                let _ = w.progress.hide();
                let p = &w.page;
                p.set_window_title(title.into());
                p.set_heading(heading.into());
                p.set_text(text.into());
                p.set_block(block.into());
                p.set_buttons(std::rc::Rc::new(slint::VecModel::from(buttons)).into());
                rows.show(p);
                let shown = Instant::now();
                let ready = move || shown.elapsed() >= PAGE_GUARD;
                let (t1, t2, t3) = (tx.clone(), tx.clone(), tx);
                let answered = std::rc::Rc::new(std::cell::Cell::new(false));
                let (a1, a2, a3) = (answered.clone(), answered.clone(), answered);
                let weak = p.as_weak();
                let finish = move |weak: &slint::Weak<PageWindow>,
                                   tx: &mpsc::Sender<Option<usize>>,
                                   a: &std::cell::Cell<bool>,
                                   hit| {
                    if !a.replace(true) {
                        let _ = tx.send(hit);
                        if let Some(p) = weak.upgrade() {
                            let _ = p.hide();
                        }
                    }
                };
                let (w1, w2) = (weak.clone(), weak);
                p.on_pressed(move |i| {
                    if ready() {
                        finish(&w1, &t1, &a1, Some(i as usize));
                    }
                });
                p.on_key(move |k, repeat| {
                    if !repeat && ready() && n > 0 {
                        finish(&w2, &t2, &a2, Some(if k == 0 { enter } else { escape }));
                    }
                });
                p.window().on_close_requested(move || {
                    if !a3.replace(true) {
                        let _ = t3.send(None);
                    }
                    slint::CloseRequestResponse::HideWindow
                });
                let _ = p.show();
                p.invoke_start();
                let weak = p.as_weak();
                fit(move || {
                    let p = weak.upgrade()?;
                    if let Some((_, _, _, h)) = build_core::work_area() {
                        p.set_most(h as f32 / p.window().scale_factor() - TITLE_BAR);
                    }
                    let now = if stopped { taskbar::Progress::Stopped } else { taskbar::Progress::None };
                    taskbar::show(p.window(), now);
                    if away {
                        taskbar::flash(p.window());
                    }
                    Some(p)
                });
            });
        });
        r.map_err(|e| NoWindow(e.to_string()))?;
        let hit = rx.recv().map_err(|_| NoWindow("the window thread stopped".into()))?;
        Ok(hit)
    }

    /// A question the player answers in a window of the builder's own: true only when the player pressed the accept
    /// button (a click, or Tab to it and then Enter: Enter alone, Escape, closing the window and a key in the first
    /// [`PAGE_GUARD`] all decline). The one
    /// way anything the game asks for, such as trusting a mod's code or granting a permission, is granted: the game only
    /// asks, it never answers.
    pub fn confirm(&self, c: &Confirm) -> Result<bool, NoWindow> {
        self.confirm_rows(c, &[], false).map(|r| r.is_some())
    }

    /// [`Ui::confirm`] with rows the player can turn on: which were as they accepted, or none when they declined.
    /// `one`: the rows are choices, one of them on.
    pub fn confirm_rows(&self, c: &Confirm, rows: &[Row], one: bool) -> Result<Option<Vec<bool>>, NoWindow> {
        let on = Arc::new(Mutex::new(rows.iter().map(|r| r.on).collect::<Vec<_>>()));
        let shown = Rows { rows: rows.to_vec(), one, on: on.clone() };
        let text = c.lines.join("\n\n");
        let block = c.block();
        let hit = self.page_with_keys(
            &Page {
                title: c.title,
                text: &text,
                block: (!block.is_empty()).then_some(block.as_str()),
                buttons: &[c.accept, c.decline],
            },
            1,
            1,
            &shown,
        )?;
        Ok((hit == Some(0)).then(|| on.lock().unwrap_or_else(|e| e.into_inner()).clone()))
    }

    /// An error, until the player closes it (Close).
    pub fn error(&self, text: &str) -> Result<(), NoWindow> {
        self.page(&Page { title: "TotK NS2E: the game could not be built", text, block: None, buttons: &["Close"] })
            .map(|_| ())
    }

    /// The crash window and its pages ([`crash::flow::show`], with the desktop's clipboard, browser and curl): how it
    /// ended.
    pub fn crash_window(&self, shown: &crash::Shown) -> Result<Choice, NoWindow> {
        self.start()?;
        let mut pages = UiPages { ui: self, failed: None };
        let choice = crash::flow::show(shown, &mut pages, &mut Desk::system());
        match pages.failed {
            Some(e) => Err(e),
            None => Ok(choice),
        }
    }

    /// The setup window, until the player starts the build, saves, closes it, or a tool ends it. The game file is
    /// checked as soon as one is there (`host.check`), and only one that is right lets the player go on; an upscaler is
    /// on only after its licence's page of the window was answered with "I accept", or when [`Setup`] says it is on.
    pub fn setup(&self, setup: &Setup, host: &SetupHost) -> Result<SetupEnd, NoWindow> {
        self.start()?;
        let (setup, host) = (setup.clone(), host.clone());
        let (tx, rx) = mpsc::channel::<SetupEnd>();
        let r = slint::invoke_from_event_loop(move || {
            with(|w| {
                let _ = w.progress.hide();
                setup::open(&w.setup, &setup, &host, tx);
            });
        });
        r.map_err(|e| NoWindow(e.to_string()))?;
        rx.recv().map_err(|_| NoWindow("the window thread stopped".into()))
    }
}

/// A page's rows, and which are on now.
#[derive(Clone, Debug, Default)]
struct Rows {
    rows: Vec<Row>,
    one: bool,
    on: Arc<Mutex<Vec<bool>>>,
}

impl Rows {
    /// Which are on once row `i` is pressed: it turned over, or (`one`) it alone.
    fn pressed(on: &[bool], i: usize, one: bool) -> Vec<bool> {
        on.iter().enumerate().map(|(n, was)| if one { n == i } else { *was != (n == i) }).collect()
    }

    /// Put in the page's window (on its thread).
    fn show(&self, p: &PageWindow) {
        let item = |r: &Row| RowItem {
            text: r.text.as_str().into(),
            detail: r.detail.as_str().into(),
            place: r.place.as_str().into(),
            on: r.on,
        };
        let model = std::rc::Rc::new(slint::VecModel::from(self.rows.iter().map(item).collect::<Vec<_>>()));
        p.set_rows(model.clone().into());
        let (on, one) = (self.on.clone(), self.one);
        p.on_row_pressed(move |i| {
            let mut on = on.lock().unwrap_or_else(|e| e.into_inner());
            *on = Rows::pressed(&on, i as usize, one);
            for (n, now) in on.iter().enumerate() {
                if let Some(r) = model.row_data(n).filter(|r| r.on != *now) {
                    model.set_row_data(n, RowItem { on: *now, ..r });
                }
            }
        });
    }
}

/// A title bar's height, about: what the screen's height does not leave a window.
const TITLE_BAR: f32 = 40.0;

/// A window just shown, once it is there (its screen's scale known only then): no larger than the screen's free area,
/// and in its middle, so a small screen or a large scale leaves no button outside it.
fn fit<W: ComponentHandle + 'static>(window: impl FnOnce() -> Option<W> + 'static) {
    slint::Timer::single_shot(Duration::from_millis(30), move || {
        let (Some(w), Some((x, y, width, height))) = (window(), build_core::work_area()) else { return };
        let (win, bar) = (w.window(), (TITLE_BAR * w.window().scale_factor()) as i32);
        let size = win.size();
        let (fw, fh) = (size.width.min(width.max(1) as u32), size.height.min((height - bar).max(1) as u32));
        if (fw, fh) != (size.width, size.height) {
            win.set_size(slint::PhysicalSize::new(fw, fh));
        }
        win.set_position(slint::PhysicalPosition::new(
            x + (width - fw as i32) / 2,
            y + (height - bar - fh as i32).max(0) / 2,
        ));
    });
}

/// Where a window was at its last move. Windows keeps nothing that is drawn outside the screen, and Slint draws only what
/// changes: what comes in from outside stays white (a long page opened where a short one was, its buttons under the
/// screen's edge, and moved up a moment later), unless all of the window is drawn again.
#[derive(Default)]
struct Place(std::cell::Cell<Option<(i32, i32)>>);

impl Place {
    /// `win` moved to `now`: whether a part of it, as large as it is, was outside the screen where it was.
    fn left(&self, win: &slint::Window, now: (i32, i32)) -> bool {
        let (was, size) = (self.0.replace(Some(now)), win.size());
        let bar = (TITLE_BAR * win.scale_factor()) as i32;
        let whole = |at| build_core::work_area().is_some_and(|area| within(at, (size.width, size.height), bar, area));
        !was.is_some_and(whole)
    }
}

/// Whether a window at `at`, of `size` under a title bar `bar` high, is all in the screen's free area.
fn within((x, y): (i32, i32), size: (u32, u32), bar: i32, area: (i32, i32, i32, i32)) -> bool {
    let (left, top, width, height) = area;
    x >= left && y >= top && x + size.0 as i32 <= left + width && y + bar + size.1 as i32 <= top + height
}

/// `again` whenever a part of `window` came in from outside the screen ([`Place`]).
fn draw_what_comes_in(window: &slint::Window, again: impl Fn() + 'static) {
    let place = Place::default();
    window.on_winit_window_event(move |win, event| {
        if let WindowEvent::Moved(to) = event
            && place.left(win, (to.x, to.y))
        {
            again();
        }
        EventResult::Propagate
    });
}

/// A window that grew since it was placed (its log opened): moved up as far as its lower edge needs.
fn keep_on_screen<W: ComponentHandle + 'static>(window: impl FnOnce() -> Option<W> + 'static) {
    slint::Timer::single_shot(Duration::from_millis(30), move || {
        let (Some(w), Some(area)) = (window(), build_core::work_area()) else { return };
        move_up(w.window(), w.window().size().height, area);
    });
}

/// `win`, `high` pixels high under its title bar, moved up until its lower edge is in the screen's free area.
fn move_up(win: &slint::Window, high: u32, (_, y, _, height): (i32, i32, i32, i32)) {
    let (at, bar) = (win.position(), (TITLE_BAR * win.scale_factor()) as i32);
    let top = (y + height - bar - high as i32).max(y);
    if at.y > top {
        win.set_position(slint::PhysicalPosition::new(at.x, top));
    }
}

/// The height, in pixels, for a window whose contents want `wanted`: all of it where the screen has the room
/// (`screen` pixels, the title bar's `bar` among them).
fn height_for(wanted: f32, scale: f32, screen: i32, bar: i32) -> u32 {
    ((wanted * scale).ceil() as i32).min(screen - bar).max(1) as u32
}

/// A window that can be resized, as high as its contents (`wanted`) where the screen has the room. What it asks for as it
/// opens is too little: text that wraps knows its height only once it has its width. `set` is the height given last: a
/// window of another height is the player's own choice, and it stays. `first`: in the screen's middle too.
fn grow<W: ComponentHandle + 'static>(
    window: impl FnOnce() -> Option<W> + 'static,
    wanted: impl Fn(&W) -> f32 + 'static,
    set: std::rc::Rc<std::cell::Cell<u32>>,
    first: bool,
) {
    slint::Timer::single_shot(Duration::from_millis(30), move || {
        let (Some(w), Some(area)) = (window(), build_core::work_area()) else { return };
        let (win, (x, y, width, height)) = (w.window(), area);
        let (size, bar) = (win.size(), (TITLE_BAR * win.scale_factor()) as i32);
        if !first && (size.height != set.get() || win.is_maximized() || win.is_minimized()) {
            return;
        }
        let high = height_for(wanted(&w), win.scale_factor(), height, bar);
        let wide = size.width.min(width.max(1) as u32);
        if (wide, high) != (size.width, size.height) && (first || high > size.height) {
            win.set_size(slint::PhysicalSize::new(wide, high));
            set.set(high);
        } else {
            set.set(size.height);
        }
        if first {
            let top = y + (height - bar - high as i32).max(0) / 2;
            win.set_position(slint::PhysicalPosition::new(x + (width - wide as i32) / 2, top));
        } else {
            move_up(win, high, area);
        }
    });
}

/// [`Pages`] on the builder's window; a window that can't open ends the flow (no button: Close).
pub struct UiPages<'a> {
    ui: &'a Ui,
    /// Why no window could open, when it could not.
    pub failed: Option<NoWindow>,
}

impl<'a> UiPages<'a> {
    /// Pages on `ui`.
    pub fn new(ui: &'a Ui) -> UiPages<'a> {
        UiPages { ui, failed: None }
    }
}

impl Pages for UiPages<'_> {
    fn page(&mut self, page: &Page) -> Option<usize> {
        if self.failed.is_some() {
            return None;
        }
        match self.ui.page(page) {
            Ok(hit) => hit,
            Err(e) => {
                self.failed = Some(e);
                None
            }
        }
    }
}

/// The UI thread: Slint's winit back end with its software renderer, the windows made (hidden), then its event loop
/// for as long as the builder runs (winit makes one event loop a process).
/// Why the windows could not be made, of a panic (winit's own on a system without what it needs).
fn panicked(e: &(dyn std::any::Any + Send)) -> NoWindow {
    let said = e.downcast_ref::<String>().map(String::as_str).or_else(|| e.downcast_ref::<&str>().copied());
    NoWindow(said.unwrap_or("the window thread stopped").to_string())
}

fn ui_thread(ready: mpsc::Sender<Result<(), NoWindow>>, ui: &Ui) {
    let made = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| -> Result<Windows, NoWindow> {
        let no = |e: slint::PlatformError| NoWindow(e.to_string());
        slint::BackendSelector::new()
            .backend_name("winit".into())
            .renderer_name("software".into())
            .select()
            .map_err(no)?;
        let w = Windows {
            progress: ProgressWindow::new().map_err(no)?,
            page: PageWindow::new().map_err(no)?,
            setup: SetupWindow::new().map_err(no)?,
        };
        let c = ui.cancel.clone();
        w.progress.on_cancel(move || {
            let f = c.lock().unwrap_or_else(|e| e.into_inner()).clone();
            f();
        });
        // (closing it asks first, as Cancel does)
        let weak = w.progress.as_weak();
        w.progress.window().on_close_requested(move || {
            if let Some(p) = weak.upgrade() {
                p.invoke_ask_stop();
            }
            slint::CloseRequestResponse::KeepWindowShown
        });
        // (the setup's window has its own: setup.rs's drops)
        let weak = w.progress.as_weak();
        draw_what_comes_in(w.progress.window(), move || weak.upgrade().iter().for_each(ProgressWindow::invoke_again));
        let weak = w.page.as_weak();
        draw_what_comes_in(w.page.window(), move || weak.upgrade().iter().for_each(PageWindow::invoke_again));
        Ok(w)
    }));
    match made.unwrap_or_else(|e| Err(panicked(&*e))) {
        Ok(w) => {
            WINDOWS.with(|cell| *cell.borrow_mut() = Some(w));
            let _ = ready.send(Ok(()));
            let _ = slint::run_event_loop_until_quit();
        }
        Err(e) => {
            let _ = ready.send(Err(e));
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_time_left_is_said_in_whole_minutes_once_it_is_known() {
        assert_eq!(left_text(None), "");
        assert_eq!(left_text(Some(20)), "less than a minute left");
        assert_eq!(left_text(Some(61)), "about 2 min left");
        assert_eq!(left_text(Some(6000)), "about 1 h 40 min left");
    }

    #[test]
    fn a_window_that_panicked_says_what_it_missed() {
        let of = |f: fn()| panicked(&*std::panic::catch_unwind(f).unwrap_err()).0;
        assert_eq!(of(|| panic!("no {}", "libxkbcommon-x11.so")), "no libxkbcommon-x11.so");
        assert_eq!(of(|| panic!("X server missing XKB extension")), "X server missing XKB extension");
        assert_eq!(of(|| std::panic::panic_any(7)), "the window thread stopped");
    }

    #[test]
    fn a_window_is_as_high_as_its_contents_or_as_the_screen_lets_it() {
        // (1440p at 150 %: 40 of a title bar are 60 pixels)
        assert_eq!(height_for(700.4, 1.5, 1392, 60), 1051, "all of it, no line cut");
        assert_eq!(height_for(1200.0, 1.5, 1392, 60), 1332, "the rest scrolls");
        assert_eq!(height_for(1200.0, 2.0, 30, 80), 1);
    }

    #[test]
    fn a_page_under_the_screen_s_edge_is_drawn_again_as_it_comes_in() {
        // (1080p at 100 %: "What's new" opened where the shorter page before it was, then moved up)
        let (screen, page) = ((0, 0, 1920, 1040), (760, 900));
        assert!(!within((580, 390), page, 40, screen), "its lower part is outside");
        assert!(within((580, 50), page, 40, screen));
        assert!(!within((580, 101), page, 40, screen), "a line outside is enough");
        assert!(!within((-1, 50), page, 40, screen));
        assert!(!within((1161, 50), page, 40, screen));
        assert!(!within((580, -1), page, 40, screen));
    }

    #[test]
    fn a_row_pressed_turns_over_or_is_the_one_chosen() {
        assert_eq!(Rows::pressed(&[false, true], 0, false), [true, true]);
        assert_eq!(Rows::pressed(&[false, true], 1, false), [false, false]);
        assert_eq!(Rows::pressed(&[false, true, false], 2, true), [false, false, true]);
        assert_eq!(Rows::pressed(&[true], 0, true), [true], "the one chosen stays");
    }

    #[test]
    fn the_facts_are_one_a_line_with_their_values_aligned() {
        let c = Confirm {
            title: "TotK NS2E: trust a mod's code?",
            lines: &["Trust this mod's code?"],
            facts: &[("Mod", "ann.fast-travel"), ("Source", "https://mods.example/repo"), ("Code hash", "9f2c")],
            accept: "Trust",
            decline: "Don't trust",
        };
        assert_eq!(c.block(), "Mod        ann.fast-travel\nSource     https://mods.example/repo\nCode hash  9f2c");
        assert_eq!(Confirm { facts: &[], ..c }.block(), "");
    }
}
