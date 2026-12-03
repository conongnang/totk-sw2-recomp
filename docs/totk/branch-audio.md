# Branch fix/audio: TotK's audio effects

What this branch did, what the runs showed and what is left. (progress.md is left to the merge.)

## What TotK asked for and the host lacked

Before the branch, the host stubbed 65 of TotK's `nn::audio` imports, all effect calls of the audio toolkit
(`notes-host-plan.md` section 10): the light limiter family, the delay, the standard reverb (not I3DL2), the biquad filter
effect, the buffer mixer, `RemoveI3dl2Reverb`, the voice biquad with `TBiquadFilterParameter<short>` and
`SetDeviceOutputVolumeAutoTuneModeEnabled`. A stub returns 0 and writes no handle. In the opening (run `base`, the build
before the branch) the game reached 11 of them, each logged once as `[a64] unimplemented import`:
`SetDeviceOutputVolumeAutoTuneModeEnabled`, `SetVoiceBiquadFilterParameter(..., TBiquadFilterParameter<short>)`, and
`AddLightLimiter` (on the final mix), `SetLightLimiterProcessingMode`, `SetLightLimiterInputOutput`,
`Get/SetLightLimiterLookAheadTime`, `SetLightLimiterAttackTime`, `SetLightLimiterReleaseTime`,
`GetLightLimiterInputOutput`, `RemoveLightLimiter`. The voice filters were dropped (the sound dry), and the limiter
setters the host did have (`SetLightLimiterThreshold`, `InputGain`, `OutputGain`, `Enabled`) drove a crude limiter on the
final output with fixed attack and release.

## What the branch does

- `host/audio_effects.c`, `audio_effects.h`: the DSP of TotK Recomp's `runtime/audio_effects.c` (delay, standard reverb)
  and of the limiter, biquad and buffer mixer in its `runtime/audio_mixer.c` (MIT, Copyright (c) 2026 Valiantsin Dzerakh,
  after MacNativeGames and Ryujinx.Audio; notices in the file, a paragraph in `host/PROVENANCE.md`). Parameters are the
  renderer's wire structs, samples normalised floats as in `nn_audio.c`'s mixes. Changes against TotK Recomp: no fatal
  on parameters out of range (the effect passes through), the limiter as a DSP object, the reverb's fifth late mode
  (the SDK's setter takes 0 to 4; Ryujinx gives it the hall's times), NaN and denormal guards in the feedback lines.
