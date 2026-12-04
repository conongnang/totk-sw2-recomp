/* host/totk_layout.c's edits over a made-up layout archive (tests/test_totk_layout.py): a SARC of three BFLYT layouts
   and no animation, edited for a 21:9 and a 16:10 picture. No game file. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "totk_layout.inc"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed = 1; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8); }
static void w32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

/* A BFLYT of panes (name, x, scale_x, scale_y, w), each a pan1 section of 84 bytes */
typedef struct { const char *name; float x, y, sx, sy, w; } Pane;
static size_t bflyt(uint8_t *out, const Pane *p, int n) {
    memset(out, 0, 0x14 + (size_t)n * 84);
    memcpy(out, "FLYT", 4);
    w16(out + 6, 0x14), w16(out + 0x10, (uint32_t)n);
    for (int i = 0; i < n; i++) {
        uint8_t *s = out + 0x14 + (size_t)i * 84;
        memcpy(s, "pan1", 4), w32(s + 4, 84);
        strncpy((char *)s + 12, p[i].name, 23);
        wrf(s + F_X, p[i].x), wrf(s + F_Y, p[i].y), wrf(s + F_SX, p[i].sx), wrf(s + F_SY, p[i].sy), wrf(s + F_W, p[i].w);
    }
    return 0x14 + (size_t)n * 84;
}

static uint8_t buf[1 << 16];
static size_t lay_lo[3];
static const char *const NAMES[3] = {"blyt/PlayerStatus_00.bflyt", "blyt/AppMenuBG_00.bflyt", "blyt/LoadingFade_00.bflyt"};

/* The archive: SARC header, SFAT of 3 nodes, SFNT, then the layouts */
static size_t archive(void) {
    memset(buf, 0, sizeof buf);
    const Pane status[] = {{"RootPane", 0, 0, 1, 1, 1920}, {"N_HeartPos_00", 0, 0, 1, 1, 100},
                           {"Pa_CompanionLife_00", -840, 0, 1, 1, 100}, {"N_HeartGaugeTargetLT_00", 12, 0, 1, 1, 100}};
    const Pane bg[] = {{"RootPane", 0, 0, 1, 1, 1920}};
    const Pane load[] = {{"RootPane", 0, 0, 1, 1, 1920}, {"N_Logo_00", 0, 0, 1, 1, 10}, {"P_BG_00", 0, 0, 1, 1, 10}};
    size_t pos = 0x14;
    memcpy(buf, "SARC", 4), w16(buf + 4, 0x14), buf[6] = 0xff, buf[7] = 0xfe;
    memcpy(buf + pos, "SFAT", 4), w16(buf + pos + 4, 12), w16(buf + pos + 6, 3);
    const size_t nodes = pos + 12;
    size_t names = nodes + 3 * 16;
    memcpy(buf + names, "SFNT", 4), w16(buf + names + 4, 8);
    size_t np = names + 8;
    uint32_t name_off[3];
    for (int i = 0; i < 3; i++) {
        name_off[i] = (uint32_t)((np - (names + 8)) / 4);
        strcpy((char *)buf + np, NAMES[i]);
        np += (strlen(NAMES[i]) + 4) & ~(size_t)3;
    }
    const size_t start = (np + 0xff) & ~(size_t)0xff;
    size_t at = start;
    const Pane *panes[3] = {status, bg, load};
    const int counts[3] = {4, 1, 3};
    for (int i = 0; i < 3; i++) {
        const size_t n = bflyt(buf + at, panes[i], counts[i]);
        w32(buf + nodes + 16 * (size_t)i + 4, 0x01000000 | name_off[i]);
        w32(buf + nodes + 16 * (size_t)i + 8, (uint32_t)(at - start)), w32(buf + nodes + 16 * (size_t)i + 12, (uint32_t)(at - start + n));
        lay_lo[i] = at;
        at += (n + 7) & ~(size_t)7;
    }
    w32(buf + 8, (uint32_t)at), w32(buf + 12, (uint32_t)start);
    return at;
}

static float field(int layout, int pane, int f) { return rdf(buf + lay_lo[layout] + 0x14 + (size_t)pane * 84 + f); }

int main(void) {
    /* 21:9 (3440x1440): every root but the full-screen background's scaled to 16:9 on x, the HUD out to the edges */
    Archive a = {buf, archive(), NULL, 0};
    CHECK(sarc_open(&a) && a.count == 3, "the archive opens");
    Report r = {0};
    const double ratio = 3440.0 / 1440.0, k = SIXTEEN_NINE / ratio, w = 960 * (1 / k - 1);
    apply(&a, ratio, 0, &r);
    CHECK(fabs(field(0, 0, F_SX) - k) < 1e-5, "PlayerStatus_00's root scale x %g, not %g", field(0, 0, F_SX), k);
    CHECK(field(0, 0, F_SY) == 1, "its scale y kept");
    CHECK(field(1, 0, F_SX) == 1, "AppMenuBG_00 (kept whole) keeps scale 1: %g", field(1, 0, F_SX));
    CHECK(fabs(field(0, 1, F_X) + w) < 1e-3, "the hearts at the left edge: x %g, not %g", field(0, 1, F_X), -w);
    CHECK(fabs(field(0, 2, F_X) + (840 + w)) < 1e-3, "the companion's life moved: %g", field(0, 2, F_X));
    CHECK(field(0, 3, F_X) == 12, "a pane whose value is not the shipped one (-576) is left: %g", field(0, 3, F_X));
    CHECK(fabs(field(2, 1, F_X) - w) < 1e-3, "the loading screen's logo at the right edge: %g", field(2, 1, F_X));
    CHECK(fabs(field(2, 2, F_SX) - 1 / k) < 1e-4, "the loading screen's background stretched back: %g", field(2, 2, F_SX));
    CHECK(r.written >= 6 && r.skipped > 0, "written %d, skipped %d", r.written, r.skipped);
    free(a.m);

    /* the HUD in the middle 16:9 (HOS_TOTK_HUD_WIDTH=16:9): the hearts stay */
    a = (Archive){buf, archive(), NULL, 0};
    sarc_open(&a);
    memset(&r, 0, sizeof r);
    apply(&a, ratio, SIXTEEN_NINE, &r);
    CHECK(field(0, 1, F_X) == 0, "the hearts kept in the middle 16:9: %g", field(0, 1, F_X));
    free(a.m);

    /* 16:10 (2560x1600): roots scaled on y, the status at the top edge */
    a = (Archive){buf, archive(), NULL, 0};
    sarc_open(&a);
    memset(&r, 0, sizeof r);
    const double tall = 1.6, kt = tall / SIXTEEN_NINE;
    apply(&a, tall, 0, &r);
    CHECK(fabs(field(0, 0, F_SY) - kt) < 1e-5 && field(0, 0, F_SX) == 1, "16:10: root scale y %g", field(0, 0, F_SY));
    CHECK(fabs(field(0, 0, F_Y) - 540 * (1 - kt)) < 1e-3, "16:10: the status at the top edge: y %g", field(0, 0, F_Y));
    free(a.m);

    /* a broken archive is refused */
    a = (Archive){buf, 16, NULL, 0};
    CHECK(!sarc_open(&a), "a short archive is not opened");
    free(a.m);
    if (!failed) printf("totk_layout: ok\n");
    return failed;
}
