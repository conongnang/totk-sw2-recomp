/* (totk, #38) Motion from a DSU (Cemuhook UDP) server, for a pad without motion sensors of its own: the builder asks the
   server (build_core::dsu) and host/pad_sdl.c takes its reading from game_builder_motion_server. Pure (no I/O):
   tests/test_dsu.py compiles it as it is. */
#pragma once

/* how the server is doing: game_builder_motion_server's answers, then the last by motion_server_say */
enum {
    MOTION_SERVER_OFF,
    MOTION_SERVER_SILENT,       /* no answer */
    MOTION_SERVER_NO_MOTION,    /* it answers without motion */
    MOTION_SERVER_MOTION,
    MOTION_SERVER_BAD_ADDRESS,
    MOTION_SERVER_NOT_NEEDED    /* its motion is there, a controller's own is read */
};

/* the reading's place among the controllers read by the builder (host/hid_imu.h's families and serials) */
#define MOTION_SERVER_FAMILY 3
#define MOTION_SERVER_SERIAL 0x80000000u

/* Whether its reading is the game's: only while no controller has motion of its own (pad: one SDL reads the sensors of;
   hid_ok: one the builder reads beside Steam Input) */
static inline int motion_server_read(int state, int pad, int hid_ok) {
    return state == MOTION_SERVER_MOTION && !pad && !hid_ok;
}

/* What the menu is told, over the gyroscope's own status (hos_sdl_gyro_status: 0 to 2, times 1; this times 16) */
static inline int motion_server_say(int state, int read) {
    return 16 * (state == MOTION_SERVER_MOTION && !read ? MOTION_SERVER_NOT_NEEDED : state);
}
