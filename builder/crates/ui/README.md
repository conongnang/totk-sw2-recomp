# ui

The builder's windows under `--output user`: a build's progress, an error, the crash window's pages and the setup (the first run's choices, and the same changed later). Slint with its winit back end and software renderer only (no GPU: a crash may have been the GPU's), on a thread of its own.

## Main parts

- [`src/lib.rs`](src/lib.rs): `Ui`, the handle any thread calls (`progress`, `log_line`, `done`, `page`, `error`, `crash_window`, `setup`); `NoWindow` when none can open; `UiPages`, `Confirm` and its `Row`s to turn on.
- [`src/setup.rs`](src/setup.rs): the setup window: what it opens with, what it asks of the builder (`SetupHost`), how it ends; a file dropped on it. Two columns from 900 px of width.
- [`src/taskbar.rs`](src/taskbar.rs): the build's progress on the taskbar button, and its flash when the window is behind.
- [`src/log.rs`](src/log.rs): the progress window's Details, the build's last lines in a bounded buffer.
- [`ui/`](ui/): the `.slint` windows, built by `build.rs`.
- `examples/shots.rs`: every window and state drawn to PNG with no window opened: `cargo run -p ui --example shots -- <folder>`.

## Used by / uses

Used by `longshot-builder`. Uses `crash`.

## Tests

```
cargo test -p ui
```
