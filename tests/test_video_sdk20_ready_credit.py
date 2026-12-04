"""An SDK 20 decoder's submission-ready event gives the movie shim one input buffer per signal (host/nn_video.c, credit mode).

TotK's movie shim (subsdk0 multimedia_compat_nx) plays its movies through the Switch 1 movie:: API. Its decoder adapter
thread (DecoderAdapterImpl<VideoDecoder>::ExecuteDecoderAdapterThreadBody) waits on the decoder's submission-ready event;
each wake clears the event and adds one to the count of input buffers the player may take, and tells the player only once
the decoder is started. movie::VideoDecoder::DecodeAsync clears the event again right before each submission. The event
was signalled when it was made (before Start) and again only when a full decoder got room back: the one wake came before
Start, the clears were never followed by another signal, and the player never got an input buffer (no submission at all,
the memory movie's loading screen stayed).

The decoder's code (the rule, input_room with credit_due, dec_submit, dec_start, dec_flush, dec_acquire, the ready event)
is cut from the source, with test_video_input_limit.py's stand-ins (a libavcodec that holds seven pictures back), and
driven by a model of the shim: the adapter wakes on the event (clear, count + 1, the player told once started), the player
takes an input buffer while the count is above 0 (DecodeAsync: clear, submit), then takes one picture and gives it back,
one frame each 60th of a second. Checked:

- with the decoder started after the event is made (the shim's order), a 600-picture movie is all submitted and every
  picture taken, in order, none refused (the shim's player never submits into a full decoder) and the count of input
  buffers never runs away (at most 2 ahead);
- started before the event is asked for: the same;
- a Flush in the middle of the movie (a seek, a loop): the player gets an input buffer again and the movie goes on;
- the shim takes pictures ahead of their time and then stalls: every picture is handed out once, in order (no
  catch-up skipping, no picture held back and shown again);
- a Stop: no credit until the next Start; none once the stream's end is in, until a Flush (the reader submitted the
  end again for each credit);
- a submission past the input limit is taken, never refused (the shim drops a sample whose submission fails), and no
  credit is given while the decoder is that full;
- an SDK 22 decoder (not credit mode) keeps the old rule: its event set while there is room.

python -I -B tests/test_video_sdk20_ready_credit.py [--cxx clang++]
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_video_input_limit as base  # noqa: E402  (its harness: the stand-ins, block, through)

ROOT = Path(__file__).resolve().parents[1]
RUN_ALL_ARGS = ["--cxx", "{cxx}"]

MAIN = r"""
static int bad;
static void check(int ok, const char *what) { if (!ok) { printf("FAIL: %s\n", what); bad = 1; } }
#define FRAME_NS 16666667
static uint8_t data[16];
static uint64_t submit(int64_t pts, int last) {
    static uint64_t id;
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[0] = (uint64_t)(uintptr_t)&id, c.x[1] = 1, c.x[2] = (uint64_t)(uintptr_t)data, c.x[3] = sizeof data;
    c.x[4] = (uint64_t)pts, c.x[5] = (uint64_t)last;
    dec_submit(&c);
    return c.x[0];
}
static uint32_t slot;
static uint64_t acquire(void) {
    static uint64_t sync;
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[0] = (uint64_t)(uintptr_t)&slot, c.x[1] = (uint64_t)(uintptr_t)&sync, c.x[2] = 1;
    dec_acquire(&c);
    return c.x[0];
}
static void release(uint32_t i) {
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[0] = 1, c.x[1] = i;
    dec_release(&c);
}
static uint64_t ready(void) { return ready_event_for(1); }
static void start(void) {
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[0] = 1;
    dec_start(&c);
}
static void flush(const char *what) {
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[0] = 1;
    dec_flush(&c, what);
}
static void fresh(int credit_mode) {
    pending_free(&dec);
    for (int i = 0; i < dec.qn; i++) picture_free(&dec.queue[(dec.qhead + i) % MAX_QUEUE]);
    memset(&dec, 0, sizeof dec);
    dec.ctx = &context, dec.slots[0] = 2;
    SET_CREDIT_MODE(credit_mode);
    if (!pool.nv12) pool.w = pool.h = 4, pool.count = 1, pool.nv12 = (uint8_t *)calloc(1, 4 * 4 * 3 / 2);
    nheld = out_pts_n = sleeps = 0;
}

/* the shim's decoder adapter thread: woken by the set event, it clears it and counts one more input buffer; the player
   hears of it only once the adapter's state is started */
static int count, told, adapter_started, most_count;
static uint64_t event;
static void adapter(void) {
    while (event && event_state[event]) {
        event_state[event] = 0;   /* (ClearSystemEvent at subsdk0 0x83c5a690) */
        count++;
        if (count > most_count) most_count = count;
        if (adapter_started) told = 1;
    }
}
/* the player: takes input buffers while the adapter has some and it was told, submits each (DecodeAsync clears the
   event first), then takes one picture and gives the buffer back */
