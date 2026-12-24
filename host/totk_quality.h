/* (totk) TotK's quality settings: the sun shadow map size, the cascade range, the grass range and the lightning above
   60 fps (host/totk_quality.c, fix/shadowq), and the steady detail (fix/quality). */
#ifndef HOS_TOTK_QUALITY_H
#define HOS_TOTK_QUALITY_H
#include <stdint.h>

typedef struct {
    uint32_t shadow;    /* fixed sun shadow map side, 0 the game's */
    int shadow_range;   /* percent of the game's cascade distances */
    int grass_range;    /* percent of the game's grass distance */
    int lightning;      /* the lightning chances scaled above 60 fps */
    int lod_steady;     /* the graphics settings setup's load-dependent lowering skipped (Steady detail, fix/quality) */
} TotkQuality;

/* The settings at the start (read once; the rules' values stored with them) */
const TotkQuality *hos_totk_quality(void);
/* At each present that steps the game: the frame's real time in 60 Hz vsyncs (0: the game's own step) */
void hos_totk_lightning_step(float vsyncs);
/* KiB the dynamic texture heap needs for a fixed sun shadow map of n texels; the grass heap of kib at pct percent */
uint32_t hos_totk_shadow_heap_kib(uint32_t n);
uint32_t hos_totk_grass_heap_kib(uint32_t kib, int pct);
/* The near grass map's size, in percent, at a Grass distance of pct percent: as far as the blades reach */
int hos_totk_grass_blades_pct(int pct);
#endif
