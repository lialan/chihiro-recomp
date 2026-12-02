/* Light-gun feedback: recoil and rumble from the game's own state, sent to
 * the players' guns (gun_feedback.c).
 *
 * Neither House of the Dead III nor Virtua Cop 3 drives a recoil output (the
 * JVS general outputs carry only lamps). A shot is the player's ammo count
 * dropping while the game counts the player as playing, a hit the life count
 * dropping -- as DemulShooter reads them, at the profile's addresses.
 *
 * Two ways out, both on by default and each switchable (env <prefix>_<NAME>,
 * else a "<name>=" line of the settings file):
 *   - GUN4IR-style serial guns (GUN4IR, OpenFIRE, Retro Shooter RS3 Reaper):
 *     GUN1_PORT / GUN2_PORT name a port (COM5, /dev/ttyACM0), "auto" (the
 *     default: found by USB ID) or "off". RECOIL=0 sends nothing to them.
 *   - MAME network outputs (Sinden's driver, MAMEHooker, OutputHooker,
 *     QMamehook): a TCP server on 127.0.0.1, GUN_NETOUT_PORT (8000);
 *     GUN_NETOUT=0 turns it off.
 */
#ifndef CHIHIRO_GUN_FEEDBACK_H
#define CHIHIRO_GUN_FEEDBACK_H

#include <stddef.h>
#include <stdint.h>

#define GUN_PLAYERS 2
#define GUN_LAMPS   4

/* Where a game keeps what the feedback reads (one byte each). */
typedef struct {
    const char *rom;                    /* the MAME set name, for mame_start ("hotd3") */
    uint32_t status[GUN_PLAYERS];       /* 0: the game has no feedback */
    uint32_t ammo[GUN_PLAYERS];
    uint32_t life[GUN_PLAYERS];
    uint8_t in_game;                    /* status while the player plays */
    /* the JVS general outputs' first byte: lamp name and bit (NULL ends) */
    struct { const char *name; uint8_t bit; } lamps[GUN_LAMPS];
} GunFeedbackSpec;

enum { GUN_EV_RECOIL = 1, GUN_EV_DAMAGE = 2 };

/* What the watcher saw this frame, per player (GUN_EV_* bits). */
typedef struct {
    uint8_t ev[GUN_PLAYERS];
    int ammo[GUN_PLAYERS], life[GUN_PLAYERS];   /* -1: not playing */
} GunFrame;

/* The watcher on its own (tests): state between frames. */
typedef struct {
    int last_ammo[GUN_PLAYERS], last_life[GUN_PLAYERS];
} GunWatch;

void gun_watch_reset(GunWatch *w);
/* One frame: read8 reads a guest byte. A drop in ammo or life while the
 * status says playing is an event; leaving play forgets the counts. */
void gun_watch_frame(GunWatch *w, const GunFeedbackSpec *s, uint8_t (*read8)(uint32_t),
                     GunFrame *out);

/* Auto reload (host_input.c): given a player's ammo (-1: not playing),
 * whether to hold the gun's reload now. An empty gun holds it
 * GUN_AUTO_RELOAD_HOLD_MS (the gun off the screen, then the trigger); still
 * empty after, it waits GUN_AUTO_RELOAD_RETRY_MS before the next try (the
 * game not taking a reload just then). */
#define GUN_AUTO_RELOAD_HOLD_MS  250
#define GUN_AUTO_RELOAD_RETRY_MS 1000
typedef struct {
    uint64_t since, retry;              /* ms; 0: not holding / no wait */
} GunAutoReload;
int gun_auto_reload(GunAutoReload *r, int ammo, uint64_t now_ms);

/* ---- the runtime's calls (jvs.c, host_input.c) ---- */

/* Once per JVS poll frame (switch read): reads the game, sends what changed. */
void gun_feedback_frame(uint8_t (*read8)(uint32_t));
/* The player's ammo as last read (-1: not playing, or a game without it). */
int gun_feedback_ammo(int player);
/* The JVS general outputs the game wrote (lamps). */
void gun_feedback_outputs(const uint8_t *bytes, int n);

/* ---- the outputs (gun_serial.c, gun_netout.c) ---- */

/* A serial gun: opened at 9600 8N1 with DTR on. Its protocol picks the
 * commands: GUN4IR's (GUN4IR, OpenFIRE, RS3 Reaper) or Blamcon's. */
enum { GUN_PROTO_GUN4IR = 0, GUN_PROTO_BLAMCON = 1 };
enum { GUN_CMD_BEGIN, GUN_CMD_SHOT, GUN_CMD_DAMAGE, GUN_CMD_END };
const char *gun_command(int proto, int cmd);

typedef struct GunPort GunPort;
GunPort *gun_port_open(const char *name, char *err, size_t err_size);
int gun_port_write(GunPort *p, const char *s);      /* 1: written */
void gun_port_close(GunPort *p);

/* A gun found by USB ID: its port, protocol and player (0: unknown). */
typedef struct {
    char port[64];
    char what[48];                      /* "OpenFIRE P1", for the log */
    int proto, player;
} GunFound;
/* The guns plugged in, in player order: a player number from the device
 * where it gives one (OpenFIRE's PID, "P1" in a GUN4IR's or Blamcon's
 * name), the rest in port order. Returns how many (at most max). */
int gun_port_detect(GunFound *found, int max);
/* Sorts found[0..n) into player order (gun_port_detect does). */
void gun_found_order(GunFound *found, int n);
/* A player number from "P1".."P4" in a device's name (0: none), and whether
 * a name holds a word, any case (lightgun_input.c names guns the same way). */
int gun_name_player(const char *name);
int gun_name_has(const char *name, const char *word);

/* The MAME network output server. */
typedef struct GunNetout GunNetout;
GunNetout *gun_netout_start(int port, const char *rom, char *err, size_t err_size);
void gun_netout_poll(GunNetout *n);                 /* accept clients */
void gun_netout_set(GunNetout *n, const char *name, int value);  /* "name = value\r" when it changes */
void gun_netout_stop(GunNetout *n);                 /* "mame_stop = 1\r", close */

#endif