static int next, refused, taken, out_of_order;
static int64_t last_pts;
static void frame(int pictures) {
    adapter();
    while (told && count > 0 && next < pictures) {
        count--;
        event_state[event] = 0;   /* (DecodeAsync's ClearSystemEvent, subsdk0 0x83c6b058) */
        const uint64_t r = submit((int64_t)next * FRAME_NS, next == pictures - 1);
        if (r == RESULT_INPUT_FULL) { refused++; break; }
        next++;
        adapter();
    }
    if (acquire() == 0) {
        if (dec.last_pts != last_pts) {
            if (dec.last_pts < last_pts) out_of_order++;
            taken++;
            last_pts = dec.last_pts;
        }
        release(slot);
    }
    adapter();
    clock_ns += FRAME_NS;
}
static void play_from(int pictures, int frames) {
    for (int f = 0; f < frames && !(dec.eos && !dec.qn && taken); f++) frame(pictures);
}
static void begin(int start_first) {
    fresh(1);
    count = told = most_count = next = refused = taken = out_of_order = 0, last_pts = -1;
    adapter_started = 0, event = 0;
    if (start_first) start(), adapter_started = 1;
    event = ready();   /* (VideoDecoder::Initialize asks for it; the adapter's holder links it) */
    adapter();
    if (!start_first) start(), adapter_started = 1;
    adapter();
}
int main(void) {
    /* the shim's order: event, then Start */
    begin(0);
    play_from(600, 2000);
    check(next == 600, "every submission made: the player got an input buffer for each picture");
    check(taken == 600 && out_of_order == 0 && dec.eos, "every picture taken, in order, to the movie's end");
    check(refused == 0 && dec.refused == 0, "no submission into a full decoder");
    check(most_count <= 2, "the input buffers counted never run ahead of the decoder");
    /* the end is in: no more credits (the shim's reader would submit the end again for each) */
    for (int k = 0; k < 10; k++) frame(600);
    adapter();
    check(count == 0 && dec.submits == 600, "after the stream's end no credit: the end submitted once");

    /* Start before the event is asked for */
    begin(1);
    play_from(600, 2000);
    check(next == 600 && taken == 600 && refused == 0, "started first: the same");

    /* a Flush in the middle: the player starts over and gets an input buffer again */
    begin(0);
    play_from(300, 100);
    const int before = next;
    count = 0;   /* (the adapter's InternalFlush forgets its input buffers) */
    flush("Flush");
    adapter();
    check(count == 1 && told, "after a Flush the player is given an input buffer again");
    next = 0, taken = 0, last_pts = -1;
    play_from(300, 1000);
    check(before > 0 && next == 300 && taken == 300 && dec.eos, "and the movie plays to its end after the Flush");

    /* a Stop: nothing until the next Start */
    begin(0);
    play_from(600, 20);
    count = 0;
    flush("Stop");
    adapter();
    check(count == 0, "no input buffer after a Stop");
    start();
    adapter();
    check(count == 1, "one again at the next Start");

    /* the shim takes its pictures as its queue has room, not at their time: eight at once ahead of their time, then
       none for two seconds, then on. Every picture is handed out once, in order: none held back (shown again with an
       old pts), none skipped */
    begin(0);
    for (int k = 0; k < 40; k++) submit((int64_t)k * FRAME_NS, k == 39);
    int64_t prev = -1;
    int fresh_pictures = 0, repeats = 0;
    for (int k = 0; k < 40; k++) {
        if (acquire() != 0) break;
        if (dec.last_pts > prev) fresh_pictures++; else repeats++;
        prev = dec.last_pts;
        release(slot);
        if (k == 8) clock_ns += 2000000000;   /* (a stall after a burst of nine) */
    }
    check(fresh_pictures == 40 && repeats == 0 && dec.skipped == 0 && dec.held == 0,
          "credit mode: every picture handed out once, in order, whenever the shim asks");

    /* a submission past the limit (the shim's other reader, which drops a sample it cannot submit) is taken, never
       refused, and no credit is given while the decoder is that full */
    begin(0);
    int taken_past = 0;
    for (int k = 0; k < INPUT_LIMIT + 4; k++) taken_past += submit((int64_t)k * FRAME_NS, 0) == 0;
    check(taken_past == INPUT_LIMIT + 4 && dec.refused == 0, "credit mode: nothing refused past the limit");
    event_state[event] = 0, dec.credit_given = 0;
    submit((int64_t)(INPUT_LIMIT + 4) * FRAME_NS, 0);
    check(event_state[event] == 0, "credit mode: no credit while full");

    /* an SDK 22 decoder keeps the old rule: its event set while there is room, cleared while full */
    fresh(0);
    event = ready();
    check(event_state[event] == 1, "SDK 22: the event signalled when made");
    int n = 0;
    while (n < 1000 && submit((int64_t)n * FRAME_NS, 0) == 0) n++;
    check(n == INPUT_LIMIT && event_state[event] == 0, "SDK 22: clear once full");
    acquire();
    check(event_state[event] == 1, "SDK 22: signalled again when an Acquire made room");
    if (!bad) puts("ok");
    return bad;
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    parser.add_argument("--source", type=Path, default=ROOT / "host/nn_video.c")
    args = parser.parse_args()
    src = args.source.read_text(encoding="utf-8")
    block, through = base.block, base.through
    defines = "\n".join(re.findall(r"^#define (?:RESULT_NO_OUTPUT|RESULT_INPUT_FULL|INPUT_LIMIT|POOL_MAGIC|DEC_MAGIC|MAX_SLOTS|"
                                   r"MAX_QUEUE|SYNC_IDLE_TAG|SYNC_IDLE_MASK)\b.*$", src, re.M))
    types = "\n".join((defines,
                       through(src, "typedef struct {\n    int w, h, format, count;", "} Pool;"),
                       through(src, "typedef struct { uint8_t *rgba, *nv12;", "} Picture;"),
                       through(src, "typedef struct Pending {", "} Pending;"),
                       through(src, "typedef struct Overflow {", "} Overflow;"),
                       through(src, "typedef void (*mf_av1_picture_fn)", "int64_t pts);"),
                       through(src, "typedef struct {\n    const char *name;", "} Av1Decoder;"),
                       through(src, "typedef struct {\n    AVCodecContext *ctx;", "} Dec;")))
    credit = "static int credit_due(int started, int credit_given, int full) {" in src
    parts = [block(src, "static int input_limit(void) {"),
             block(src, "static int input_full(int pending, int queued, int limit) {")]
    if credit:
        parts.append(block(src, "static int credit_due(int started, int credit_given, int full) {"))
    parts += [block(src, "static void input_room(Dec *d) {"),
              block(src, "static void overflow_clear(Dec *d) {"),
              block(src, "static void overflow_fill(Dec *d) {"),
              block(src, "static void pending_free(Dec *d) {"),
              "static void decode_next(Dec *d);",
              block(src, "static void decode_pending(Dec *d) {"),
              block(src, "static void decode_next(Dec *d) {"),
              block(src, "static void pending_push(Dec *d, AVPacket *pkt) {"),
              block(src, "static int submit_refused(Dec *d, int last) {"),
              block(src, "static void dec_submit(Ctx *c) {"),
              block(src, "static void dec_flush(Ctx *c, const char *what) {"),
              block(src, "static void dec_acquire(Ctx *c) {"),
              block(src, "static void dec_release(Ctx *c) {"),
              through(src, "static SRWLOCK ready_lock", "static int nready_spare;"),
              block(src, "static void ready_event_give_back(uint64_t event) {"),
              block(src, "static uint64_t ready_event_new(void) {"),
              block(src, "static uint64_t ready_event_for(uint64_t obj) {")]
    # (before the fix there is no StartXDecoder of the decoder's own and no credit mode: Start did nothing, and the
    # fixture then shows the shim's player never getting an input buffer)
    if "static void dec_start(Ctx *c) {" in src:
        parts.append(block(src, "static void dec_start(Ctx *c) {"))
        set_mode = "#define SET_CREDIT_MODE(m) (dec.credit_mode = (m))"
    else:
        parts.append("static void dec_start(Ctx *c) { RET(0); }")
        set_mode = "#define SET_CREDIT_MODE(m) ((void)(m))"
    # (the SDK 20 initializations put their decoders in credit mode)
    if credit and src.count("sdk20_init(c, AV_CODEC_ID_") != 6:
        raise SystemExit("not every SDK 20 Initialize*Decoder puts its decoder in credit mode")
    harness = base.HARNESS[:base.HARNESS.index("static int bad;")]
    fixture = harness.replace("@TYPES@", types).replace("@CODE@", set_mode + "\n" + "\n".join(parts)) + MAIN
    if "hos_sync_trace_key" not in harness:
        fixture = fixture.replace("static uint64_t ids;", "static void hos_sync_trace_key(uint64_t key) { (void)key; }\nstatic uint64_t ids;", 1)
    compiler = shutil.which(args.cxx)
    if not compiler:
        raise SystemExit("C++ compiler not found: " + args.cxx)
    with tempfile.TemporaryDirectory(prefix="video-sdk20-credit-") as temporary:
        folder = Path(temporary)
        (folder / "fixture.cpp").write_text(fixture, encoding="utf-8")
        exe = folder / ("fixture.exe" if os.name == "nt" else "fixture")
        subprocess.run([compiler, "-std=c++17", "-include", base.ENV_ON_H, "-O1", "-w", str(folder / "fixture.cpp"), "-o",
                        str(exe)], check=True, timeout=120)
        env = {k: v for k, v in os.environ.items() if not k.startswith("HOS_VIDEO_")}
        result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60, env=env)
        print(result.stdout, end="")
        if result.returncode or "ok" not in result.stdout:
            raise SystemExit("an SDK 20 decoder's submission-ready event does not give the shim its input buffers")


if __name__ == "__main__":
    main()
