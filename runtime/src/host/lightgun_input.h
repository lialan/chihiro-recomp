/* Light guns as the players' guns (lightgun_input.c): each gun read on its
 * own, so two guns aim two players.
 *
 * A light gun reaches the computer as a mouse that reports where it points
 * (absolute positions); every such mouse moves the one cursor, so SDL cannot
 * tell two apart. Windows reads them through Raw Input, Linux through evdev
 * (/dev/input/event*: the user needs to be in the "input" group). An ordinary
 * mouse (relative movement) is never taken for a gun and keeps working.
 *
 * Which player a gun is: the player the gun itself names (OpenFIRE's USB
 * product ID; "P1".."P4" in a GUN4IR's or Blamcon's name), else the next
 * free player when its trigger is first pulled. <prefix>_LIGHTGUNS=0 (or
 * lightguns=0 in the settings file) turns it off.
 */
#ifndef CHIHIRO_LIGHTGUN_INPUT_H
#define CHIHIRO_LIGHTGUN_INPUT_H

#define LG_PLAYERS 2

enum { LG_TRIGGER = 1, LG_RELOAD = 2, LG_MIDDLE = 4 };

typedef struct {
    double x, y;            /* where it points, desktop pixels (Windows: physical) */
    int has_pos;            /* 0: no position seen yet */
    int buttons;            /* LG_* held */
} LightGun;

/* Starts reading (once; later calls do nothing). */
void lightgun_start(void);
/* The gun that is the player's, read now: 1 and *out, or 0 (none). */
int lightgun_get(int player, LightGun *out);

/* ---- the rules, on their own (tests) ---- */

/* The player a gun names itself (1..4), from its USB IDs and name; 0: none. */
int lightgun_player_hint(unsigned vid, unsigned pid, const char *name);

/* Players' guns: slot[p] the device that is player p's, or -1. */
typedef struct { int slot[LG_PLAYERS]; } LgAssign;
void lg_assign_init(LgAssign *a);
/* A gun was heard from (trigger: its trigger went down). Returns the
 * player it is now (0-based), or -1 if it has none (yet). */
int lg_assign_event(LgAssign *a, int device, int hint, int trigger);

#endif
