//! A window's button on Windows' taskbar: a build's progress on it, a flash when something ended while the player was
//! elsewhere; and whether a window is in front. Every call is on the windows' thread; nothing where there is no taskbar.

pub(crate) use build_core::shell::Progress;
use build_core::shell::Taskbar;
use slint::winit_030::WinitWindowAccessor;
use slint::winit_030::winit::raw_window_handle::{HasWindowHandle, RawWindowHandle};
use slint::winit_030::winit::window::UserAttentionType;
use std::cell::OnceCell;

thread_local! {
    // (made once a window is there: winit starts COM on this thread with its first one)
    static TASKBAR: OnceCell<Option<Taskbar>> = const { OnceCell::new() };
}

/// `p` shown on the window's button.
pub(crate) fn show(window: &slint::Window, p: Progress) {
    let hwnd = window.with_winit_window(|w| match w.window_handle().ok()?.as_raw() {
        RawWindowHandle::Win32(h) => Some(h.hwnd.get()),
        _ => None,
    });
    if let Some(Some(hwnd)) = hwnd {
        TASKBAR.with(|t| {
            if let Some(t) = t.get_or_init(Taskbar::new) {
                t.show(hwnd, p);
            }
        });
    }
}

/// Whether the window is open and another one has the keyboard.
pub(crate) fn behind(window: &slint::Window) -> bool {
    window.is_visible() && window.with_winit_window(|w| !w.has_focus()).unwrap_or(false)
}

/// The window's button flashed until the player comes to it (nothing when it is in front: winit's rule).
pub(crate) fn flash(window: &slint::Window) {
    window.with_winit_window(|w| w.request_user_attention(Some(UserAttentionType::Informational)));
}
