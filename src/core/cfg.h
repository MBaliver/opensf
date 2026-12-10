/* External runtime configuration: framerate, camera smoothing, audio, i18n, UI layout. */
#ifndef SF_CFG_H
#define SF_CFG_H

#include "ui_layout.h"

typedef struct {
    int target_fps;       /* 0 = VSync, >0 = explicit FPS cap (e.g. 60, 120, 144, 240) */
    double camera_smooth; /* camera damping factor (<=0 = instant snap, default 12.0) */
    float bgm_vol;        /* 0.0 .. 1.0 (default 0.45) */
    float sfx_vol;        /* 0.0 .. 1.0 (default 0.75) */
    char lang_file[256];  /* optional path to i18n text file */
    sf_ui_layout ui;      /* configurable HUD/menu slots */
} sf_cfg;

void sf_cfg_defaults(sf_cfg *c);
/* Loads settings from a key=value config file, overriding defaults.
 * Returns 0 on success, -1 if file cannot be read. */
int sf_cfg_load(sf_cfg *c, const char *path);

#endif
