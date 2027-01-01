# Settings

Everything you can change is in TotK NS2E's menu (<kbd>F1</kbd>), and it is saved as you go. This page shows how to open it,
which settings to start with on your PC, and what every row does.

## Open the menu

| Input | Open or close the menu | Move around it |
|---|---|---|
| **Keyboard** | <kbd>F1</kbd>, <kbd>Insert</kbd> or <kbd>Esc</kbd> | <kbd>Q</kbd> and <kbd>E</kbd> (or <kbd>Tab</kbd> and <kbd>Shift</kbd>+<kbd>Tab</kbd>) switch tabs, the arrow keys choose and change, <kbd>Enter</kbd> changes too, <kbd>Esc</kbd> goes back |
| **Controller** | **Select** and **Start** together, or the button picked in **Controls → Controller menu button** (**Home** by default, which is the Xbox button on an Xbox controller and the PS button on a PlayStation one; a back button, or the touchpad's click on a DualShock 4 or DualSense) | LB and RB (or the triggers) switch tabs, the D-pad or the left stick chooses and changes, A changes and opens a page, B goes back |
| **Mouse** | | Click a tab or a row's name, click the left or right half of a value to lower or raise it, drag a slider, turn the wheel to scroll (over the tabs: the next or the previous tab), right-click to go back |

- <kbd>F1</kbd> always opens the menu. **Controls → Menu shortcut** can take <kbd>Esc</kbd> or <kbd>Insert</kbd> off
  the list.
- Each row's help, beside the list, says what the row does and what the chosen value does.
- **Search settings**, at the top of every tab, finds a row by its name, its choices or its help, on any tab and on the
  Mods tab. Press <kbd>Enter</kbd> to type (with a controller, the **ABC** button opens keys on the screen), then pick a
  result to go to it. A row hidden just now is not listed.
- **Compact menu** shrinks the menu to the bottom left so you can watch the game while you change things. Right Shift
  (**Controls → Compact menu key**) or a controller's Y switches it on and off.
- **Restart or quit** from the power button at the right of the menu's top bar.

### When a change applies

Most changes apply at once. A setting marked **After a restart** applies the next time the game starts: when you close
the menu, it asks. **Later** keeps the change for next time; **Restart now** restarts the game, and you lose any
progress since your last save.

A row for something your PC can't use is not shown, for example NVIDIA Reflex on a card without it, or the HDR rows while
HDR is off. Rows that hang on another row (such as **Custom frame rate cap**) appear when that row is set.

Your choices are saved with your profile ([where the files go](updates-and-saves.md#your-settings)).

## Good starting points

On a first start the **Quality preset** is **Auto (this PC)**: it picks settings for your graphics card and its video
memory, then fine-tunes the render resolution during the first minute of play. If you change nothing, that is what you
get. The **Output resolution** starts at 2560x1440, or at your screen's size where that is smaller, in your screen's shape.

| Your PC | Quality preset | Upscaler | Frame generation |
|---|---|---|---|
| **An 8 GB card or less, or a slower PC** | Auto (this PC), or Low (6GB) | Game's own, or AMD FSR 3.1 at Performance | Off |
| **Most PCs** | Auto (this PC) | What Auto picks: NVIDIA DLSS on an RTX card, AMD FSR 4 on an RX 9000 card where your build has it, otherwise Game's own | Off |
| **A fast PC with a high-refresh monitor** | High (12GB) or Ultra (16GB+) | DLSS or FSR 4 at Quality; at 100% (DLAA, FSR 4 Native AA) for the sharpest picture | Auto, up to your monitor's refresh rate |

Keep **Game frame rate cap** at 60 on every PC.

- **Why 60:** the game keeps its speed at higher caps too (up to 240), but they are experimental: some cutscenes and
  bosses can misbehave. For smoother motion, frame generation is the safer way.
- **Frame generation** adds frames between the game's own. Motion looks smoother, but the game doesn't run faster and
  input delay goes up a little. **Auto** fills your display's refresh rate. **NVIDIA Reflex** and **AMD Anti-Lag 2**
  cut the added delay.
- **Ultrawide, 16:10 and 4:3:** leave **Aspect ratio** on your monitor's shape (the default): the 3D, the HUD and the menus
  are laid out for it.
- **HDR:** turn on **HDR** (Expanded or Native), then set **HDR peak brightness** to your monitor's. Native has
  RenoDX's look, with brighter, more colourful highlights; **HDR tone mapper** on Vanilla gives the game's own.

## Every setting

Every row of the menu, tab by tab and in the menu's order, with its choices and its default. Notes in brackets say when
it applies: after a restart, only on some graphics cards, or only while another row is set.

| Tab | Option | Choices | Default |
|---|---|---|---|
| Graphics | Quality preset | Custom, Minimum (4GB), Low (6GB), Balanced (8GB), High (12GB), Ultra (16GB+), Auto (this PC) | Auto (this PC) on a first start; Custom in an options file from before it |
| | Aspect ratio | The shapes your screen's resolutions have, narrowest first (5:4, 4:3, 16:10, 16:9, 21:9, 32:9, ...), your monitor's own marked "(monitor's)" (after a restart) | Your monitor's |
| | Output resolution | The Aspect ratio's sizes: your screen's resolutions and the common ones (1440p, 4K, 5K at 16:9; 1920x1200, 2560x1600 at 16:10; 3440x1440 at 21:9; ...), and 2048x1152 (the game's own reduced size, 80% of its 2560x1440, marked "(reduced)") at 16:9; your screen's own size is marked "(native)" (most changes apply after a restart) | 2560x1440, or your screen's size where that is smaller, in your screen's shape |
| | Custom output size | A size of your own, typed as `<width>x<height>` (most changes apply after a restart) | None |
| | Profile | Docked, Handheld (after a restart) | Docked; a quality preset sets it (Minimum: Handheld) |
| | Upscaler | Off (no upscaling), Game's own, NVIDIA DLSS (a build with it, on an RTX card), AMD FSR 3.1 (every build), AMD FSR 4 (a build with it, on the GPUs AMD's files cover), Intel XeSS (with Intel's `libxess.dll` beside the game), Snapdragon GSR 2 (every build, any GPU), MAKO Scaler ([MAKO](https://github.com/eugeniosegala/MAKO)'s spatial upscaler: every build, any GPU, no anti-aliasing of its own). Only those that run on this PC are listed; [advanced](advanced.md#optional-upscalers) says how to get DLSS, FSR 4 and XeSS. One saved that cannot run here stays the choice, its line saying why, and the game's own runs. NVIDIA DLAA, FSR 4 Native AA and XeSS Native AA are Render resolution 100% with DLSS, FSR 4 and XeSS. Changes at once (with NVIDIA Streamline's DLSS Frame Generation running, a change to another Upscaler applies after a restart) | Game's own; Auto (this PC) chooses DLSS or FSR 4 where they run, never XeSS |
| | DLSS model | Transformer (K) (CNN (E) in its place on cards with less than 7 GB of video memory), Transformer 2 (M), Transformer 2 (L), NVIDIA default, CNN (E), CNN (F) (shown where DLSS runs, with DLSS or DLAA chosen as the Upscaler) | Transformer (K); CNN (E) under 7 GB |
| | FSR 4 model | Auto (AMD's), Lite (INT8). Shown only on AMD GPUs that run FSR 4, with FSR SDK 2.4's upscaler DLL (the one the build fetches, checked by its SHA-256). On a GPU AMD lists no FSR 4 model for, Lite stands in and the row is not shown. | Auto (AMD's) |
| | Fixed upscaler exposure | Off, On: NVIDIA DLSS, AMD FSR 4 and XeSS take the brightness of the game's picture as it is instead of estimating the exposure from each frame, so large fogged areas far off in dark places no longer turn darker or lighter for a frame while the camera moves (changes at once) | Off |
| | Game's own 3D size | On: the 3D at 75% of the Output resolution, the share the game has on the console; Off: the share you choose on Render resolution (after a restart) | On |
| | Render resolution | Stepped slider (shown while Game's own 3D size is Off; after a restart), lowest to highest, each share with the size the 3D is drawn at for the Output resolution now (50% (1920x1080) at a 3840x2160 output; the size follows the Output resolution, the Aspect ratio, handheld and the Upscaler). Game's own: 50%, 67%, 75%, 100% (each with its size). With DLSS or FSR 4: Ultra Performance (33%), Performance (50%), Balanced (58%), Quality (67%), 75%, 83%, 92%, 100% (DLAA or FSR 4 Native AA: the 3D at full size). With Intel XeSS the same stops, named by the XeSS mode each runs under: Ultra Performance (33%), Balanced (50%, 58%), Ultra Quality (67%, 75%), Ultra Quality Plus (83%, 92%), 100% (XeSS Native AA). With FSR 3.1: 33% to 92%, 100% (its native AA). With Snapdragon GSR 2 and MAKO Scaler: the same stops as FSR 3.1. With Off: 33%, 50%, 67%, 75%, 100% | Quality (67%) when Game's own 3D size is turned Off; a quality preset sets it |
| | Clear fog | Game's, Subtle, Balanced, Crystal Clear: the fog further away, less haze over far land and softer bloom, in caves and the Depths too; Crystal Clear has no fog at all (changes at once) | Game's |
| | DLSS 5 | Off, On: NVIDIA's DLSS 5 model adds detail to faces, skin and surfaces after the upscaler, before the HUD (it costs a lot of GPU time). Shown only with NVIDIA's `nvngx_dlssnr.dll` in the game's `ngx` folder (or `%LOCALAPPDATA%\TotK NS2E\ngx`; also the community FP16 one in that folder's `fp16` folder, which RTX 20, 30 and 40 cards run), on an NVIDIA GPU, with NVIDIA DLSS, DLAA or AMD FSR as the Upscaler; TotK NS2E does not include or download either file ([DLSS 5](dlss5.md)). The DLSS 5 settings row shows while it is On | Off |
| | DLSS 5 settings | Opens the DLSS 5 page (shown while DLSS 5 is On; [DLSS 5](dlss5.md) has every row): DLSS 5 preset (Default: our values for the rows below, tuned in the game; Custom: the values you last set there, kept while you try Default), Model resolution (25% to 100% of the picture), Detail strength and Colour strength (0 to 2), Style (Standard, Natural, Cinematic), Model strengths (As in OptiScaler, Model defaults, Applied: whether the next four reach the model), Intensity, Local structure, Local tone (0 to 2), Skin structure (Follows local structure, 0 to 2), Automatic skin mask (Off, On), Highlight guard (1.0x to 8.0x), and DLSS 5 model (Auto, NVIDIA, FP16: which file runs DLSS 5; only on an RTX 50 card with both DLSS 5 files; a change to it waits for the game to start again) | Default: Default, 65%, 1.64, 1.26, Cinematic, Applied, 1.62, 1.22, 1.14, 0.74, On, 1.7x, Auto |
| | Frame generation | Off, Auto (it shows who makes its frames: DLSS FG, FSR 3.1 FG or Built-in FG), Fixed. At DLSS FG (Frame generation by), Auto runs NVIDIA DLSS Frame Generation at a fixed multiplier, the highest the display shows at the game's frame rate cap (frames × cap at most the refresh rate, or the Visual FPS target where that is lower: 2x at 60 fps from 120 Hz, 3x from 180 Hz and 4x from 240 Hz on an RTX 50; Uncapped, 2x from 120 Hz), chosen again once a change of refresh or cap has held for 2 seconds; where 2x does not fit, Auto makes a frame for each refresh as with the other makers, and Frame generation by says why (not with a Visual FPS target set). Changes at once; with Game queue priority (Debug tab) at Low and NVIDIA's driver on Windows, turning it on or off (from Off or Auto to Fixed, or back) waits for the next start, except while NVIDIA Streamline makes DLSS FG's frames (Frame generation by): Fixed to Off then changes at once | Off |
| | Frame gen. multiplier | Stepped slider from 2x to 8x (shown while Frame generation is Fixed); with DLSS FG up to what NVIDIA's runtime makes on the GPU (6x on an RTX 50, 2x on an RTX 40). One multiplier to another changes at once | 2x |
| | Visual FPS target | Display Hz, 60, 72, 90, 120 (shown while Frame generation is Auto; caps the frame rate Auto aims for, never above the display's refresh; changes at once) | Display Hz |
| | Frame generation by | Shown while Frame generation is on. DLSS FG (NVIDIA DLSS Frame Generation: RTX 40 and newer, with a temporal Upscaler), FSR 3.1 FG (AMD FSR 3.1's frame interpolation, from the scene's depth and motion: any GPU), Built-in FG. DLSS FG is offered only where it runs; elsewhere the row has FSR 3.1 FG and Built-in FG, and its line at FSR 3.1 FG says why not DLSS FG (the log has NVIDIA's answer). At DLSS FG, FSR 3.1 makes the frames DLSS FG does not (Frame generation's Auto where DLSS FG's 2x does not fit the display at the game's frame rate cap). At DLSS FG, the game's own menus, movies and loading screens show only the game's own frames (they have no Upscaler picture to make frames from): the row's line and the FPS counter say DLSS FG paused. With an Upscaler that is not temporal, the built-in one makes the frames and the line says why. Changes at once; in a game built with NVIDIA Streamline (Windows, [advanced](advanced.md#optional-upscalers)), a change that starts or stops DLSS FG's frames (this row, Frame generation from Fixed to Auto or from Off or Auto to Fixed, the Upscaler between NVIDIA DLSS or DLAA and the others; Fixed to Off takes none) applies when the game next starts, named Frame generation (Streamline), which the menu asks for when it closes. While Streamline makes the frames, the choice reads DLSS FG (Streamline) and the row's line says so; the FPS counter reads DLSS FG, short enough to leave the help's title clear at Large. With another Upscaler (FSR 3.1, FSR 4, XeSS), the frames are made as in a game without Streamline: by NVIDIA's NGX where that Upscaler runs, else by the built-in one, and without Streamline's even pacing; the row's line then says that NVIDIA DLSS or DLAA brings Streamline in | DLSS FG where it runs, else FSR 3.1 FG (an options file's Auto from before is this default) |
| | DLSS FG through | Streamline, NGX: who runs NVIDIA DLSS Frame Generation's frames. Shown only with both NVIDIA Streamline's files (beside `longshot-game.exe`, with NVIDIA's signature) and NGX's DLSS FG runtime (`nvngx_dlssg.dll` in the game folder's `ngx` folder or your own, [advanced](advanced.md#optional-upscalers)), on an NVIDIA GPU that runs DLSS FG, and shown while Frame generation is on by DLSS FG with a temporal Upscaler. Streamline shows the frames at even times, with its own NVIDIA Reflex; NGX makes them as in a game without Streamline. A change applies when the game next starts (named DLSS FG through), which the menu asks for when it closes; until then, the one the game started with makes them, and the row's line says so. Locked, its line saying why, at Frame generation's Auto (Streamline makes a Fixed multiplier's frames only), and with an Upscaler other than NVIDIA DLSS or DLAA (NGX makes the frames then) | Streamline |
| | Game frame rate cap | Uncapped, 30, 40, 45, 48, 50, 60 (the console's), 72, 80, 90, 100, 120, 144, 165, 180, 240, Custom (changes at once) | 60 |
| | Custom frame rate cap | 30 to 240 FPS, in steps of 1 (shown while Game frame rate cap is Custom; changes at once) | 45 FPS |
| | NVIDIA Reflex | Off, On, On + Boost (shown only on NVIDIA GPUs with `VK_NV_low_latency2`). While NVIDIA Streamline runs, whether or not it makes DLSS FG's frames, Reflex runs at least at On (Off is On then), at On + Boost with the GPU's clocks kept up, with its frame limit under V-Sync On or Auto while frames are made (at Off too), and with the menu closed: the menu turns DLSS FG's frames off while it is open; the row's line says so | Off |
| | AMD Anti-Lag 2 | Off, On (shown only on AMD GPUs with `VK_AMD_anti_lag`) | Off |
| | Fullscreen | Off, On (the same as <kbd>F11</kbd>) | Off |
| | Fullscreen monitor | Auto (current monitor), or a named connected screen. While windowed, chooses the next fullscreen destination; while fullscreen, moves the game. An unavailable choice is retained with a temporary fallback. | Auto (current monitor) |
| | Fullscreen mode | Auto (the graphics driver chooses, as before), Borderless (always drawn through the desktop: smooth streaming with Sunshine and capture with OBS), Exclusive (the game takes the screen while fullscreen and in front). Windows only; changes at once. | Auto |
| | CRT filter | Off, Lottes aperture grille, Lottes consumer TV, Hyllian Fast, zfast CRT (changes at once; Native HDR bypasses it) | Off |
| | CRT lines | 240, 480, 720 virtual lines (shown with a CRT filter on; changes at once; capped at half the destination height) | 240 |
| | V-Sync | Auto, On, Off | Auto |
| | Window scaling filter | Off, Catmull-Rom, Lanczos (shows "Not needed (window = output)" while the window is the Output resolution's size) | Off; a quality preset sets it |
| | HDR | Opens the HDR page; the link shows what HDR is set to | — |
| | Post-processing | Opens the Post-processing page; the link shows the ReShade preset | — |
| | Detail | Opens the Detail page: texture filtering, shadows, grass and steady detail | — |
| | Accessibility | Opens the Accessibility page; the link shows the colour vision correction | — |
| | GPU and memory | Opens the GPU and memory page: the graphics card and the headset | — |
| | HDR | Off, Expanded, Native (the game's) | Off |
| | HDR paper white | 80 to 400 nits, in steps of 10 (while HDR is on) | 200 nits |
| | HDR peak brightness | 400 to 4000 nits, in steps of 100 (while HDR is on) | 1000 nits |
| | HDR contrast | 50% to 200% around mid grey, in steps of 5 (while HDR is on) | 100% |
| | HDR tone mapper | Vanilla (the game's own curve, up to 700 nits), RenoDX (the tone map of the RenoDX mod, up to your peak brightness; while HDR is Native) | RenoDX |
| | ReShade preset | Off, a built-in preset, or User (your own): applied to the game's picture before the HUD. Twenty Clarity looks, depth effects and an HDR preset are built in. See [ReShade FX presets](reshade-presets.md) | Off |
| | User preset file | A ReShade INI from the profile's `reshade/presets` folder (with User selected). | No preset |
| | Rescan ReShade presets | Refreshes the user preset list and reloads the selected file (with User selected). | — |
| | Anisotropic filtering | Game's, 2x, 4x, 8x, 16x | 16x |
| | Shadow resolution | Game's, 1024, 1536, 2048, 3072: the sun's shadow map held at one size of that many pixels a side, sharper near you and steady as the view changes; Game's resizes it with the view, from 512 to 2048 (after a restart) | 2048 |
| | Shadow distance | 50% to 400%, in steps of 25: how far the sun's sharpest shadows reach, in percent of the game's 20, 40, 80 and 160 m cascades; higher reaches further and softens the near shadows (after a restart) | 100% |
| | Grass distance | 100% to 200%, in steps of 25: how far grass is drawn, in percent of the game's: thicker grass in the middle distance, turf and flowers further out; the tall blades near you reach up to a quarter further, for more GPU time (after a restart) | 100% |
| | Draw distance | Game's, 120%, 135%, 150%, 70%, 50%: how far rocks, trees, ruins and other scenery are drawn, up to 1000 m; creatures, people and items keep the game's distance. Further takes 32 or 64 MB more memory and more processor and GPU time; 70% and 50% are for a PC that is too slow, and scenery is seen to appear (after a restart) | Game's |
| | Steady detail | Off, On: keeps the world's detail at its top level instead of lowering it while the game is busy, as the console does (after a restart) | Off |
| | Colour vision | Off, Protan (red-green), Deutan (red-green), Tritan (blue-yellow). Changes apply immediately. | Off |
| | GPU device | Auto, or each graphics card by name (after a restart) | Auto |
| | Headset | Off, On: the game on a screen in an OpenXR headset (after a restart; [what it needs](advanced.md#headset)) | Off |
| Audio | Volume | 0 to 100%, in steps of 5 | 100% |
| | Mute in background | Off, On; on, and locked, while Pause in background (Gameplay) is on | Off |
| | Output device | Default or a named Windows playback device; applies live | Default |
| | Speaker layout | Auto, Stereo, 5.1, Mono (layout changes after a restart; Mono/Stereo live on stereo output) | Auto |
| | Controller headphones | Opens the Controller headphones page, for headphones in a DualSense's own jack: Controller headphones (Off, All sound; All sound) and Headphone volume (0% to 100%, in steps of 10; 80%) | |
| Gameplay | Game speed | Per frame, Real time | Real time |
| | Fast-forward trigger | Off, ZL, ZR, ZL + ZR, F2 | Off |
| | Fast-forward speed | 150% to 400%, in steps of 50%, while the trigger is held. A frame steps at most 1/15 s, so 400% needs 60 fps and 30 fps goes up to 200%; sounds and voices keep their own speed, and a memory's movie its own | 200% |
| | Pause in background | Off, On: the game stops while another window has the focus or its window is minimised (no picture, no sound, the processor and graphics card nearly idle) and goes on where it was when you come back. Turns Mute in background on and Controller in background off, and keeps them so while on | Off |
| | Field of view | 50% to 150%, in steps of 5 (changes at once) | 100% (original) |
| | Play time | How long you have played in this profile, over all sessions (the time the game runs with its window in front), read only | |
| | Bug report | Saves a report into a new folder in `diagnostics\bug-reports` |  |
| | Menu size | Small, Medium, Large | Medium |
| | Compact menu | Off, On: the menu small at the bottom left, so more of the game shows (the Compact menu key, or a controller's Y, switches it too) | Off |
| | Menu theme | Modern dark (browns), Modern blue (slate greys and blue), Classic (tan and gold), then any [themes your mods add](../modding/themes.md); the menu, the FPS counter and the start-up screen. If a mod's theme cannot be read, open the menu and press F10 (or Y on a controller five times) to get Modern dark back | Modern dark |
| | Game language | The game's 16 languages, each by its own name (after a restart) | The language your version was built in, else English (US) |
| | Menu language | Auto (the game's language), or English, Português (Brasil), Español (Latinoamérica), Español (España), Français, Deutsch, Italiano, Nederlands, Polski, Русский, 日本語, 한국어, 简体中文, 繁體中文 | Auto |
| Controls | Controls | Opens the Controls page: these rows, then each control on a line, its key and its gamepad button side by side, and **…**, which opens the rest of it (its second key and button, its Toggle where it has one, Clear and Reset); at its end the Mods tab's page of your mods' keybinds | |
| | Layout preset | Auto follows the first controller. Confirm is on the right on Switch controllers, A on GameCube controllers, and on the bottom on Xbox, PlayStation, Steam and other PC controllers. Nintendo, Xbox / PC, Swap A/B and Switch 2 Pro select a fixed layout. A face-button rebind also selects a fixed layout. | Auto |
| | A and B | Keep (as on the Switch: A on the right, B at the bottom), Swap (A at the bottom, B on the right); on the Controls page. Shows what the layout preset gives, and changing it selects a fixed layout. X and Y stay as they are. The buttons change at once, the game's button icons with them | As the layout preset |
| | X and Y | Keep (as on the Switch: X at the top, Y on the left), Swap (X on the left, Y at the top); on the Controls page, as A and B | As the layout preset |
| | Keyboard layout | On the Controls page (Windows only; Linux reads the keys by their place): Auto (the keyboard Windows uses for the game's window, read once that is in front), QWERTY, AZERTY, QWERTZ, Dvorak, Colemak. The default keys go to their places on it (Z Q S D to move on AZERTY). A key that is not its control's default is yours and stays; a default whose new key one of yours has is left empty, and comes back with a layout where it is free. The game's one picture of all the movement keys exists for W A S D alone: on another layout it shows the stick | Auto |
| | Button prompts | Auto (the device you used last: the first controller, by its type, or the keyboard and mouse; a nudged mouse or a drifting stick is no use of it), Switch, Xbox, PlayStation 4, PlayStation 5, Steam Deck, Keyboard (on the Controls page; changes at once, with a mod's button font after a restart) | Auto |
| | Reset to defaults | an action, on the Controls page: puts every binding back to its default, after asking first | — |
| | Controller in background | Off, On; off, and locked, while Pause in background (Gameplay) is on | Off |
| | Stick dead zone | Default (24%), 5%, 10%, 15%, 20%, 30% | Default (24%) |
| | Stick range | 70% to 100%, in steps of 5 | 100% |
| | Invert camera X | Off, On | Off |
| | Invert camera Y | Off, On | Off |
| | Vibration | Auto, Basic, Off | Auto |
| | Vibration strength | 25% to 200%, in steps of 25 | 100% |
| | Test vibration | an action: Confirm buzzes the controller used last; the value says what plays it | Motors |
| | DualSense HD Haptics | Off, On | On |
| | DualSense triggers: bow and shield | Off, On (with DualSense HD Haptics on) | Off |
| | Touchpad opens the map | Off, On | Off |
| | Touchpad moves the mouse | Off, On (Linux) | Off |
| | Motion | Opens the Motion page: Motion controls (Off, On; On), Motion sensitivity X (10% to 600%) and Y (10% to 300%, in steps of 10; 100%), Invert motion X and Y (Off, On; Off), Motion deadzone (Low, Standard, High; Standard), Motion from a DSU server (Off, On; Off), and while it is on DSU server address (127.0.0.1:26760) and DSU server controller (Auto, 1 to 4; Auto) | |
| | DualSense: accent each note | Off, On | On |
| | Lift weak rumble | 0% to 100%, in steps of 5 | 0% |
| | Xbox direct rumble | Off, On | Off |
| | Xbox direct: detail on main motor | 0% to 100%, in steps of 5 (shown while Xbox direct rumble is On) | 50% |
| | Xbox direct: hit accents | 0% to 100%, in steps of 5 (shown while Xbox direct rumble is On) | 50% |
| | Xbox direct: trigger rumble | 0% to 100%, in steps of 5 (shown while Xbox direct rumble is On) | 20% |
| | Controller menu button | None, Home, Back left (GL), Back right (GR), Touchpad | Home |
| | Keyboard | Auto (ignores the keyboard while a controller is connected), On, Off (ignores it too, except in the menu with no controller connected); F1 and the enabled Insert shortcut always open the menu. | On |
| | Mouse camera | As the stick, Native, Off | Native |
| | Mouse in the game's menus | Off, On: a pointer in the game's own menus while you play with the keyboard and mouse ([below](#controls)) | On |
| | Mouse clicks in dialogue | Off, On: in a dialogue box left click goes on (B), right click is A | Off |
| | Mouse sensitivity | 0.10 to 5.00, in steps of 0.10 | 1.00 |
| | Invert mouse vertical | Off, On | Off |
| | Invert mouse horizontal | Off, On | Off |
| | Menu shortcut | Insert or F1; F1 only; Insert, F1 or Esc | Insert, F1 or Esc |
| | Compact menu key | Any key: select it, press the key (Delete there clears it: no key). Makes the menu compact, and full again (a controller's Y does too). A key the menu already uses (Enter, Esc, Backspace, Tab, Space, Delete, the arrows, W, A, S, D, Q, E, Home, End, Page Up, Page Down, a left click) keeps its job in the menu and makes nothing compact | Right Shift |
| | Quick save key | Any key, as Compact menu key (Delete clears it: no key). Saves at once as one of the game's own autosaves, where the game itself would autosave, and keeps a copy as the quick save. Neither key does anything while a quick load is still reading, about ten seconds after the picture is back | F6 |
| | Quick load key | Any key, as Compact menu key (Delete clears it: no key). Loads the quick save through the pause menu's Load, which shows for a moment | F7 |
| NFC | NFC tag | None, then the tag files of your NFC folder, by their names | None |
| | Tap tag | Holds the chosen tag to the game's reader | |
| | Remove tag | Takes it off the reader | |
| | Scan tag on controller | Reads a tag you own with the supported console's Pro Controller (USB) and saves it in your NFC folder | |
| Debug | FPS counter | Off, FPS, Frame time, Graph, Breakdown, Dev | Off |
| | FPS counter position | Top right, Top left, Bottom right, Bottom left | Top right |
| | FPS counter size | Auto, Small, Medium, Large | Auto |
| | FPS counter details | Opens the FPS counter details page: Version and hardware at every level (Off, On; Off), then a line each of the Dev level (VRAM, Textures, Draws, Dispatches, Render passes, Draws skipped, Texture uploads, Pipelines built, GPU slot waits, Queue submits, Write-backs) and the footer's CPU and GPU lines and its render lines: the resolution the 3D is drawn at and what upscales it (Off, On; On each) | Version and hardware off, every line on |
| | Developer: Save my pipeline list | Saves a zip of the pipelines your play built into Downloads, for an issue that shares it; nothing is sent by itself | |
| | Developer: Frame pacing | Off, On | Off; a quality preset turns it on |
| | Developer: Threaded rendering | Auto, On, Off (after a restart). Auto is On with 2 or more processor cores for the game, the recorder thread alone with fewer or when buffer pools have no mirrors, Off where it is not safe | Auto |
| | Developer: Descriptor reuse | Off, On (changes at once) | On |
| | Developer: Sampler cache | Off, On (changes at once) | Off |
| | Developer: Robust buffers | Auto, Off, On (after a restart) | Auto |
| | Developer: Present queue | Off, On (after a restart) | Off |
| | Developer: Game queue priority | Off, Low (after a restart). Low asks a low GPU priority for the game's own work with NVIDIA's driver on Windows and frame generation at 2x or more at the start: its frames can be more even, but the game is much slower while another program uses the GPU. Nothing is asked elsewhere | Off |
| | Developer: ASTC as RGBA8 | Off, On (after a restart) | Off |
| | Developer: Intel shader compiles | Auto, Side by side, One at a time (after a restart; Intel graphics on Windows only) | Auto |
| | Developer: Intel quick compute builds | Off, On (changes at once; Intel graphics on Windows only) | On |
| | Developer: Mod inspector corner line | Off, On: a line in the screen's corner, always shown: the mods' script time and their faults (the mod inspector, <kbd>F8</kbd>, is the Mods tab's) | Off |

The **Graphics** tab ends with links to its pages: **HDR**, **Post-processing**, **Detail**, **Accessibility** and
**GPU and memory**; each link shows what its page is set to. On the **Gameplay** tab, the menu's own size, theme and
languages are under **Interface**.

### The Cheats tab

The cheats built into the game, each a row that works at once and is kept for the next start. All are off at first.

- **Link**: infinite health, stamina and battery, no harm from heat, cold, fire or gloom, silent steps, food effects that never end.
- **Combat**: **Damage dealt** (1x to 30x), faster charging and bows, companion skills without a wait.
- **Movement**: **Moon jump** (hold X; its number is how fast you rise, 0 is off), **Dash speed** (1x to 10x while you hold B),
  **Glider speed** (1x to 4x while you hold A), fast dive, high jump, always run, infinite horse stamina.
- **Items**: **Item count** (what an item you gain more of goes to), free shopping, unbreakable equipment, infinite arrows, food
  and Zonai devices.
- **World**: **Time speed** (stopped to 30x), **Wind the clock** (hold ZL and push the right stick left or right), **Blood moon**.
- **Shown on the map**: shrines, caves, Korok seeds and other places before you find them.

What a cheat gives you (items, money, a moved clock) stays in your save. Keep a copy of a save you care about first.

### The Debug tab

The **Debug** tab is for testing. Its **FPS counter** rows show your frame rate, and its **Developer** page holds
workarounds to try when a helper asks you to. Cheats have a tab of their own (above); those that mods bring are on their
pages of the Mods tab.

## About some settings

- **Colour vision:** in **Graphics → Accessibility**, choose **Off**, **Protan (red-green)**,
  **Deutan (red-green)** or **Tritan (blue-yellow)**. The setting takes effect immediately and is remembered.
  It shifts colour differences while preserving brightness. The three modes are fixed presets and their
  usefulness varies by player and scene.
- **Quality preset** sets Render resolution, Window scaling filter, Frame pacing, Game speed and Profile for a card with
  that much memory. It leaves Frame generation as you chose it, and the Upscaler too, except that **Auto (this PC)** picks
  one. DLSS, FSR 4 and XeSS reach 100% only as DLAA or native AA, which a preset does not choose, so one that asks for
  100% gives them 92%. A DLAA or native AA already chosen stays at full size on the presets other than **Auto (this
  PC)**, which picks the Upscaler itself. Changing most of these rows yourself sets it to Custom.
- **Auto (this PC)** chooses for the PC it runs on: the memory tier from the card's video memory, DLSS on an NVIDIA RTX
  card or FSR 4 on an AMD RX 9000 card where the build has them. In the first minute of play it lowers the Render
  resolution a step while frames are missed with the GPU busy, or raises it while the GPU has room: at most two steps,
  used from the next start. It chooses again when the card or the screen changes; `totk_ns2e_log.txt`'s `Auto (this PC)`
  lines say what it chose and why.
- **The scaling rows**, in the picture's order: **Output resolution** is the size of the whole frame, HUD included. The
  **Upscaler** fills it from the 3D, whose share is the **Render resolution**; the **Window scaling filter** then scales
  the frame to your window. For the sharpest picture, set the Output resolution to your screen's size: the filter row
  then shows "Not needed (window = output)".
- **Game's own 3D size** draws the 3D at 75% of the Output resolution, the share the game has on the console. Turn it
  off to choose the share yourself on **Render resolution**: lower is faster, 100% is the 3D at full size, and with DLSS,
  FSR 4 or XeSS their full-size anti-aliasing (DLAA, native AA). The size is chosen once, as the game starts, so both
  rows apply after a restart.
- **Upscaler:** **Off** stretches the 3D with a plain filter: the fastest choice and the roughest edges. **AMD FSR 3.1**
  and **Snapdragon GSR 2** smooth edges over several frames and run on any card. **MAKO Scaler** works from one frame at a
  time, with a sharper filter than Off's; edges can shimmer, more at a low Render resolution. NVIDIA DLSS, AMD FSR 4 and
  Intel XeSS need files of their makers' ([optional upscalers](advanced.md#optional-upscalers)).
- **Aspect ratio** lists the shapes of your screen's resolutions, your monitor's own marked "(monitor's)", and **Output
  resolution** that shape's sizes, your screen's own marked "(native)". A size larger than your screen is drawn at that
  size and scaled down. For a size the menu doesn't offer, type it in **Custom output size** (`<width>x<height>`, each
  side a multiple of 8, from 640x360 up to 7680x2160's pixels, between 5:4 and 48:9); the menu says why it refuses one.
  For three 16:9 monitors, use `5760x1080` or `7680x1440` with a window that spans all three.
- **Visual FPS target** (shown when **Frame generation** is **Auto**) caps the rate Auto aims for (**Display Hz**,
  **60**, **72**, **90**, or **120**, never above the display's own refresh). Auto also steps its made-frame cap down
  automatically if the GPU or display pacing becomes overloaded and skips interpolation across sudden single-frame
  hitches.
- **Frame generation by** chooses who makes the extra frames: **DLSS FG** (NVIDIA DLSS Frame Generation, RTX 40 and
  newer, the default where it runs: up to 6x on an RTX 50, 2x on an RTX 40), **FSR 3.1 FG** (AMD's, on any GPU, the
  default elsewhere) or **Built-in FG**. In a Windows game built with NVIDIA Streamline, DLSS FG's frames at a fixed
  multiplier with NVIDIA DLSS or DLAA as the Upscaler are made and shown through it, at a more even interval; NVIDIA's loader has to be there before the game
  opens its window, so turning them on or off asks for a restart (named **Frame generation (Streamline)**). The choice
  then reads **DLSS FG (Streamline)** (the FPS counter, shorter, says DLSS FG). With V-Sync On or Auto, the frames shown are then held
  just under the screen's refresh, as NVIDIA's driver holds them with G-SYNC (116 FPS at 120 Hz), so at 2x on a 120 Hz
  screen the game renders 58 FPS, not 60, and on a 60 Hz screen 29.5, with low latency. With V-Sync Off they are not
  held: the game renders more frames, and the picture can tear. **Frame pacing** (Debug tab) shows those frames at an even interval: less
  stutter, up to a frame of delay. **Present queue** (Debug tab) can make them more even with V-Sync Off on some cards,
  but lost the GPU on others: if the game then crashes before you reach the menu, turn the row off for one start with
  [a `LONGSHOT_SET` line](advanced.md#switches-totk_ns2e_envtxt) (`system/developer:present_queue=false`). **Game queue priority** (Debug tab) at **Low** can make them
  more even too, with NVIDIA's driver on Windows, but the game then slows down a lot while another program (a video, a
  stream, another game) uses the GPU; with it at Low, turning Frame generation on or off waits for the next start, except
  while NVIDIA Streamline makes DLSS FG's frames, where Fixed to Off changes at once.
- **DLSS FG through** chooses who runs DLSS FG's frames where both can: **Streamline** (the default) or **NGX**, NVIDIA's
  own library, as in a game without Streamline. The row shows only with Streamline's files and NGX's `nvngx_dlssg.dll`
  both in place, with Frame generation by at DLSS FG. A change applies after a restart (named **DLSS FG through**): until
  then, the one the game started with makes the frames, and the row's line says which makes them after it. At Frame
  generation's Auto, or with an Upscaler other than NVIDIA DLSS or DLAA, Streamline does not run, so the row is locked
  and its line says why. The log says which one runs: `vk: Streamline started for DLSS Frame Generation`, or `vk: Streamline: not
  started: the DLSS FG through setting chooses NVIDIA's NGX`. A game folder without NGX's `nvngx_dlssg.dll` uses Streamline
  even with NGX saved; and where NGX was chosen but does not make the frames, the row stays, so you can choose
  Streamline again.
- **Game frame rate cap** limits the frames the game renders: with a cap of 60 and Frame generation at 2x, the output
  reaches 120 FPS. The game keeps real time at any cap up to 240, but a cap above 60 is experimental: some cutscenes and
  bosses can misbehave. **Uncapped** renders as fast as the PC can; with V-Sync on, the display's refresh still holds it.
  The 30 and 45 FPS caps keep the game at real-time speed, even when Game speed is Per frame.
- **V-Sync:** Auto is mailbox where the driver has it (no tearing, no wait), else On, or Off on Windows. On waits for
  each refresh; Off shows each frame at once and can tear.
- **HDR:** Expanded expands the game's SDR picture; Native is the game's own HDR. Turn on **Use HDR** in Windows' display
  settings first: if the game stays SDR, the HDR row's help says why.
- **CRT filter** adds scanlines and a phosphor mask to the finished SDR picture, HUD included; **CRT lines** is its
  virtual line count. Native HDR leaves it out.
- **Anisotropic filtering** keeps the ground sharp at a slant; 16x costs little on most cards, and Game's is the
  console's own. If dotted or coloured lines show on the ground, try Game's.
- **Shadow resolution** holds the sun's shadow map at one size. The game's own way (**Game's**) changes the size with the
  view, from 512 to 2048, and leaf and fence shadows then crawl. **Shadow distance** moves the steps where shadows turn
  softer further away, which spreads the same map over more ground: raise the resolution with it.
- **Grass distance** sets how far around you grass grows. 200% and more keep meadows grassy further out, for more GPU
  time.
- **Steady detail** stops the game lowering the world's detail while it is busy.
- **Clear fog** moves the fog further away and thins the haze and bloom, in caves and the Depths too. **Crystal Clear** has
  no fog at all.
- **GPU device** matters on a PC with more than one graphics card: Auto prefers a dedicated one. The card you choose is
  remembered as that card, not its place in the list.
- **Threaded rendering:** On draws the picture on threads of its own (a render thread and a recorder thread) while the
  game goes on to its next frame, for a higher frame rate on a processor with cores to spare; it can still show
  flashes. Auto counts the processor's cores for the game: both threads with 2 or more, the recorder thread alone with
  fewer, Off where it is not safe. On integrated GPUs (whose buffer pools are not mirrored by default), Auto keeps the
  render thread off and runs the recorder thread alone. The count is
  of the cores the game may run on: a launcher or tool that limits the game to some logical processors limits it too (two
  cores' four threads count as 2). Where the cores can't be read, it counts logical processors. It applies after a restart.
- **Robust buffers** drops a read past a buffer's end instead of stopping the GPU: Auto is on, on every card.
  **ASTC as RGBA8** is a workaround for blocky textures or solid rectangles
  on some AMD cards; it takes far more video memory.
  **Intel shader compiles** (Intel graphics on Windows): One at a time is the safe choice; Side by side builds faster
  on many cores but can crash in Intel's driver. Auto is side by side on the Arc B-series with driver 101.9154 or newer,
  and for the graphics pipelines the build prepares on every Intel GPU with driver 101.9175 or newer.
- **FPS counter** (Debug) has five levels: **FPS**; **Frame time** (with the 1% low, green at the cap's rate, amber under it,
  red under two thirds of it); **Graph** (the last 4 seconds, red marks over frames that took twice the cap's time);
  **Breakdown** (where each frame's time went: the game, the renderer, the waits); **Dev** (the renderer's own numbers,
  for bug reports). Its footer shows the version, CPU, GPU and driver, then the resolution the 3D was drawn at and what
  upscaled and anti-aliased it, as the last frame drew them. **FPS counter details** turns the Dev level's lines on or off
  and can show the footer at every level. The counter is the system mod *FPS counter*: turning it off in the Mods tab
  takes the counter and its rows away.
- **Game speed:** Real time (the default) keeps the game's speed at any frame rate down to 15 fps; Per frame slows the game
  whenever it is below 60 fps.
- **Fast-forward:** hold the trigger to run the game faster. Sounds and voices keep their own speed.
- **Field of view** changes the camera's angle: 100% is the game's. Zoomed views and the cutscenes
  change with it; the HUD and movies keep theirs.
  It sets what the 16:9 part of the picture shows, so a value looks the same on every screen, and a wider or narrower
  screen adds to it. Lower it for a closer view.
- **Game language** is saved with your other settings (`game_language` in your profile's `settings.toml`) and read at the
  next start. Until you choose one, the game is in the language its build was made in. **Menu language** is this menu's:
  its translations are machine-made, and corrections are welcome.
- **Bug report** saves what a report needs in a new folder ([what to do with it](reporting-and-contributing.md#reporting-a-problem)).
- **Speaker layout:** Auto is 5.1 when the output device has 5.1 speakers, else stereo. Mono puts both channels in both
  ears.
- **Controller headphones** (a page on the Audio tab): with headphones in a DualSense's own jack, the controller on a USB
  cable, **All sound** plays the whole game on them and the TV is silent, as on the console; **Off** leaves them out. They
  have their own volume. Windows must identify the controller's sound card as belonging to it; otherwise the headphones
  can't be used over the cable.
- **Mouse camera:** Native turns the camera with the mouse one to one, as in a PC game: the camera that follows Link, the
  aim (the bow, throwing, the scope, the Purah Pad's camera), Ultrahand and the other abilities, riding, climbing, shield
  surfing and the lock-on. As the stick uses the mouse in the right stick's place; Off leaves the mouse out. The
  <kbd>-</kbd> and <kbd>=</kbd> keys change the sensitivity in game. A controller's right stick keeps working beside
  either. While Ultrahand holds an object, the mouse moves the object as the right stick does, and a quick shake left and
  right pulls a fused part off.
- **Quick save key** (<kbd>F6</kbd>) saves at once as one of the game's own autosaves, where the game itself would autosave:
  not in a cutscene, an event or a fight. It replaces the oldest autosave and keeps a copy as your quick save. **Quick
  load key** (<kbd>F7</kbd>) loads that copy through the game's own Load.
- **Stick dead zone:** how far a stick moves before it counts. Lower it for a precise stick, raise it for one that
  drifts.
- **Stick range:** how far a stick is pushed before the game counts it as fully tilted. Some controllers report a
  little less than the whole way on a full push, so Link never reaches his full speed. If that happens, lower it to 90%.
  100%, the default, passes the stick on as the controller reports it.
- **Vibration:** Auto plays the best each controller can (a DualSense its voice coils, on a cable or over Bluetooth;
  an Xbox One or Series controller all four motors; a Switch Pro Controller its HD rumble; a Steam Controller (2026) its
  grips, still experimental; any other its two motors); Basic plays the two motors on every controller.
  **Test vibration** says what plays the controller you used last. **DualSense HD Haptics** (on) adds the DualSense's
  speaker and its L2/R2 to that: soft taps from the speaker, and a kick in a trigger you hold when something hits.
- **DualSense triggers: bow and shield** (off): R2 gets heavier the further you draw the bow and lets go on the shot, and L2
  pushes back as you raise your shield and knocks once when it takes a hit, harder for a heavy one. Both let go in menus, on the map, in dialogue, in
  the scope and the camera, and when another window is in front or the game closes. A **Vibration strength** below 100% makes
  them lighter. It works on a cable and over Bluetooth, with **Vibration** on Auto or Basic, and does nothing on other controllers.
- **A DualSense that doesn't vibrate on its cable:** set **Vibration** to Basic. Auto plays the vibration through the controller's
  sound card, and some DualSenses stay still there; Basic uses its motors.
- **Touchpad opens the map** (off): a click anywhere on a DualSense or DualShock 4 touchpad presses Minus, which opens the
  map, and the touchpad no longer opens the menu. Create (Share) opens the map and Options the inventory either way.
- **Touchpad moves the mouse** (off, Linux only): the desktop uses a DualSense or DualShock 4 touchpad as a mouse. Off, it does
  not while the game's window is in front; in your other windows it is a mouse as always.
- **Lift weak rumble** makes faint vibration easier to feel, and **Xbox direct rumble** (off) mixes the game's vibration
  straight onto an Xbox pad's four motors.
- **Motion** (a page on the Controls tab): the gyroscope aims where the game uses motion, with Switch Pro controllers,
  pads in Switch mode, DualSense and DualShock 4. With several of them on, the one whose buttons or sticks you used last
  aims. Set the pad down for a second if the aim creeps.

## Controls

Use a controller, or the keyboard and mouse. The keys the game starts with:

| Button | Key | Button | Key |
|---|---|---|---|
| Left stick | <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> | Right stick (camera) | the mouse, the arrow keys, or <kbd>I</kbd> <kbd>J</kbd> <kbd>K</kbd> <kbd>L</kbd> |
| A | <kbd>E</kbd> | B | <kbd>Shift</kbd> |
| X | <kbd>Space</kbd> | Y | Left mouse button |
| L | <kbd>Q</kbd> | R | <kbd>R</kbd> |
| ZL | Right mouse button, <kbd>Z</kbd> | ZR | <kbd>X</kbd>, <kbd>F</kbd> |
| Plus | <kbd>Tab</kbd> | Minus | <kbd>M</kbd> |
| Left stick press | <kbd>Ctrl</kbd> | Right stick press | <kbd>C</kbd> |
| D-pad left, up, right, down | <kbd>1</kbd> <kbd>2</kbd> <kbd>3</kbd> <kbd>4</kbd> | | |

The menu's **Controls** tab opens with the **Controls** page (the bindings, the button layout and the button pictures).
Below it, **Controller** changes a controller only, such as its sticks, vibration and Motion, and **Keyboard + Mouse**
changes those alone.

**Restart or quit** from the power button at the banner's right end, beside the version: click it, or press
<kbd>E</kbd> past the last tab or <kbd>Q</kbd> before the first (Right or Left on the tab bar), then <kbd>Enter</kbd>;
choose Restart or Quit, each asked first.

**Change a binding** on the Controls tab's **Controls** page: each control is a line, its name, then its key, its gamepad
button and **…**. Left and Right move between them. Press <kbd>Enter</kbd> (or Confirm, or click) on the key's or the
button's box, then the new key or the new button; <kbd>Esc</kbd> cancels (a button's box also stops by
itself after five seconds with nothing pressed), and <kbd>Delete</kbd> on a box puts that
control's defaults back. **…** opens the control's own page: its two keys, its two buttons, its **Toggle**, **Clear** (it
then has none) and **Reset** (its defaults). **Reset to defaults** at the Controls page's end restores every control; both
ask first. If a new binding is already in use, the menu names the input and the control that has it, and asks: Rebind
removes the old assignment and applies the new one. A control's **Toggle** makes the button stay
held from one press to the next (off by default).

**Mouse in the game's menus (Windows):** while you play with the keyboard and mouse, the title screen, the save and load
lists, the inventory, the System tab, Options, shops, the answers in a dialogue and the game's dialogs let the mouse go and
show a pointer. Point at an entry and the game selects it; left click chooses it (A), right click goes back (B), middle
click is Y (sorting, for example: Y's own key, the left button, is taken there), and the wheel moves through the list. Click a
tab of the inventory to open it; everywhere else tabs and pages turn with the keys (<kbd>Q</kbd> and <kbd>R</kbd>), and <kbd>Z</kbd> is ZL there. On the **map** the
mouse moves the map's cursor, left click is A, right click B, and the wheel zooms. With a D-pad quick list held open, the
wheel steps through it; in the Purah Pad's camera it zooms. With <kbd>Q</kbd> held for the ability wheel, the mouse points
at an ability. After you use a controller the menus are the controller's again, with no pointer, until the mouse moves. The
row **Mouse in the game's menus** turns all of it off. In the inventory and on the map the button pictures show the mouse's
buttons as they are there. In a **dialogue box** the mouse's buttons stay the ones of the
Controls page, unless **Mouse clicks in dialogue** is on: left click then goes on to the next line (B) and right click is A.

**Rumble:** a Switch Pro Controller plays the game's HD rumble as the console does. A third-party pad in Switch mode that
turns it into weak rumble or none gets the plain motor rumble with the line `HOS_HD_RUMBLE=0` in
[`totk_ns2e_env.txt`](advanced.md#switches-totk_ns2e_envtxt).

**Motion for a controller without its own (XInput):** Windows gives a controller in Xbox (XInput) mode no gyroscope. If the
controller has a Nintendo (Switch) or PlayStation mode, use that: on a cable, an 8BitDo Ultimate 2's gyroscope works in its
Nintendo mode and a GameSir Cyclone 2's in its PlayStation mode. If another
program or a phone app sends its motion over DSU (also called Cemuhook), turn on **Motion from a DSU server** on the Motion
page. The address is 127.0.0.1:26760 for a program on this PC; for a phone, type the address its app shows. The line under
the row says whether the server answers. The buttons and the vibration stay with the controller, and a connected controller
that has a gyroscope of its own is used before the server.

**Flydigi Apex 6 and Apex 6 Pro:** on Windows the game can read the controller's own gyroscope, with no other program. In
Flydigi Space Station turn on **Allow third-party apps to take over mappings**, and update the controller's firmware there:
with older firmware up and down are swapped with left and right. The game then takes the whole controller and sends it the
rumble itself, so Flydigi's X-Haptics, which works from XInput, may do nothing meanwhile. To keep X-Haptics, leave that
setting off and use a DSU server, as above. Close other programs that take the controller, such as Steam.
On Linux the game uses the system's SDL3, whose support for this controller stalls up to version 3.5.2. There the controller is
read as an Xbox pad instead: buttons, sticks and vibration, without its own gyroscope.

**The Switch 2 Pro Controller over USB or Bluetooth:** the game reads it itself, with its motion
sensor and rumble. Choose its own Layout preset for its buttons and icons; its Home button opens this menu (**Controller
menu button**). Close Steam and any bridge program first: only one program can have the controller. Over Bluetooth
(a PC with Bluetooth LE), hold its **SYNC** button, the small one beside the USB port, with the game running until its
lights move: the game pairs it with this PC, and from then on any button wakes it. Don't pair it in Windows' Bluetooth
settings, which can't use it. A controller paired with a console stays the console's until you hold SYNC.

**GameCube controllers through the official adapter:** the official Wii U / Switch adapter (WUP-028) works once
Windows uses the WinUSB driver for it, the same one Dolphin asks for: in [Zadig](https://zadig.akeo.ie/), choose
**Options → List All Devices**, pick **WUP-028**, choose **WinUSB** and press **Replace Driver**. Each controller in its
four ports is a pad of its own; A, B, X and Y are the game's A, B, X and Y, Start is Plus, Z is R, and the L and R
triggers are ZL and ZR. The controller has no L or Minus button: bind those to another input on the Controls page. A
wired controller rumbles when the adapter's second (grey) plug is in too. Close Dolphin or any program that reads the
adapter first: only one program can have it.

A third-party adapter with a **PC** mode also works in that mode, with no driver to change: A, B, X and Y are the game's
A, B, X and Y there too. If you had rebound them to work around a version where they weren't, use **Reset to defaults** on
the Controls page.

**NFC tags:** where the game asks for an amiibo, the menu's **NFC** tab gives it one. The tags are dumps of figures you own
(`.bin`, or a Flipper Zero's `.nfc`): put the files in `%LOCALAPPDATA%\TotK NS2E\nfc`. Choose one in **NFC tag**: it is
held to the reader at once and stays there until you choose another, press **Remove tag** or close the game. **Tap tag**
holds the chosen one there again. A real figure held on a Switch 2 Pro Controller over USB is read too, and **Scan tag on
controller** saves it as a file. No tag is ever written.

<details>
<summary>Writing the controls in your settings file yourself</summary>

With the game closed, your profile's `settings/settings.toml` keeps the controls you changed under `[lines]`:

```toml
[lines]
pad_a = "0"
key_a = "69,13"
```

`pad_<button>` is a gamepad input by position: 0 bottom face button, 1 right, 2 left, 3 top, 4 Select or Back, 5 Home,
6 Start, 7 and 8 the stick presses, 9 and 10 the shoulder buttons, 11 to 14 the D-pad (up, down, left, right), 15 and
16 the triggers, -1 none. `key_<button>` is one or two
[Windows key codes](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes) in decimal (69 is
<kbd>E</kbd>, 13 <kbd>Enter</kbd>), 0 none; the mouse's buttons are 1 (left), 2 (right), 4 (middle), 5 and 6 (side
buttons). The buttons are `a` `b` `x` `y` `l` `r` `zl` `zr` `plus` `minus` `ls` `rs` `left` `up` `right` `down`; for
keys only, the left stick's and the camera's directions: `move_up` `move_down` `move_left` `move_right` `cam_up`
`cam_down` `cam_left` `cam_right`. A button the file leaves out keeps its default. A `toggle_<button>` line set to 1 turns
that button's Toggle on (not for `plus`, `minus` or the stick directions).

</details>

**Name a horse** at a stable in the window that opens over the game. Type with the keyboard (<kbd>Enter</kbd> takes the
name, <kbd>Esc</kbd> cancels), click its keys with the mouse, or use a controller alone: the D-pad or the left stick moves,
A types, B deletes, L is Shift and Plus takes the name. A name has at most 9 characters and none of `@`, `%` and `\`.

## Change one thing at a time

When something looks or runs wrong, change a single setting and compare the same place in the game. To report a
performance problem, follow [Report slow performance](performance-report.md).
