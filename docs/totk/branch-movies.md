# fix/movies: TotK's movies play

Branch `fix/movies` (worktree `D:\git\totk-sw2-wt\movies`), 2026-12-04. Folded into `progress.md` at the merge.

## What was wrong

TotK plays its pre-rendered movies (the Adventure Log's memories, `Event/Movie/*.webm`, VP9 1920x1080 at 30 fps with
Opus sound) through its Switch 1 `movie::` library, which the Switch 2 Edition keeps in subsdk0
(`multimedia_compat_nx`) over the SDK 20 `nn::codec` calls that `host/nn_video.c` answers. The VP9 decoder was made,
configured and started, and then never got a submission.

The chain, read from subsdk0 (addresses in the laid-out image):

- `DecoderAdapterImpl<VideoDecoder>::ExecuteDecoderAdapterThreadBody` (`0x83c5a420`, thread `VideoDecoderAdapterThread`)
  waits with `WaitAny` (`0x83c5a4b8`) on six holders. The one at adapter+0x330 holds the decoder's submission-ready
  event (`movie::VideoDecoder::GetInputReadyEvent`, `0x83c6ad08`, returns VideoDecoder impl+0x438, which is what
  `GetVp9DecoderSubmissionReadyEvent` handed out). On that wake it adds one to adapter+0x528 (the count of input
  buffers the player may take), **clears the event** (`ClearSystemEvent` at `0x83c5a690`) and signals the player's
  input event only if the adapter is started (adapter+0x208 == 2).
- `AcquireInputBufferIndex` (`0x83c5c2c0`) hands out a free input buffer only while adapter+0x528 > 0, and takes one
  off it.
- `SendInputBufferForDecode` (`0x83c5c468`) calls `movie::VideoDecoder::DecodeAsync` (`0x83c6b01c`), which **clears the
  event again** (`0x83c6b058`) and then submits (`movie::detail::SubmitDecoderInputBuffer` -> `SubmitVp9DecoderInputBuffer`).
  A result 0x79 from it is retried every 2 ms with the adapter's mutex held (`SdkCompat::RetryDecodeAsync`).

