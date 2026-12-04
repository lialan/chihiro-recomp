/* lightgun_test.c - checks of the rules in runtime/src/host/lightgun_input.c:
 * which player a gun names itself, and which player each gun becomes.
 *
 *   clang -Iruntime/src -Iruntime/src/host -o /tmp/lightgun_test \
 *       tests/lightgun_test.c runtime/src/host/lightgun_input.c \
 *       runtime/src/host/gun_serial.c [`sdl2-config --cflags --libs` on Linux] \
 *       && /tmp/lightgun_test
 */
#include <stdio.h>
#include <stdlib.h>

#include "lightgun_input.h"

/* display_settings.c stand-in: every switch on (Controls > Light Guns) */
int vc3_switch_get(int sw) { (void)sw; return 1; }

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* what lightgun_input.c reads its switch through */
const char *ch_env(const char *name) { return getenv(name); }
const char *vc3_setting_get(const char *key) { (void)key; return NULL; }

static void test_hints(void)
{
    CHECK(lightgun_player_hint(0xF143, 1, "OpenFIRE GUN") == 1);
    CHECK(lightgun_player_hint(0xF143, 2, "") == 2);
    CHECK(lightgun_player_hint(0xF143, 0x1234, "OpenFIRE") == 0);        /* a PID set by hand */
    CHECK(lightgun_player_hint(0x2341, 0x8042, "GUN4IR Pro Micro P2") == 2);
    CHECK(lightgun_player_hint(0x3673, 0x0101, "Props3D Blamcon Lightgun - P1") == 1);
    CHECK(lightgun_player_hint(0x16C0, 0x0F38, "SindenLightgun") == 0);  /* by trigger */
    CHECK(lightgun_player_hint(0x046D, 0xC077, "USB Optical Mouse P2") == 0); /* not a gun's name */
}

static void test_assign(void)
{
    LgAssign a;

    lg_assign_init(&a);
    /* gun 0 names no player: moving does not take one, its trigger does */
    CHECK(lg_assign_event(&a, 0, 0, 0) == -1);
    CHECK(lg_assign_event(&a, 0, 0, 1) == 0);
    CHECK(lg_assign_event(&a, 0, 0, 0) == 0);           /* and keeps it */
    /* gun 1 names player 2: it is player 2 at once */
    CHECK(lg_assign_event(&a, 1, 2, 0) == 1);
    /* a third gun: no player left */
    CHECK(lg_assign_event(&a, 2, 0, 1) == -1);

    lg_assign_init(&a);
    /* the gun naming player 1 comes after an unnamed one took it */
    CHECK(lg_assign_event(&a, 0, 0, 1) == 0);
    CHECK(lg_assign_event(&a, 1, 1, 0) == -1);          /* player 1 is taken: waits for its trigger */
    CHECK(lg_assign_event(&a, 1, 1, 1) == 1);           /* then the next free */
}

int main(void)
{
    test_hints();
    test_assign();
    printf("%s (%d failed)\n", fails ? "FAILED" : "all passed", fails);
    return fails != 0;
}
