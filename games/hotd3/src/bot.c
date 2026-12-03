/*
 * bot.c - a player for HOTD3 runs nobody plays (HOTD3_BOT=1): demos and
 * recordings that get through the game instead of dying in its first room.
 *
 * The targets: each frame every live enemy registers itself for the shot
 * (sub_00043AD0, from its update) into a list at 0x21E020 (0x14 a target:
 * +0 the object; count [0x21C404]); the players' shot pass (sub_00044C30,
 * wrapped in recomp_manual.c) tests the shots against them and empties it.
 * Each object's position is in the camera's space (its virtual base,
 * [[obj] + 4] on, +0x30/+0x34/+0x38: x right, y up, -z ahead -- the shot's
 * ray is (x, y, -focal); sub_00043AD0 skips one with z > 0), its radius at
 * +0x10, its flags at +0x8C (bit 7: not shootable, as sub_00043AD0 and the
 * pass skip it). The list is read as the pass is about to use it
 * (hotd3_bot_targets) and aimed at in the next frame's gun conversion
 * (hotd3_bot_frame, from vr_aim.c's hotd3_gun_aim): the target nearest the
 * camera, held while it stays in the list; its point a little above its
 * position (the body's root, ~4 units under the chest), through the shot's
 * lens (SHOT_FOCAL) -- handed to vr_aim.c as a host aim in the world's
 * lens, as a headset's would be. The switches go through the host's gun
 * input (vc3_input_vr): the trigger pulled in short pulls while a target is
 * on the screen, a reload when the shells are out (or low with nothing to
 * shoot), coin and START while player 1 is out of the game (a continue).
 *
 * HOTD3_BOT_CHEAT=1: player 1's life (0x276714, a dword; sub_00092AB0 takes
 * one per hit) is kept at its highest so far -- a demo that never ends; the
 * aim is the bot's own either way.
 *
 * HOTD3_BOT_STAGE=n: after the prologue, stage n instead of the game's
 * choice (bot_stage_jump).
 *
 * Probe (HOTD3_BOT_PROBE=1): the target list every 30th pass, to the log.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "recomp_types.h"

#define TARGETS 0x21E020u           /* the shot's targets: 0x14 each, +0 the object */
#define NTARGETS 0x21C404u
#define MODE 0x27A410u
#define STATE1 0x276708u
#define FOCAL 0x27A148u
#define SHOT_FOCAL 579.41f          /* the shot's lens (vr_aim.c) */
#define LIFE1 0x276714u
#define SHELLS1 0x276760u
#define SHOTS1 0x276770u
#define HITS1 0x276774u

void vc3_input_vr(double ux, double uy, int buttons);   /* host_input.h */
void hotd3_vr_aim_set(int on, int x, int y);              /* vr_aim.c */
#define VR_FIRE 0x01
#define VR_RELOAD 0x02
#define VR_START 0x04
#define VR_COIN 0x08

static int env_on(const char *name)
{
    const char *e = getenv(name);
    return e && atoi(e) > 0;
}

/* This frame's targets, as the shot pass is about to use them up. */
static struct {
    unsigned n, frame;
    uint32_t obj[64], flags[64];
    float x[64], y[64], z[64], r[64];
} s_seen;

void hotd3_bot_targets(void (*generated)(void))
{
    static unsigned frame;
    unsigned n = MEM32(NTARGETS);
    if (n > 64)
        n = 64;
    for (unsigned i = 0; i < n; i++) {
        const uint32_t o = MEM32(TARGETS + 0x14u * i);
        const uint32_t vb = o + MEM32(MEM32(o) + 4);
        s_seen.obj[i] = o;
        s_seen.flags[i] = MEM32(o + 0x8C);
        s_seen.x[i] = MEMF(vb + 0x30);
        s_seen.y[i] = MEMF(vb + 0x34);
        s_seen.z[i] = MEMF(vb + 0x38);
        s_seen.r[i] = MEMF(o + 0x10);
    }
    s_seen.n = n;
    s_seen.frame = ++frame;
    if (env_on("HOTD3_BOT_PROBE") && frame % 30 == 0 && n) {
        fprintf(stderr, "[bot probe] pass %u: %u targets\n", frame, n);
        for (unsigned i = 0; i < n && i < 8; i++)
            fprintf(stderr, "[bot probe]   %08X flags %08X radius %.2f at %.2f %.2f %.2f\n", s_seen.obj[i],
                    s_seen.flags[i], s_seen.r[i], s_seen.x[i], s_seen.y[i], s_seen.z[i]);
    }
    generated();
}

static double env_num(const char *name, double fallback)
{
    const char *e = getenv(name);
    return e ? atof(e) : fallback;
}

static struct {
    uint32_t held;              /* the target held (its object) */
    unsigned frames, pulls, reloads, picks, coins, life_max;
    int fire_t, reload_t;       /* frames into the current pull / reload */
} s_bot;

/* The target to aim at, from the last pass's list: the held one while it is
 * still there and in front, else the nearest in front, on the screen. */
static int bot_pick(double *px, double *py)
{
    const double lift = env_num("HOTD3_BOT_LIFT", 4.0);   /* above the root: the chest */
    int best = -1;
    double bz = -1e9;
    for (unsigned i = 0; i < s_seen.n; i++) {
        if ((s_seen.flags[i] & 0x80) || !(s_seen.z[i] < -1.0f) || !isfinite(s_seen.x[i]))
            continue;
        const double z = -s_seen.z[i];
        const double x = SHOT_FOCAL * s_seen.x[i] / z, y = SHOT_FOCAL * (s_seen.y[i] + lift) / z;
        if (fabs(x) > 420.0 || fabs(y) > 235.0)     /* the 16:9 picture's sides count */
            continue;
        if (s_seen.obj[i] == s_bot.held) {
            best = (int)i;
            break;
        }
        if (s_seen.z[i] > bz) {
            bz = s_seen.z[i];
            best = (int)i;
        }
    }
    if (best < 0)
        return 0;
    if (s_seen.obj[best] != s_bot.held) {
        s_bot.held = s_seen.obj[best];
        s_bot.picks++;
    }
    const double z = -s_seen.z[best];
    *px = SHOT_FOCAL * s_seen.x[best] / z;
    *py = SHOT_FOCAL * (s_seen.y[best] + lift) / z;
    return 1;
}

