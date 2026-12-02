/* gun_feedback_test.c - checks of runtime/src/host/gun_feedback.c and its
 * outputs (gun_serial.c, gun_netout.c), POSIX:
 *
 *   clang -Iruntime/src -Iruntime/src/host -Iexternal/xboxrecomp/include \
 *       -o /tmp/gun_feedback_test tests/gun_feedback_test.c \
 *       runtime/src/host/gun_feedback.c runtime/src/host/gun_serial.c \
 *       runtime/src/host/gun_netout.c runtime/src/host/display_settings.c \
 *       [-lutil on Linux] && /tmp/gun_feedback_test
 *
 * The watcher against a made-up game's memory; the commands; the order
 * found guns take; then the runtime's path whole: a stub profile, a pty as
 * player 1's gun (named in the environment), a TCP client on the network
 * outputs at the port the settings file names. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <util.h>
#else
#include <pty.h>
#endif

#include "gun_feedback.h"
#include "display_settings.h"
#include "chihiro/chihiro_profile.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* ---- the made-up game ---- */

static uint8_t g_mem[0x100];
static uint8_t read8(uint32_t a) { return g_mem[a & 0xFF]; }

enum { ST1 = 0x10, AM1 = 0x11, LF1 = 0x12, ST2 = 0x20, AM2 = 0x21, LF2 = 0x22, PLAYING = 5 };

static const GunFeedbackSpec k_spec = {
    .rom = "test",
    .status = { ST1, ST2 }, .ammo = { AM1, AM2 }, .life = { LF1, LF2 },
    .in_game = PLAYING,
    .lamps = { { "P1_LmpStart", 7 }, { "P2_LmpStart", 4 } },
};

/* ---- the runtime's pieces the glue calls ---- */

static ChihiroProfile g_profile;
const ChihiroProfile *chihiro_profile(void) { return &g_profile; }
const ChihiroProfile *chihiro_game(void) { return &g_profile; }
const char *ch_env(const char *name) { return getenv(name); }
const char *ch_env_prefix(void) { return "TEST"; }

static void test_watch(void)
{
    GunWatch w;
    GunFrame f;

    memset(g_mem, 0, sizeof g_mem);
    gun_watch_reset(&w);
    gun_watch_frame(&w, &k_spec, read8, &f);
    CHECK(!f.ev[0] && !f.ev[1] && f.ammo[0] == -1);        /* nobody playing */

    g_mem[ST1] = PLAYING; g_mem[AM1] = 6; g_mem[LF1] = 3;
    gun_watch_frame(&w, &k_spec, read8, &f);
    CHECK(!f.ev[0] && f.ammo[0] == 6 && f.life[0] == 3);   /* first look: no event */

    g_mem[AM1] = 5;                                        /* a shot */
    gun_watch_frame(&w, &k_spec, read8, &f);
    CHECK(f.ev[0] == GUN_EV_RECOIL && !f.ev[1]);

    gun_watch_frame(&w, &k_spec, read8, &f);
    CHECK(!f.ev[0]);                                       /* once per shot */

    g_mem[AM1] = 6;                                        /* a reload */
    gun_watch_frame(&w, &k_spec, read8, &f);
    CHECK(!f.ev[0]);

    g_mem[AM1] = 5; g_mem[LF1] = 2;                        /* a shot and a hit together */
    gun_watch_frame(&w, &k_spec, read8, &f);
    CHECK(f.ev[0] == (GUN_EV_RECOIL | GUN_EV_DAMAGE));

    g_mem[ST1] = 4;                                        /* out of play (game over) */
    gun_watch_frame(&w, &k_spec, read8, &f);
    CHECK(!f.ev[0] && f.ammo[0] == -1);
    g_mem[ST1] = PLAYING; g_mem[AM1] = 3;                  /* a new game: no recoil for 5 -> 3 */
    gun_watch_frame(&w, &k_spec, read8, &f);
    CHECK(!f.ev[0]);

    g_mem[ST2] = PLAYING; g_mem[AM2] = 9; g_mem[LF2] = 1;  /* player 2 on their own */
    gun_watch_frame(&w, &k_spec, read8, &f);
    g_mem[AM2] = 8;
    gun_watch_frame(&w, &k_spec, read8, &f);
    CHECK(!f.ev[0] && f.ev[1] == GUN_EV_RECOIL);
}

