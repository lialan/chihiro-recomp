/*
 * Display settings: frame rate, internal resolution and aspect ratio.
 *
 * VC3's logic ticks once per 60 Hz vblank at 640x480, and none of this
 * changes that; it changes how the GL back end draws and what the window
 * shows (gl_backend.c).
 *
 *   fps     60 (default) or 120: at 120 one motion-interpolated frame goes
 *           between each pair of real ones. Any multiple of 60 up to 240
 *           works the same way, with fps / 60 - 1 in-between frames. The
 *           Vulkan renderer counts from the title's own rate: Silent Scope
 *           presents every other vblank, so at 60 it gets one made frame
 *           between each pair of its own (gpu/vulkan/vk_interp.h).
 *   scale   1 (default), 1.5, 2, 3 or 4: internal resolution, 640x480 times scale.
 *   stereo  0 (default; 1 on the Quest): the 3D view in stereo, each eye
 *           its own picture with depth (gl_backend.c).
 *   aspect  4:3 (default; 16:9 for a profile with gpu.default_wide) or 16:9: at 16:9 the 3D view extends to the
 *           sides (hor+) and the HUD moves to the screen edges; movies
 *           and menus stay 4:3 (gl_backend.c, surf_xform). The Vulkan
 *           renderer's 16:9 keeps the game's 4:3 picture, HUD included,
 *           unchanged in the middle (gpu/vulkan/vk_wide.h); a game may
 *           widen its culling and aim to match (host/scope_game.c).
 *
 * Each comes from, first that applies: VC3_FPS / VC3_SCALE / VC3_ASPECT,
 * the "fps=" / "scale=" / "aspect=" line of
 * ~/Library/Application Support/<prefix>/settings (the profile's env
 * prefix: VC3 for Virtua Cop 3; VC3_CONFIG_DIR moves the
 * folder), else the default. The Display menu (and F10, for the rate)
 * changes them while the game runs and saves them to that file, so the app
 * keeps the choice; an environment variable still wins at the next launch.
 *
 * Each is one int, written on the main thread (menu, key) and read once
 * per flip on the executor thread: an atomic word, nothing else shared.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "display_settings.h"
#include "chihiro/ch_env.h"
#include "chihiro/chihiro_profile.h"

static int s_fps = 60, s_scale10 = 10, s_wide, s_stereo;   /* scale in tenths */
static int s_gun_border;                                   /* % of the height; 0: none */

static int fps_ok(int fps)
{
    return fps >= 60 && fps <= VC3_FPS_MAX && fps % 60 == 0;
}

static int scale_ok(int scale10)
{
    return scale10 == 10 || scale10 == 15 || scale10 == 20 || scale10 == 30 || scale10 == 40;
}

static void settings_path(char *buf, size_t n, int dir_only)
{
    const char *dir = ch_env("CONFIG_DIR");
    if (dir && *dir)
        snprintf(buf, n, "%s%s", dir, dir_only ? "" : "/settings");
    else
        snprintf(buf, n, "%s/Library/Application Support/%s%s",
                 getenv("HOME") ? getenv("HOME") : ".", ch_env_prefix(),
                 dir_only ? "" : "/settings");
}

void vc3_settings_file(const char *name, char *buf, size_t n)
{
    char dir[1024];
    settings_path(dir, sizeof dir, 1);
    snprintf(buf, n, "%s/%s", dir, name);
}

/* The saved value of "<key>=" (key includes the '='), or NULL. */
const char *vc3_setting_get(const char *key)
{
    static char val[64];
    char path[1024], line[256];
    size_t k = strlen(key);
    const char *found = NULL;
    FILE *f;

    settings_path(path, sizeof path, 0);
    f = fopen(path, "r");
    if (!f)
        return NULL;
    while (fgets(line, sizeof line, f))
        if (!strncmp(line, key, k)) {
            snprintf(val, sizeof val, "%s", line + k);
            val[strcspn(val, "\r\n")] = 0;
            found = val;
        }
    fclose(f);
    return found;
}

/* Rewrite the file with "<key>=" set to value, keeping every other line. */
void vc3_setting_put(const char *key, const char *value)
{
    char path[1024], tmp[1100], line[256];
    size_t k = strlen(key);
    FILE *in, *out;

    settings_path(path, sizeof path, 1);
    mkdir(path, 0755);
    settings_path(path, sizeof path, 0);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    out = fopen(tmp, "w");
    if (!out)
        return;
    in = fopen(path, "r");
    if (in) {
        while (fgets(line, sizeof line, in))
            if (strncmp(line, key, k))
                fputs(line, out);
        fclose(in);
    }
    fprintf(out, "%s%s\n", key, value);
    if (fclose(out) == 0)
        rename(tmp, path);
}

/* The env value of name, else the saved one of key. */
static const char *setting(const char *name, const char *key, int *from_env)
{
    const char *e = ch_env(name);
    *from_env = e != NULL;
    return e ? e : vc3_setting_get(key);
}

static int parse_wide(const char *v)
{
    return v && (!strcmp(v, "16:9") || !strcmp(v, "16x9") || !strcmp(v, "wide"));
}