- `host/nn_audio.c`, "the SDK's other effects" (the mixer's side) and "other effects" (the API): all 65 imports are HLE
  functions (the build now says 644 HLE, 77 OS-facing imports stubbed; before 579 and 142). Each effect keeps the wire
  parameters the Switch 2 SDK's setters write. They were read from TotK's own sdk module (`longshot-builder dev disasm`
  on the image; the SDK's code sits there unused, the host stands in for it):
  - every effect: the internal parameter struct is the wire struct at +32; `Set*InputOutput` copies at most
    min(channel max, 6) (buffer mixer 24) entries and sets status 0; `Set*Enabled` sets status to 0 when enabling, 1 when
    disabling; `Remove*` returns the work buffer `Add*` was given and clears the handle; `Is*Removable` is "not enabled"
    (the SDK also waits for the renderer's out state).
  - light limiter: `AddLightLimiter(config, type, buffer, size, mix, TimeSpan lookAheadMax, int channels)` zeroes the
    parameters, sample rate the mix's, `lookahead_max` = ns / 1000 (us), `delay_max` = max(1, (int)(us / 1e6 x rate)),
    `delay_min` 1, attack 0, release 1.0, threshold and gains 0, statistics reset, enabled. Attack and release times
    store us and the coefficient 1 - expf(-1 / rate / (us / 1e6)), 1.0 for under 1 us, status untouched (the renderer
    reads this effect's parameters every frame, so the host's limiter takes them at every update). Look-ahead: status 0,
    `delay_min` from the time as above. Threshold, input gain, output gain: floats, status untouched. Processing mode: a
    byte; in the SDK's DSP (`ApplyLightLimiterEffect`) mode 1 only skips the Newton refinement of the reciprocal it
    divides by, so it makes no difference here.
  - delay: `AddDelay(..., TimeSpan delayMax, int channels)`: `delay_max` = ns / 1e6 (ms), sample rate rate << 14, out and
    dry gains 16384, the rest 0. `SetDelayTime`: ms, status 0. Gains (in, dry, feedback, spread, low-pass): Q14 by
    `fcvtzs #14`, status at most 1.
  - standard reverb: `AddReverb(..., int channels)`: sample rate (rate / 1000) << 14, early mode 4, late mode 0, decay and
    high-frequency decay 1638 (0.1), dry 16384, the rest 0. Gains Q14; pre-delay ms Q14 (from whole us); decay s Q14
    (from whole ms); modes 0..4; status at most 1.
  - biquad filter: `TBiquadFilterParameter<short>` (bool @0, int16 numerator[3] @2, denominator[2] @8) to floats x 2^-14;
    the parameter's enable is the effect's; status stays 0 if it was, else 0 when it turns on from off, else 1.
  - buffer mixer: input[24], output[24], volume[24], count; no status.
  - the voice biquad `TBiquadFilterParameter<short>` has `BiquadFilterParameter`'s layout and Q14 (the SDK converts it to
    its float filter the same way): its HLE calls the existing one.
  - `SetDeviceOutputVolumeAutoTuneModeEnabled`: a system service call on the console (its speaker volume curve); here a
    no-op with one log line.
  `RequestUpdateAudioRenderer` hands the game's parameters to the mixer (`fx_commit`: status 0 rebuilds the DSP state,
  1 updates it, then 2); the mixer runs each effect on its mix's buffers in the order the effects were added, among the
  I3DL2 reverbs and Aux (`effects_frame`). The reverb's 5.1 is mapped L R C LFE BL BR to its DSP's order, as TotK Recomp
  does from REV11 on. An effect on a released mix goes at the next update (mixes carry a serial now). A disabled effect
  copies input to output; the buffer mixer then adds nothing.
- OoT: an effect call on an object without the host's handle keeps the old answers (the light limiter's setters drive
  the old final-output limiter, `Is*Removable` 1), so a game that never calls `Add*` runs exactly as before. Which of
  these calls OoT makes is not known here (its `.nx` dump is not a `.nup` the builder reads); if it calls one of the
  newly implemented `Add*`, it now gets the effect.
- Switches (`gpu/vk/switches.def`): `HOS_AUDIO_LEVEL=1` logs every 5 s the game's mix level (RMS and peak, 1.0 full
  scale, and dBFS; samples over full scale before the clamp) and each effect's frames (and the limiter's smallest gain);
  `HOS_AUDIO_NO_EFFECTS=1` passes the new effects through. Effect creation, removal and the first DSP setup are logged
  without a switch (`audio: light limiter 0 added to mix 0 (lr ...)`, `audio: light limiter 0 processing on mix 0: ...`).