/* Auto reload: hold while empty, give up after the hold, retry later,
 * forget it all once loaded or out of play. */
static void test_auto_reload(void)
{
    GunAutoReload r = { 0, 0 };
    const uint64_t H = GUN_AUTO_RELOAD_HOLD_MS, R = GUN_AUTO_RELOAD_RETRY_MS;

    CHECK(!gun_auto_reload(&r, -1, 1000));                 /* not playing */
    CHECK(!gun_auto_reload(&r, 6, 1000));                  /* loaded */
    CHECK(gun_auto_reload(&r, 0, 1000));                   /* empty: hold */
    CHECK(gun_auto_reload(&r, 0, 1000 + H - 1));
    CHECK(!gun_auto_reload(&r, 6, 1000 + H - 1 + 16));     /* refilled: let go */
    CHECK(gun_auto_reload(&r, 0, 5000));                   /* empty again: at once */
    CHECK(!gun_auto_reload(&r, 0, 5000 + H));              /* not taken: give up */
    CHECK(!gun_auto_reload(&r, 0, 5000 + H + R - 1));      /* ... for a while */
    CHECK(gun_auto_reload(&r, 0, 5000 + H + R));           /* then again */
    CHECK(!gun_auto_reload(&r, -1, 5000 + H + R + 16));    /* game over: reset */
    CHECK(gun_auto_reload(&r, 0, 5000 + H + R + 32));      /* next game: no wait */
}

static void test_commands(void)
{
    CHECK(!strcmp(gun_command(GUN_PROTO_GUN4IR, GUN_CMD_SHOT), "F0x2x0\n"));
    CHECK(!strcmp(gun_command(GUN_PROTO_GUN4IR, GUN_CMD_DAMAGE), "F1x2x0\n"));
    CHECK(!strncmp(gun_command(GUN_PROTO_GUN4IR, GUN_CMD_BEGIN), "S6\n", 3));
    CHECK(strstr(gun_command(GUN_PROTO_GUN4IR, GUN_CMD_END), "E\n") != NULL);
    CHECK(!strcmp(gun_command(GUN_PROTO_BLAMCON, GUN_CMD_SHOT), "FB.0.1+"));
}

static void test_order(void)
{
    GunFound f[3] = {
        { "COM10", "a", GUN_PROTO_GUN4IR, 0 },
        { "COM3", "b", GUN_PROTO_GUN4IR, 2 },
        { "COM4", "c", GUN_PROTO_GUN4IR, 0 },
    };
    gun_found_order(f, 3);
    /* P2 says so; P1 is the first unnamed by port order (COM4 < COM10) */
    CHECK(!strcmp(f[0].port, "COM4"));
    CHECK(!strcmp(f[1].port, "COM3"));
    CHECK(!strcmp(f[2].port, "COM10"));
}

/* What arrived on fd within ms, appended to buf. */
static void drain(int fd, char *buf, size_t cap, int ms)
{
    struct pollfd p = { fd, POLLIN, 0 };
    size_t len = strlen(buf);
    while (poll(&p, 1, ms) > 0) {
        ssize_t r = read(fd, buf + len, cap - 1 - len);
        if (r <= 0)
            break;
        len += (size_t)r;
        buf[len] = 0;
        ms = 50;
    }
}

