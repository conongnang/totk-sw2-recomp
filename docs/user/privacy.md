# Privacy

**TotK NS2E sends nothing about you anywhere.** It has no telemetry, no crash upload, no statistics and no update
check. Everything it writes stays on your PC.

| What | Where it stays | What you can do with it |
|---|---|---|
| **Crash report** | After a crash, the crash window's **Report manually** saves it in the game folder's `diagnostics\bug-reports\pending\` and puts it on your clipboard; the window says where | Attach it to an [issue](https://github.com/conongnang/totk-sw2-recomp/issues) if you want to: you see every line first |
| **Failed build report** | The build's error window's **Save report** saves it as `logs\build-report.json` in the game folder's `diagnostics\` and opens that folder | The same |
| **Bug report** (the Insert menu's) | A folder in the game folder's `diagnostics\bug-reports\` with `report.txt`, the logs and a picture of the game | The same |
| **Diagnostics** | **Save diagnostics** makes a zip in `diagnostics\bug-reports\`: the logs, the build's record, the profile's settings (never your saves) | The same |
| **Logs** | `diagnostics\logs\totk_ns2e_log.txt` in the game folder, and the runs before it | Read them; they hold no game data |

Every report has your user name and home folder taken out before it is saved. None holds an account, an ID, your saves
or game files, or hardware serials.

The program connects to the internet only when you ask it to: downloading NVIDIA's or Intel's upscaler files when you
choose them (from the vendors' own servers), and the links you open from the menu (this project's GitHub pages) in your
browser. Longshot, the project TotK NS2E is a fork of, has a telemetry server of its own: TotK NS2E never sends to it.

Updates come from this project's [releases](https://github.com/conongnang/totk-sw2-recomp/releases): download the
newest setup file there.
