/*
 * Light-gun feedback (gun_feedback.h): the watcher, and the glue that sends
 * what it sees to the serial guns and the network outputs.
 *
 * Everything runs on the guest thread, once per JVS poll frame (about 60 a
 * second): a serial write is a few bytes to a USB CDC port, the network
 * server never blocks. A recoil pulse is the gun's own (GUN4IR's "F0x2x0":
 * one pulse); on the network a pulse is the output set to 1, then back to 0
 * at the first frame 20 ms on (Damaged: 100 ms), as DemulShooter's are.
 */
#include "gun_feedback.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

#include "chihiro/ch_env.h"
#include "chihiro/chihiro_profile.h"
#include "display_settings.h"

/* ---- the watcher ---- */

void gun_watch_reset(GunWatch *w)
{
    int p;
    for (p = 0; p < GUN_PLAYERS; p++)
        w->last_ammo[p] = w->last_life[p] = -1;
}

void gun_watch_frame(GunWatch *w, const GunFeedbackSpec *s, uint8_t (*read8)(uint32_t),
                     GunFrame *out)
{
    int p;

    memset(out, 0, sizeof *out);
    for (p = 0; p < GUN_PLAYERS; p++) {
        out->ammo[p] = out->life[p] = -1;
        if (!s->status[p] || read8(s->status[p]) != s->in_game) {
            w->last_ammo[p] = w->last_life[p] = -1;   /* a new game starts afresh */
            continue;
        }
        out->ammo[p] = read8(s->ammo[p]);
        out->life[p] = read8(s->life[p]);
        if (w->last_ammo[p] >= 0 && out->ammo[p] < w->last_ammo[p])
            out->ev[p] |= GUN_EV_RECOIL;
        if (w->last_life[p] >= 0 && out->life[p] < w->last_life[p])
            out->ev[p] |= GUN_EV_DAMAGE;
        w->last_ammo[p] = out->ammo[p];
        w->last_life[p] = out->life[p];
    }
}

/* ---- the commands ---- */

const char *gun_command(int proto, int cmd)
{
    static const char *const gun4ir[] = {
        "S6\nF0x0\nF1x0\n", "F0x2x0\n", "F1x2x0\n", "F0x0\nF1x0\nE\n" };
    static const char *const blamcon[] = {
        "SM.0.1+SM.1.1+FB.0.0+FB.1.0+", "FB.0.1+", "FB.1.1+",
        "FB.0.0+FB.1.0+SM.0.0+SM.1.0+" };
    if (cmd < GUN_CMD_BEGIN || cmd > GUN_CMD_END)
        return "";
    return proto == GUN_PROTO_BLAMCON ? blamcon[cmd] : gun4ir[cmd];
}

int gun_auto_reload(GunAutoReload *r, int ammo, uint64_t now)
{
    if (ammo != 0) {                    /* loaded, or not playing */
        r->since = r->retry = 0;
        return 0;
    }
    if (r->retry && now < r->retry)
        return 0;
    r->retry = 0;
    if (!r->since)
        r->since = now;
    if (now - r->since < GUN_AUTO_RELOAD_HOLD_MS)
        return 1;
    r->since = 0;                       /* not taken: try again in a while */
    r->retry = now + GUN_AUTO_RELOAD_RETRY_MS;
    return 0;
}

/* ---- the runtime's side ---- */

static struct {
    int ready;
    GunWatch watch;
    const GunFeedbackSpec *spec;
    GunPort *port[GUN_PLAYERS];
    int proto[GUN_PLAYERS];
    GunNetout *net;
    uint64_t off_recoil[GUN_PLAYERS], off_damage[GUN_PLAYERS];  /* ms the output goes 0; 0: is 0 */
    int lamps;                                                  /* last outputs byte, -1 */
    int ammo[GUN_PLAYERS];                                      /* last read; -1 */
    int serial_on, net_on;      /* what is open, against the switches (apply_switches) */
} s_fb = { .ammo = { -1, -1 } };