void vc3_display_init(void)
{
    const char *v;
    int env, n;

    v = setting("FPS", "fps=", &env);
    n = v ? atoi(v) : 60;
#if defined(__ANDROID__)
    n = 60;            /* the headset makes its own in-between frames */
#endif
    if (!fps_ok(n)) {
        if (env)
            fprintf(stderr, "[VC3] VC3_FPS=%s: not 60..%d in steps of 60; using 60\n",
                    v, VC3_FPS_MAX);
        n = 60;
    }
    __atomic_store_n(&s_fps, n, __ATOMIC_RELAXED);

    v = setting("SCALE", "scale=", &env);
#if defined(__ANDROID__)
    /* The Quest: 1x. Stereo at 2x is twice 1706x960 through every pass,
     * which the Quest 3's GPU holds at 15-35 fps in combat (56-60 at 1x);
     * scale=2 (or VC3_SCALE=2) for a sharper screen in mono. */
    n = v ? (int)(atof(v) * 10.0 + 0.5) : 10;
#else
    n = v ? (int)(atof(v) * 10.0 + 0.5) : 10;
#endif
    if (!scale_ok(n)) {
        if (env)
            fprintf(stderr, "[VC3] VC3_SCALE=%s: not 1, 1.5, 2, 3 or 4; using 1\n", v);
        n = 10;
    }
    __atomic_store_n(&s_scale10, n, __ATOMIC_RELAXED);

    v = setting("ASPECT", "aspect=", &env);
#if defined(__ANDROID__)
    if (!v)
        v = "16:9";                    /* the Quest: a wide screen in front */
#endif
    if (!v && chihiro_game()->gpu.default_wide)
        v = "16:9";
    if (env && !parse_wide(v) && strcmp(v, "4:3"))
        fprintf(stderr, "[VC3] VC3_ASPECT=%s: not 4:3 or 16:9; using 4:3\n", v);
    __atomic_store_n(&s_wide, parse_wide(v), __ATOMIC_RELAXED);

    v = setting("STEREO", "stereo=", &env);
#if defined(__ANDROID__)
    n = v ? atoi(v) != 0 : 1;          /* the Quest: 3D */
#else
    n = v ? atoi(v) != 0 : 0;
#endif
    __atomic_store_n(&s_stereo, n, __ATOMIC_RELAXED);

    v = setting("GUN_BORDER", "gun_border=", &env);
    n = v ? atoi(v) : 0;
    __atomic_store_n(&s_gun_border, n > 0 && n <= 10 ? n : 0, __ATOMIC_RELAXED);

    vc3_switches_init();

    fprintf(stderr, "[VC3] display %d fps (game 60)%s, %dx%d internal, %s%s\n",
            vc3_fps_get(), vc3_fps_get() > 60 ? " motion-interpolated" : "",
            64 * vc3_scale10_get(), 48 * vc3_scale10_get(),
            vc3_wide_get() ? "16:9" : "4:3", vc3_stereo_get() ? ", stereo 3D" : "");
}

int vc3_fps_get(void)
{
    return __atomic_load_n(&s_fps, __ATOMIC_RELAXED);
}

int vc3_gun_border_get(void)
{
    return __atomic_load_n(&s_gun_border, __ATOMIC_RELAXED);
}

void vc3_gun_border_set(int percent)
{
    char buf[8];

    percent = percent > 0 && percent <= 10 ? percent : 0;
    if (percent == vc3_gun_border_get())
        return;
    __atomic_store_n(&s_gun_border, percent, __ATOMIC_RELAXED);
    snprintf(buf, sizeof buf, "%d", percent);
    vc3_setting_put("gun_border=", buf);
    fprintf(stderr, "[VC3] light gun border %s\n", percent ? buf : "off");
}

int vc3_fullscreen_start(void)
{
    const char *v = ch_env("FULLSCREEN");
    if (!v || !*v)
        v = vc3_setting_get("fullscreen=");
    return !v || !*v || !(v[0] == '0' || !strcmp(v, "off"));
}

void vc3_fullscreen_save(int on)
{
    vc3_setting_put("fullscreen=", on ? "1" : "0");
}

static const struct {
    const char *env, *key, *title;
    int dflt;
} k_sw[VC3_SW_COUNT] = {
    [VC3_SW_AUTO_RELOAD] = { "AUTO_RELOAD", "auto_reload=", "Auto Reload (an empty gun reloads itself)", 0 },
    [VC3_SW_LIGHTGUNS]   = { "LIGHTGUNS", "lightguns=", "Light Guns (two guns, two players)", 1 },
    [VC3_SW_RECOIL]      = { "RECOIL", "recoil=", "Recoil and Rumble (GUN4IR, OpenFIRE, RS3, Blamcon)", 1 },
    [VC3_SW_GUN_NETOUT]  = { "GUN_NETOUT", "gun_netout=", "MAME Outputs (Sinden, MAMEHooker, QMamehook)", 1 },
    [VC3_SW_HIDE_CURSOR] = { "HIDE_CURSOR", "hide_cursor=", "Hide Mouse Cursor", 0 },
    [VC3_SW_CROSSHAIR]   = { "CROSSHAIR", "crosshair=", "Crosshair", 1 },
    /* no env: the launchers' <prefix>_SOUND=1 is main.c's own gate */
    [VC3_SW_SOUND]       = { NULL, "sound=", "Sound (from the next start)", 1 },
};
static int s_sw[VC3_SW_COUNT], s_sw_ready;