`nn_video.c` signalled the event when it was made and afterwards only when a full decoder got room back. The run
`movies-1` (with the new `HOS_VIDEO_LOG` trace of the WaitAnys over a decoder's event) showed it: the adapter woke once,
before `StartVp9Decoder`, counted one buffer without telling the player (not started yet), cleared the event, and
nothing signalled it again. The player waited for its input event for ever: no submission, the loading screen stayed.

## What changed

- `host/nn_video.c`: a decoder made through an SDK 20 `Initialize*Decoder` (`sdk20_init`; only TotK's shim uses that
  API, so no game gate is needed) is in **credit mode**: its submission-ready event is one credit for one submission.
  It is not signalled when made; `Start*Decoder` (now `dec_start`, for VP9, VP8 and AV1) gives the first credit, each
  submission spends the credit and `input_room` gives the next once there is room (`credit_due`), a refused one spends
  it too, a Flush gives one again, a Stop takes the started state away until the next Start. So the adapter's count
  stays at most one ahead and the player never submits into a full decoder (no 0x79 retry loop under the adapter's
  mutex). SDK 22 decoders keep the old rule.
- Credit mode also **never refuses a submission** (`submit_refused`): the shim's reader
  (`MediaDecoderImpl::ProcessVideoInputBufferEvent`, `0x83c7bb08`: `MediaExtractor::ReadSamples` then `DecodeAsync`)
  drops a sample whose submission fails. One lost picture (run `movies-4`: a pts gap at 7.167 s) made every picture
  after it until the next key frame fail in libavcodec ("Invalid data found when processing input": missing
  references), shown as blocks of older pictures (`movies-2`, `movies-3`).
- Credit mode turns off the **catch-up** (decoded pictures skipped to keep up with the wall clock) and the **hold**
  (the last picture handed out again while the next is ahead of the clock), both made for MKW/OoT, whose player takes
  a picture when it shows it. TotK's shim takes its pictures as its own eight-frame queue has room, ahead of their
  time, and shows each at its pts against the movie's sound: the catch-up threw away pictures it would have shown on
  time, and the hold gave it the last picture again with its old pts (`movies-2`: "the next picture is 2775 ms ahead
  of the movie's clock", seconds of a frozen picture).
- `HOS_VIDEO_LOG` diagnostics: `nn_os_sync.c` logs each WaitAny over a multi-wait that links a followed event
  (`hos_sync_trace_key`, the decoder's ready event) with its holders' states and which ended it, and the followed
  events' `ClearSystemEvent`s with their callers (outside WaitAny's `mw_lock` region, as `test_multiwait_wake` wants);
  `nn_video.c` logs libavcodec's refusals and errors with the packet's first and last bytes, and submissions out of
  order or after a gap.
- Tests: `tests/test_video_sdk20_ready_credit.py` (new; fails on main for this bug: "every submission made" and the
  rest), and the fixtures of `test_video_input_limit.py` and `test_video_worker.py` take the new pieces.

## Runs (memory recipe of progress.md, pristine `profile-totk`)

| Run | Build | What it showed |
|---|---|---|
| `movies-1` | the trace only (credit mode not on: `sdk20_init` read x0 after `dec_init_sized`'s RET) | the adapter's one WaitAny wake before Start, its clear, then nothing: no submission, the loading screen |
| `movies-2` | credit mode | submissions flow (30 a second, in step with the acquires), the decoder's pictures reach the screen with the game's subtitles; but blocky stretches, catch-up skips and seconds-long holds |
| `movies-3` | + libavcodec errors logged | "Invalid data" from a 155,001-byte packet at 1.267 s on until the next key frame; the sound plays (`HOS_AUDIO_LEVEL`: -38 dBFS before, -16 to -20 dBFS through the movie, 0 to 2 samples clipped) |
| `movies-4` | + packet bytes, pts gaps, `HOS_FS_TRACE` | a submission gap (7.200 s after 7.133 s: one sample never submitted), then the errors |
| `movies-5` | no refusals, no catch-up or hold (commit `b6e7f00a`) | **the memory "The Awakening" plays clean**: 19 shots from 3,600 to 6,840 presents, every one a whole movie picture (Link and Zelda with the torch, Zelda's face, the arm, the Demon King with the subtitle "Was that the sword that seals the darkness?...", Link's face); no libavcodec error, no gap, no refusal; picture at 103.70 s against the wall clock's 103.66 s at 3,120 acquires, 8 decoded ahead; 30 presents a second during the movie (the movie's rate), sound -17 to -29 dBFS |
| `movies-6` | same | clean again, through the end of the subtitled scene ("You, who carries that fragile sword...", "Rauru placed his faith in you...", "and that was all you could do?"); PLUS, A, B pressed during the movie did not skip it |
| `movies-7` | same, 180 s | "The Awakening" still clean at 111.7 s of movie when the run ended (the memory is longer than a run can hold) |
| `movies-8` | same, `profile-nosave` (the opening), 150 s | no decoder made: the opening has no pre-rendered movie (its `DmT_*_PreRender` event settings are the memories') |
| `movies-9` | same, memory 1 "The Master Sword's Power" (the recipe without `57:DOWN`) | clean to the stream's end (3,311 pictures, 110 s), then the reader submitted the end **3,229 times** in the run's last seconds: each submission had given it another credit |
| `movies-10` | no credit after the end (commit `fd183781`), memory 1, the recipe's times 1-2 s earlier (`21:A,24:A,27:A,44:MINUS,47:L,49:- **A second movie after the first** in one run: not run (a memory is 110 s or more, and a run is held to 180 s). The
  pieces it needs are in place: the shim finalizes its decoder at the movie's end (`movies-10`), the next decoder gets
  the given-back ready event, which credit mode clears until its Start (`ready_event_for`), and a Flush resets the
  end and the credit (`test_video_sdk20_ready_credit.py`). Check it with a run that starts the next memory right after
  the first ends (A, A on the list), with a longer cap if the orchestrator allows one.
- **Other movies**: the memories are the only pre-rendered movies reached so far; the title has no attract movie in
  the runs here (none was made in `v-title` either) and the opening has none (`movies-8`). The Zelda's-tears
  memories and the ending use the same path.
- **Sound against picture**: the picture stays within 0.04 s of the wall clock from its first picture; the shim
  shows each picture at its pts against the movie's sound (Opus, `nn::codec`'s hardware Opus decoder, already HLE), so
  lip sync should hold, but it was not checked by ear.
- During a movie the game presents at 30 a second (the movie's rate); whether the console does the same was not
  checked (the shots are smooth; `next-steps.md`'s pacing notes may care).
- The first eight `AcquireVp9DecoderOutputBuffer` calls come before Start and get "nothing decoded (idle)" handles;
  the shim reads those eight black pictures and goes on. The SDK 20 model (DKB's `runtime/ov_codec.c`) reserves the
  buffer and signals its fence when a picture is decoded into it; Longshot's model (a picture decoded first, put into
  the first free buffer at Acquire) works for TotK's shim as it is, so it was left alone.
- `HOS_VIDEO_LOG`'s WaitAny trace (`nn_os_sync.c` `hos_sync_trace_key`) is diagnostic only, off without the switch;
  it can be removed once nobody needs it.,50:DOWN,50.5:DOWN,51:DOWN,51.5:DOWN,54:RIGHT,56.5:A,59:A`), 180 s | **the movie ends and control returns**: the end submitted once, the last picture (pts 110.333 s) reported as last, then `Flush`, `Stop`, the decoder finalized, and the Memories list is back on screen (shots 6,840-7,200). The movie's report: 3,311 pictures on vp9, 2.9 ms to decode each (worst 65.5), 0 skipped, 0 held, the longest wait between two pictures 39 ms, the picture 0.036 s ahead of the clock at the end |

(The recipe's DOWN presses land on memory 2, "The Awakening", not 04 "An Unfamiliar World" as progress.md says.)

## Ruled out

- The multi-wait itself: the holder was linked and WaitAny returned it as soon as the event was set (`movies-1`).
- The decoder: FFmpeg's `vp9` (the static libavcodec of tools.lock) decodes TotK's 1080p VP9 (`movies-2`).
- The audio: the memory's sound is Opus through `nn::codec`'s hardware Opus decoder (already HLE); the level rose to
  -16 dBFS during the movie (`movies-3`, `HOS_AUDIO_LEVEL=1`).

## Left, and where to look

- **A second movie after the first** in one run: not run (a memory is 110 s or more, and a run is held to 180 s). The
  pieces it needs are in place: the shim finalizes its decoder at the movie's end (`movies-10`), the next decoder gets
  the given-back ready event, which credit mode clears until its Start (`ready_event_for`), and a Flush resets the
  end and the credit (`test_video_sdk20_ready_credit.py`). Check it with a run that starts the next memory right after
  the first ends (A, A on the list), with a longer cap if the orchestrator allows one.
- **Other movies**: the memories are the only pre-rendered movies reached so far; the title has no attract movie in
  the runs here (none was made in `v-title` either) and the opening has none (`movies-8`). The Zelda's-tears
  memories and the ending use the same path.
- **Sound against picture**: the picture stays within 0.04 s of the wall clock from its first picture; the shim
  shows each picture at its pts against the movie's sound (Opus, `nn::codec`'s hardware Opus decoder, already HLE), so
  lip sync should hold, but it was not checked by ear.
- During a movie the game presents at 30 a second (the movie's rate); whether the console does the same was not
  checked (the shots are smooth; `next-steps.md`'s pacing notes may care).
- The first eight `AcquireVp9DecoderOutputBuffer` calls come before Start and get "nothing decoded (idle)" handles;
  the shim reads those eight black pictures and goes on. The SDK 20 model (DKB's `runtime/ov_codec.c`) reserves the
  buffer and signals its fence when a picture is decoded into it; Longshot's model (a picture decoded first, put into
  the first free buffer at Acquire) works for TotK's shim as it is, so it was left alone.
- `HOS_VIDEO_LOG`'s WaitAny trace (`nn_os_sync.c` `hos_sync_trace_key`) is diagnostic only, off without the switch;
  it can be removed once nobody needs it.

## Checks and commits

`tests/run_all.py --changed main`: 25 passed, 0 failed, 1 skipped (`test_dav1d_av1`, Linux only), after `edb2c903`;
the three video fixtures again after `fd183781`. Commit `9ab152cf` alone fails `test_multiwait_wake` (the first trace
ran under `mw_lock`) and `test_video_worker` (no stand-in for the error line); `edb2c903` fixes both.

- `383c4eb5` the game-free test (fails on main's `nn_video.c`: the player never gets an input buffer)
- `9ab152cf` credit mode for SDK 20 decoders, and the `HOS_VIDEO_LOG` traces
- `b6e7f00a` no refusals, no catch-up or hold in credit mode: the movies decode clean
- `edb2c903` the trace outside WaitAny's `mw_lock` region; the worker fixture's stand-in
- `fd183781` no credit after the stream's end, until a Flush or Stop

The movie sound: the memories' audio goes through `nn::codec`'s hardware Opus decoder, already HLE
(`InitializeHardwareOpusDecoder`, `DecodeOpusInterleavedWithHardware` in the `HOS_HLE_STATS` lines while a movie
plays; the shim also has a Vorbis decoder, not seen used). The user decided on 2026-12-04 that the fork supports TotK
only: credit mode is chosen by the SDK 20 API, which only TotK's shim calls, and the SDK 22 path was left as it was and
not checked.