/* HOTD3_BOT_STAGE=n: the stage after the prologue is stage n, for runs that
 * test a later stage without playing through to it. The stage being played
 * is the dword at 0x27A118 (0 the prologue, 1 the courtyard, 3 the offices,
 * 4 the EFI with the Fool's cage, 5 the Genome Ward; found by scripted runs);
 * as the prologue ends the game sets the next one there and loads it, so the
 * jump replaces that value in the frame it changes. Every chapter card then
 * reads "Chapter 1": the chapters count the stages played, not their ids. */
#define STAGE 0x27A118u

static void bot_stage_jump(void)
{
    static uint32_t last = 0xFFFFFFFFu;
    const char *e = getenv("HOTD3_BOT_STAGE");
    uint32_t cur = MEM32(STAGE);
    if (e && last == 0 && cur != 0 && cur != (uint32_t)atoi(e)) {
        fprintf(stderr, "[hotd3 bot] stage %u -> %d\n", cur, atoi(e));
        cur = (uint32_t)atoi(e);
        ST32(STAGE, cur);
    }
    if (cur != last)
        fprintf(stderr, "[hotd3 bot] frame %u: stage %u\n", s_bot.frames, cur);
    last = cur;
}

static void bot_play(void)
{
    const uint32_t mode = MEM32(MODE), state = MEM32(STATE1);
    const int playing = (mode == 0xA || mode == 0xC) && (state == 5 || state == 8 || state == 0xB);
    const unsigned shells = MEM32(SHELLS1);
    int buttons = 0;
    double px = 0, py = 0, ux = 0.5, uy = 0.5;
    s_bot.frames++;
    if (env_on("HOTD3_BOT_CHEAT") && playing) {
        const unsigned life = MEM32(LIFE1);
        if (life > s_bot.life_max && life < 10)
            s_bot.life_max = life;
        if (life < s_bot.life_max)
            ST32(LIFE1, s_bot.life_max);
    }
    if (playing) {
        const int aimed = bot_pick(&px, &py);
        if (s_bot.reload_t > 0) {                     /* a reload under way */
            buttons |= VR_RELOAD;
            if (++s_bot.reload_t > 12)
                s_bot.reload_t = 0;
        } else if (shells == 0 || (!aimed && shells < 6 && s_bot.frames % 30 == 0)) {
            s_bot.reload_t = 1;
            s_bot.reloads++;
            buttons |= VR_RELOAD;
        } else if (aimed) {
            /* a pull: 3 frames down, 5 up (the shotgun takes one a pull) */
            if (s_bot.fire_t < 3)
                buttons |= VR_FIRE;
            if (s_bot.fire_t == 0)
                s_bot.pulls++;
            s_bot.fire_t = (s_bot.fire_t + 1) % 8;
        }
        if (aimed) {
            /* the host's aim is in the world's lens (vr_aim.c scales it to
             * the shot's); the gun's reading inside the 4:3 picture, as
             * its sides are aimed into */
            const float world = MEMF(FOCAL);
            const double k = isfinite(world) && world > 1.0f ? world / SHOT_FOCAL : 1.0;
            hotd3_vr_aim_set(1, (int)lround(px * k), (int)lround(py * k));
            ux = 0.5 + px * k / 640.0;
            uy = 0.5 - py * k / 480.0;
            ux = ux < 0.002 ? 0.002 : ux > 0.998 ? 0.998 : ux;
            uy = uy < 0.002 ? 0.002 : uy > 0.998 ? 0.998 : uy;
        } else {
            hotd3_vr_aim_set(0, 0, 0);
        }
    } else {
        hotd3_vr_aim_set(0, 0, 0);
        s_bot.held = 0;
        s_bot.fire_t = s_bot.reload_t = 0;
        /* out of the game in a game (a continue), or between games: coin,
         * then START, a second apart */
        const unsigned f = s_bot.frames % 120;
        if (f < 6)
            buttons |= VR_COIN;
        else if (f >= 60 && f < 66)
            buttons |= VR_START;
        if (f == 0)
            s_bot.coins++;
    }
    vc3_input_vr(ux, uy, buttons);
    bot_stage_jump();
    if (s_bot.frames % 300 == 0)
        fprintf(stderr, "[hotd3 bot] frame %u: mode %X state %X life %u shells %u; %u targets, %u picked,"
                " %u pulls, %u reloads, %u coins; game: %u shots, %u hits\n", s_bot.frames, mode, state,
                MEM32(LIFE1), shells, s_seen.n, s_bot.picks, s_bot.pulls, s_bot.reloads, s_bot.coins,
                MEM32(SHOTS1), MEM32(HITS1));
}

/* Once a frame, from the gun's conversion (vr_aim.c hotd3_gun_aim), after
 * the game's own and before the host's aim is applied. */
void hotd3_bot_frame(void)
{
    static int on = -1;
    if (on < 0) {
        on = env_on("HOTD3_BOT");
        if (on)
            fprintf(stderr, "[hotd3 bot] on%s\n", env_on("HOTD3_BOT_CHEAT") ? ", life kept full" : "");
    }
    if (on)
        bot_play();
}