static void test_runtime(void)
{
    char slave[128], port_s[16], serial[1024] = "", net[2048] = "";
    struct sockaddr_in a;
    int master, sfd, cli, port = 20000 + (int)(getpid() % 20000), flags;

    if (openpty(&master, &sfd, slave, NULL, NULL) != 0) {
        printf("FAIL: no pty\n");
        fails++;
        return;
    }
    snprintf(port_s, sizeof port_s, "%d", port);
    setenv("GUN1_PORT", slave, 1);
    {   /* the rest from a settings file, as the menus save it */
        char dir[] = "/tmp/gunfb.XXXXXX", path[64];
        FILE *f;
        if (mkdtemp(dir)) {
            setenv("CONFIG_DIR", dir, 1);
            snprintf(path, sizeof path, "%s/settings", dir);
            f = fopen(path, "w");
            if (f) {
                fprintf(f, "aspect=4:3\ngun2_port=off\ngun_netout_port=%s\nrecoil=1\n", port_s);
                fclose(f);
            }
        }
    }
    g_profile.id = "test";
    g_profile.feedback = k_spec;
    memset(g_mem, 0, sizeof g_mem);

    gun_feedback_frame(read8);                     /* starts: opens the gun, the server */
    drain(master, serial, sizeof serial, 200);
    CHECK(!strncmp(serial, "S6\n", 3));

    cli = socket(AF_INET, SOCK_STREAM, 0);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(connect(cli, (struct sockaddr *)&a, sizeof a) == 0);

    g_mem[ST1] = PLAYING; g_mem[AM1] = 6; g_mem[LF1] = 3;
    gun_feedback_frame(read8);                     /* accepts the client; first look */
    {
        uint8_t lamps = 0x80;                      /* P1's start lamp on */
        gun_feedback_outputs(&lamps, 1);
    }
    g_mem[AM1] = 5;
    gun_feedback_frame(read8);                     /* the shot */
    usleep(30000);
    gun_feedback_frame(read8);                     /* 20 ms on: the recoil output back to 0 */
    g_mem[LF1] = 2;
    gun_feedback_frame(read8);                     /* the hit */

    serial[0] = 0;
    drain(master, serial, sizeof serial, 200);
    CHECK(!strcmp(serial, "F0x2x0\nF1x2x0\n"));

    flags = fcntl(cli, F_GETFL, 0);
    fcntl(cli, F_SETFL, flags | O_NONBLOCK);
    drain(cli, net, sizeof net, 200);
    CHECK(!strncmp(net, "mame_start = test\r", 18));
    CHECK(strstr(net, "P1_LmpStart = 1\r") != NULL);
    CHECK(strstr(net, "P1_CtmRecoil = 1\rP1_CtmRecoil = 0\r") || strstr(net, "P1_CtmRecoil = 1\r"));
    CHECK(strstr(net, "P1_CtmRecoil = 0\r") != NULL);
    CHECK(strstr(net, "P1_Damaged = 1\r") != NULL);
    CHECK(strstr(net, "P1_Ammo = 5\r") != NULL);
    CHECK(strstr(net, "P1_Life = 2\r") != NULL);
    CHECK(gun_feedback_ammo(0) == 5);              /* what auto reload reads */
    CHECK(gun_feedback_ammo(1) == -1);             /* player 2 not playing */
    if (fails)
        printf("serial: %s\nnet: %s\n", serial, net);

    /* The menu's switches, live: outputs off closes the client; recoil off
     * hands the gun back (its end command); both back on reopen them. */
    vc3_switch_set(VC3_SW_GUN_NETOUT, 0);
    vc3_switch_set(VC3_SW_RECOIL, 0);
    serial[0] = 0;
    gun_feedback_frame(read8);
    drain(master, serial, sizeof serial, 200);
    CHECK(strstr(serial, "E\n") != NULL);
    {
        char b2[64];
        ssize_t r;
        int tries = 0;
        do {
            r = recv(cli, b2, sizeof b2, 0);
        } while (r > 0 || (r < 0 && errno == EAGAIN && ++tries < 50 && usleep(10000) == 0));
        CHECK(r == 0);                             /* closed by the server */
    }
    vc3_switch_set(VC3_SW_RECOIL, 1);
    vc3_switch_set(VC3_SW_GUN_NETOUT, 1);
    serial[0] = 0;
    gun_feedback_frame(read8);
    drain(master, serial, sizeof serial, 200);
    CHECK(!strncmp(serial, "S6\n", 3));            /* the gun taken again */
    close(cli);
    cli = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(connect(cli, (struct sockaddr *)&a, sizeof a) == 0);   /* the server again */
    close(cli);
    close(master);
    close(sfd);
}

int main(void)
{
    test_watch();
    test_auto_reload();
    test_commands();
    test_order();
    test_runtime();
    printf("%s (%d failed)\n", fails ? "FAILED" : "all passed", fails);
    return fails != 0;
}