- Tests: `tests/test_audio_effects.py` (new) drives the real HLEs and mixer pass with synthetic signals: the limiter's SDK
  parameters, nothing before the update, the look-ahead delay (96 samples for 2 ms), a 1.0 input held at the 0.5
  threshold, released below it; the delay's impulse back at exactly 480 samples for 10 ms; the reverb rings and decays;
  biquad and buffer mixer gains; removal and a released mix. `test_audio_aux.py` and `test_audio_biquad.py` now link
  `host/audio_effects.c` (the mixer's effect pass calls it). With llvm-mingw's clang:
  `python -I -B tests/test_audio_effects.py --cc tools\llvm-mingw\bin\clang.exe`. All audio tests pass;
  `test_switch_table.py` fails at its last step (`switches.h's find() or report()`) on main too, its table check passes.

## Runs

All 120 s, `HOS_AUDIO_MUTE=1`, `HOS_AUDIO_TRACE=1`, `HOS_AUDIO_STATS=1`, `HOS_AUDIO_LEVEL=1`, stereo output. The game is
sandboxed: a `HOS_AUDIO_DUMP` file must be in a folder it may write (`work\user\logs\`), else none is written.

- `base` (the build before the branch, opening with no save): the 11 stubbed imports above logged once each.
- `fx1`, `fx2` (the branch, opening with no save): no `unimplemented import` line at all. At boot TotK adds its light
  limiter to the final mix and sets it: 6 channels (the sink's), threshold 0.708 (-3 dBFS), input and output gain 1,
  attack 0 (instant), release 2 ms, look-ahead 4 samples (0.1 ms) of at most 9 (0.2 ms), processing mode 1. The game
  makes the times (calls at `0x80b143c4` to `0x80b14400`) as TimeSpan = (int)(ms x 1000) x 1000 from floats in its
  data. The mixer created and ran it (`audio: light limiter 0 processing on mix 0: ...`; run `fx3`: `removed after 7
  frames processed`, 35 ms of the boot's silence, the audio thread's updates being sparse then). At the first present the game
  disables it and removes it (`limiter off (lr 0x80c0dbc8)`, `light limiter 0 removed (lr 0x80c0dd3c)`): its audio
  framework's generic effect detach (`0x80c0db40`, reached from slot 0x50 of the vtable at `0x83a790f8`, a deferred
  command) checks `IsEnabled`, disables, checks `IsRemovable`, removes. The base run shows the same disable and remove
  calls (to the stubs then), so the effect calls' answers do not decide it. No delay, standard reverb, biquad
  filter effect or buffer mixer was added in the opening; the voice biquads were set (one-pole low passes, b0 0.20-0.34)
  and now filter the voices (before, they were dropped).
- Level of the opening (`fx1`, the dump `work\user\logs\audio-fx1.wav` measured in 10 s windows, and the 5 s log lines):
  RMS -28 to -44 dBFS, peaks -7.0 to -25 dBFS, 0 samples clipped in 118 s; not silent from the first seconds of the
  cutscene on. `fx2` the same (peak -7.0 dBFS, 0 clipped).
- `fx3` (90 s, the build with the removal's frame count): the same, 0 stub lines, the same levels (peak -7.0 dBFS, 0
  clipped).
- `save1` (the test save, `work\saves\totk-current` copied in first, `HOS_INPUT_SCRIPT` pressing A on the title from 15 s
  to 50 s): the save loads and the world draws from about 1,700 presents on (4,300 draws and 870 passes a frame, 60 fps,
  to the end of the run). The same limiter added at boot and removed at the first present; no other effect added in the
  world; voice biquads set. Level from the world's start: RMS -37 to -41 dBFS, peaks -22.5 to -24 dBFS, 0 clipped (the
  dump `audio-save1.wav`, 119 s).
- `save2` (the same, then PLUS at 45 s, B, MINUS at 56 s, B, two jumps with ZR held in the air, walking, PLUS at 92 s, B;
  no screenshots, so whether each press opened what it should is not seen): still no effect added after the limiter's
  removal. The presses' sounds raise the peaks to -15 to -17 dBFS; RMS -36 to -45 dBFS; 0 clipped.

## When TotK adds the other effects

The delay, standard reverb, biquad filter and buffer mixer are built from TotK's sound data, by name: the game's effect
builder (a visitor whose vtable is at `0x83ad6578`; its slots `+0x18` to `+0x60` make biquad filters, `+0x68` a buffer
mixer, `+0x70` a delay, `+0xa0` a reverb, `0x810b48bc` and on) reads presets with keys such as `DspBiquadFilter`,
`DspDelay`, `DelayTimeMax`, `FeedbackGain`, `ChannelSpread`, `LowPassAmount`, `EarlyMode`, `LateMode`, `Coloration`,
`HighFrequencyDecayRatio`, `CutoffLow`, and attaches them through the toolkit's wrappers (`0x829a21d4` buffer mixer,
`0x829a25e8` delay, `0x829a2d34` reverb, `0x829a30c8` biquad, `0x829a31ec` limiter). None was attached in the opening or
at the test save's spot; which scenes or states use them is open (a later run in caves, the Depths, menus or slow
motion would tell). Their calls, parameters and DSP are checked by `tests/test_audio_effects.py` meanwhile.

## What is left

- See a delay, standard reverb, biquad filter effect or buffer mixer in a run: find the scene or state whose sound data
  attaches one (the builder above; a breakpoint-free way is a run with `HOS_AUDIO_TRACE=1` through more of the game, the
  `added to mix` lines carry the caller), then compare `HOS_AUDIO_NO_EFFECTS=1` against it by ear and by the level line.
- The light limiter's statistics (`GetLightLimiterChannelStatistics`) and the effects' float biquad parameter
  (`SetBiquadFilterParameter(..., TBiquadFilterParameter<float>)`) are not TotK imports and are not implemented.
- Why TotK removes its limiter at the first present is not traced past its audio framework's deferred detach command;
  nothing in the effect calls changes it (the stubbed build did the same).
- OoT: not run on this branch (no OoT game folder here). Its behaviour changes only if it calls one of the newly
  implemented `Add*` functions.