#define RECOIL_ON_MS 20
#define DAMAGE_ON_MS 100

static uint64_t now_ms(void)
{
#if defined(_WIN32)
    return GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
#endif
}

/* <prefix>_<NAME> (or CHIHIRO_<NAME>), else the settings file's name= line. */
static const char *option(const char *env, const char *key)
{
    const char *v = ch_env(env);
    return v && *v ? v : vc3_setting_get(key);
}

static void send_all(int player, int cmd)
{
    if (s_fb.port[player] && !gun_port_write(s_fb.port[player], gun_command(s_fb.proto[player], cmd))) {
        fprintf(stderr, "[GUN] P%d: the gun stopped answering; recoil off\n", player + 1);
        gun_port_close(s_fb.port[player]);
        s_fb.port[player] = NULL;
    }
}

static void close_ports(void)
{
    int p;
    for (p = 0; p < GUN_PLAYERS; p++)
        if (s_fb.port[p]) {     /* the gun back to itself; gone already is fine */
            gun_port_write(s_fb.port[p], gun_command(s_fb.proto[p], GUN_CMD_END));
            gun_port_close(s_fb.port[p]);
            s_fb.port[p] = NULL;
        }
}

static void close_net(void)
{
    if (s_fb.net) {
        gun_netout_stop(s_fb.net);
        s_fb.net = NULL;
    }
}

static void shutdown_feedback(void)
{
    close_ports();
    close_net();
}

static void open_ports(void)
{
    GunFound found[GUN_PLAYERS * 2];
    int n = -1, p;

    for (p = 0; p < GUN_PLAYERS; p++) {
        char env[16], key[16], err[256];
        const char *v;
        const char *name = NULL;
        int proto = GUN_PROTO_GUN4IR;

        snprintf(env, sizeof env, "GUN%d_PORT", p + 1);
        snprintf(key, sizeof key, "gun%d_port=", p + 1);
        v = option(env, key);
        if (v && (!strcmp(v, "off") || !strcmp(v, "0")))
            continue;
        if (v && *v && strcmp(v, "auto")) {
            name = v;
            if (!strncmp(v, "blamcon:", 8)) {   /* "blamcon:COM7": its protocol */
                name = v + 8;
                proto = GUN_PROTO_BLAMCON;
            }
        } else {
            if (n < 0)
                n = gun_port_detect(found, GUN_PLAYERS * 2);
            if (p >= n)
                continue;
            name = found[p].port;
            proto = found[p].proto;
            fprintf(stderr, "[GUN] P%d: %s on %s\n", p + 1, found[p].what, name);
        }
        s_fb.port[p] = gun_port_open(name, err, sizeof err);
        if (!s_fb.port[p]) {
            fprintf(stderr, "[GUN] P%d: cannot open %s: %s\n", p + 1, name, err);
            continue;
        }
        s_fb.proto[p] = proto;
        send_all(p, GUN_CMD_BEGIN);
        fprintf(stderr, "[GUN] P%d: recoil on %s (%s)\n", p + 1, name,
                proto == GUN_PROTO_BLAMCON ? "Blamcon" : "GUN4IR");
    }
}

static void start(void)
{
    const ChihiroProfile *gp = chihiro_profile();

    s_fb.ready = 1;
    s_fb.lamps = -1;
    s_fb.spec = &gp->feedback;
    if (!s_fb.spec->status[0])
        return;                 /* a game without feedback */
    gun_watch_reset(&s_fb.watch);
#if defined(__ANDROID__)
    return;                     /* the Quest: the ammo read (auto reload), no light guns */
#endif
    atexit(shutdown_feedback);
}

static void open_net(void)
{
    const ChihiroProfile *gp = chihiro_profile();
    const char *v = option("GUN_NETOUT_PORT", "gun_netout_port=");
    char err[256];
    int port = v && *v ? atoi(v) : 8000;

    s_fb.net = gun_netout_start(port, s_fb.spec->rom ? s_fb.spec->rom : gp->id, err, sizeof err);
    if (s_fb.net)
        fprintf(stderr, "[GUN] MAME network outputs on 127.0.0.1:%d\n", port);
    else
        fprintf(stderr, "[GUN] no network outputs: %s\n", err);
}

