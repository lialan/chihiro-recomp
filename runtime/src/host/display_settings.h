/* Display settings (display_settings.c): how the GL back end renders and
 * presents, never how the game runs. Each is an atomic word, set on the
 * main thread (menu, F10, startup) and read by the executor at a flip. */
#ifndef VC3_DISPLAY_SETTINGS_H
#define VC3_DISPLAY_SETTINGS_H

#include <stddef.h>

#define VC3_FPS_MAX   240
#define VC3_SCALE_MAX 4

void vc3_display_init(void);  /* env, else the settings file, else defaults */

/* Frames shown per second: 60 = the real ones; 120 adds one
 * motion-interpolated frame between each pair, up to VC3_FPS_MAX. */
int  vc3_fps_get(void);
void vc3_fps_set(int fps);    /* and save it to the settings file */
void vc3_fps_toggle(void);    /* 60 <-> 120 (F10, the menu's key) */

/* Internal resolution: the game's surfaces drawn at 1, 1.5, 2, 3 or 4
 * (VC3_SCALE_MAX) times their size; the window shows the result, guest
 * memory gets 1x. Kept in tenths (10, 15, 20, 30, 40); "scale=1.5". */
int   vc3_scale10_get(void);
void  vc3_scale10_set(int scale10);  /* and save it to the settings file */
float vc3_scale_getf(void);          /* 1.0 .. 4.0, for the renderers */
int   vc3_scale_get(void);           /* rounded: 1.5x counts as 2 */
void  vc3_scale_set(int scale);      /* whole steps (the Quest's menu) */

/* 16:9: the 640x480 surfaces drawn a third wider, the 3D view extended to
 * the sides (hor+), the HUD at the screen edges, movies and menus kept 4:3. */
int  vc3_wide_get(void);
void vc3_wide_set(int wide);

/* Stereo 3D (gl_backend.c): the 3D drawn once per eye, with depth. On the
 * Quest each eye sees its own; on a desktop the two are side by side. */
int  vc3_stereo_get(void);
void vc3_stereo_set(int on);

/* The light gun border (Sinden): a white frame around the picture, its
 * width in % of the picture's height (1..10; 0: none). <prefix>_GUN_BORDER,
 * else "gun_border=" in the settings file; the Display menu sets 0 or 2. */
int  vc3_gun_border_get(void);
void vc3_gun_border_set(int percent);

/* Start in fullscreen (borderless, the desktop's size): <prefix>_FULLSCREEN,
 * else "fullscreen=" in the settings file, else on. vc3_fullscreen_save
 * records the choice the Fullscreen menu item makes, for the next start. */
int  vc3_fullscreen_start(void);
void vc3_fullscreen_save(int on);

/* On/off switches: each <prefix>_<ENV> (those that have one), else "<key>"
 * in the settings file, else its default. The menus set and save them and
 * their readers look each time, so a change takes effect at once (Sound:
 * at the next start, the audio device being chosen at startup). */
enum {
    VC3_SW_AUTO_RELOAD,     /* an empty gun reloads itself (host_input.c); off */
    VC3_SW_LIGHTGUNS,       /* light guns read apart, each its player's; on */
    VC3_SW_RECOIL,          /* recoil and rumble to serial guns (gun_feedback.c); on */
    VC3_SW_GUN_NETOUT,      /* MAME network outputs (gun_feedback.c); on */
    VC3_SW_HIDE_CURSOR,     /* no mouse cursor over the game (the menus apply it); off */
    VC3_SW_CROSSHAIR,       /* each player's aim marked on the picture (host_input.c),
                             * the mouse cursor hidden over the game; on */
    VC3_SW_SOUND,           /* sound (main.c), from the next start; on */
    VC3_SW_COUNT
};
void        vc3_switches_init(void);    /* read them (vc3_display_init does) */
int         vc3_switch_get(int sw);
void        vc3_switch_set(int sw, int on);   /* and save it */
const char *vc3_switch_title(int sw);         /* the menu item's */

/* A file in the settings folder (the one the settings file is in). */
void vc3_settings_file(const char *name, char *buf, size_t n);

/* A PNG as RGBA, at most 512x512 (crosshair.c); malloc'd, NULL if not. */
unsigned char *vc3_png_rgba(const char *path, int *w, int *h);

/* Any "<key>=" line of the settings file (key includes the '='). */
const char *vc3_setting_get(const char *key);
void vc3_setting_put(const char *key, const char *value);

#endif