void vc3_switches_init(void)
{
    int i;

    if (s_sw_ready)
        return;
    for (i = 0; i < VC3_SW_COUNT; i++) {
        const char *v = k_sw[i].env ? ch_env(k_sw[i].env) : NULL;
        int on = k_sw[i].dflt;
        if (!v || !*v)
            v = vc3_setting_get(k_sw[i].key);
        if (v && *v)
            on = !(v[0] == '0' || !strcmp(v, "off"));
        __atomic_store_n(&s_sw[i], on, __ATOMIC_RELAXED);
        if (on != k_sw[i].dflt)
            fprintf(stderr, "[VC3] %s%s\n", k_sw[i].key, on ? "1" : "0");
    }
    s_sw_ready = 1;
}

int vc3_switch_get(int sw)
{
    if (sw < 0 || sw >= VC3_SW_COUNT)
        return 0;
    if (!s_sw_ready)
        vc3_switches_init();
    return __atomic_load_n(&s_sw[sw], __ATOMIC_RELAXED);
}

void vc3_switch_set(int sw, int on)
{
    on = on != 0;
    if (sw < 0 || sw >= VC3_SW_COUNT || on == vc3_switch_get(sw))
        return;
    __atomic_store_n(&s_sw[sw], on, __ATOMIC_RELAXED);
    vc3_setting_put(k_sw[sw].key, on ? "1" : "0");
    fprintf(stderr, "[VC3] %s%s\n", k_sw[sw].key, on ? "1" : "0");
}

const char *vc3_switch_title(int sw)
{
    return sw >= 0 && sw < VC3_SW_COUNT ? k_sw[sw].title : "";
}

void vc3_fps_set(int fps)
{
    char buf[16];

    if (!fps_ok(fps) || fps == vc3_fps_get())
        return;
    __atomic_store_n(&s_fps, fps, __ATOMIC_RELAXED);
    snprintf(buf, sizeof buf, "%d", fps);
    vc3_setting_put("fps=", buf);
    fprintf(stderr, "[VC3] display %d fps\n", fps);
}

/* F10 reaches us twice when the menu holds it as a key equivalent and SDL
 * also sees the key: AppKit runs the menu item, SDL queues the keydown. A
 * second toggle within a quarter second is the same press. */
void vc3_fps_toggle(void)
{
    static double last;
    struct timespec ts;
    double now;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    now = (double)ts.tv_sec + ts.tv_nsec / 1e9;
    if (now - last < 0.25)
        return;
    last = now;
    vc3_fps_set(vc3_fps_get() == 60 ? 120 : 60);
}

int vc3_scale10_get(void)
{
    return __atomic_load_n(&s_scale10, __ATOMIC_RELAXED);
}

float vc3_scale_getf(void)
{
    return (float)vc3_scale10_get() / 10.0f;
}

int vc3_scale_get(void)
{
    return (vc3_scale10_get() + 5) / 10;    /* 1.5x counts as 2 */
}

void vc3_scale10_set(int scale10)
{
    char buf[16];

    if (!scale_ok(scale10) || scale10 == vc3_scale10_get())
        return;
    __atomic_store_n(&s_scale10, scale10, __ATOMIC_RELAXED);
    if (scale10 % 10)
        snprintf(buf, sizeof buf, "%d.%d", scale10 / 10, scale10 % 10);
    else
        snprintf(buf, sizeof buf, "%d", scale10 / 10);
    vc3_setting_put("scale=", buf);
    fprintf(stderr, "[VC3] internal resolution %dx%d\n", 64 * scale10, 48 * scale10);
}

void vc3_scale_set(int scale)
{
    vc3_scale10_set(scale * 10);
}

int vc3_stereo_get(void)
{
    return __atomic_load_n(&s_stereo, __ATOMIC_RELAXED);
}

void vc3_stereo_set(int on)
{
    on = on != 0;
    if (on == vc3_stereo_get())
        return;
    __atomic_store_n(&s_stereo, on, __ATOMIC_RELAXED);
    vc3_setting_put("stereo=", on ? "1" : "0");
    fprintf(stderr, "[VC3] stereo 3D %s\n", on ? "on" : "off");
}

int vc3_wide_get(void)
{
    return __atomic_load_n(&s_wide, __ATOMIC_RELAXED);
}

void vc3_wide_set(int wide)
{
    wide = wide != 0;
    if (wide == vc3_wide_get())
        return;
    __atomic_store_n(&s_wide, wide, __ATOMIC_RELAXED);
    vc3_setting_put("aspect=", wide ? "16:9" : "4:3");
    fprintf(stderr, "[VC3] aspect %s\n", wide ? "16:9" : "4:3");
}