/* The menu's switches (display_settings.h), on this thread: open what was
 * turned on, close what was turned off. */
static void apply_switches(void)
{
    int serial = vc3_switch_get(VC3_SW_RECOIL), net = vc3_switch_get(VC3_SW_GUN_NETOUT);

#if defined(__ANDROID__)
    return;                     /* the Quest: no light guns */
#endif

    if (serial != s_fb.serial_on) {
        s_fb.serial_on = serial;
        if (serial)
            open_ports();
        else {
            close_ports();
            fprintf(stderr, "[GUN] recoil off\n");
        }
    }
    if (net != s_fb.net_on) {
        s_fb.net_on = net;
        if (net)
            open_net();
        else {
            close_net();
            fprintf(stderr, "[GUN] network outputs off\n");
        }
    }
}

void gun_feedback_frame(uint8_t (*read8)(uint32_t))
{
    GunFrame f;
    int p;

    if (!s_fb.ready)
        start();
    if (!s_fb.spec || !s_fb.spec->status[0])
        return;
    apply_switches();
    gun_watch_frame(&s_fb.watch, s_fb.spec, read8, &f);
    if (s_fb.net)
        gun_netout_poll(s_fb.net);
    for (p = 0; p < GUN_PLAYERS; p++) {
        uint64_t now;
        char name[24];
        __atomic_store_n(&s_fb.ammo[p], f.ammo[p], __ATOMIC_RELAXED);
        if (f.ev[p] & GUN_EV_RECOIL)
            send_all(p, GUN_CMD_SHOT);
        if (f.ev[p] & GUN_EV_DAMAGE)
            send_all(p, GUN_CMD_DAMAGE);
        if (!s_fb.net)
            continue;
        now = now_ms();
        snprintf(name, sizeof name, "P%d_CtmRecoil", p + 1);
        if (f.ev[p] & GUN_EV_RECOIL) {
            gun_netout_set(s_fb.net, name, 1);
            s_fb.off_recoil[p] = now + RECOIL_ON_MS;
        } else if (s_fb.off_recoil[p] && now >= s_fb.off_recoil[p]) {
            gun_netout_set(s_fb.net, name, 0);
            s_fb.off_recoil[p] = 0;
        }
        snprintf(name, sizeof name, "P%d_Damaged", p + 1);
        if (f.ev[p] & GUN_EV_DAMAGE) {
            gun_netout_set(s_fb.net, name, 1);
            s_fb.off_damage[p] = now + DAMAGE_ON_MS;
        } else if (s_fb.off_damage[p] && now >= s_fb.off_damage[p]) {
            gun_netout_set(s_fb.net, name, 0);
            s_fb.off_damage[p] = 0;
        }
        snprintf(name, sizeof name, "P%d_Ammo", p + 1);
        gun_netout_set(s_fb.net, name, f.ammo[p] < 0 ? 0 : f.ammo[p]);
        snprintf(name, sizeof name, "P%d_Life", p + 1);
        gun_netout_set(s_fb.net, name, f.life[p] < 0 ? 0 : f.life[p]);
    }
}

int gun_feedback_ammo(int player)
{
    if (player < 0 || player >= GUN_PLAYERS)
        return -1;
    return __atomic_load_n(&s_fb.ammo[player], __ATOMIC_RELAXED);
}

void gun_feedback_outputs(const uint8_t *bytes, int n)
{
    int i;

    if (!s_fb.net || n < 1 || bytes[0] == s_fb.lamps)
        return;
    s_fb.lamps = bytes[0];
    for (i = 0; i < GUN_LAMPS && s_fb.spec->lamps[i].name; i++)
        gun_netout_set(s_fb.net, s_fb.spec->lamps[i].name, bytes[0] >> s_fb.spec->lamps[i].bit & 1);
}
