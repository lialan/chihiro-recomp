/*
 * MAME network outputs (gun_feedback.h): what MAME's "-output network" sends,
 * on 127.0.0.1 only. A client (Sinden's driver, MAMEHooker, OutputHooker,
 * QMamehook) connects and reads text lines ending in \r:
 *
 *     mame_start = hotd3
 *     P1_CtmRecoil = 1
 *     P1_CtmRecoil = 0
 *     ...
 *     mame_stop = 1
 *
 * A value goes out when it changes; a client that connects late gets every
 * current value after mame_start. Nothing here blocks: the listener and the
 * clients are non-blocking, and a client that cannot keep up is dropped.
 */
#include "gun_feedback.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define BAD_SOCK INVALID_SOCKET
#define close_sock closesocket
#define SEND_FLAGS 0
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define BAD_SOCK (-1)
#define close_sock close
#if defined(MSG_NOSIGNAL)
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif
#endif

#define MAX_CLIENTS 4
#define MAX_VALUES 48

struct GunNetout {
    sock_t listener;
    sock_t client[MAX_CLIENTS];
    char rom[32];
    struct { char name[32]; int value; } v[MAX_VALUES];
    int nv;
};

static void nonblocking(sock_t s)
{
#if defined(_WIN32)
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#if defined(SO_NOSIGPIPE)
    { int on = 1; setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on); }
#endif
#endif
}

/* All of line to client i, or the client is dropped. */
static void send_line(GunNetout *n, int i, const char *line)
{
    size_t len = strlen(line);
    while (len) {
        int w = (int)send(n->client[i], line, (int)len, SEND_FLAGS);
        if (w <= 0) {
            close_sock(n->client[i]);
            n->client[i] = BAD_SOCK;
            return;
        }
        line += w;
        len -= (size_t)w;
    }
}

static void broadcast(GunNetout *n, const char *line)
{
    int i;
    for (i = 0; i < MAX_CLIENTS; i++)
        if (n->client[i] != BAD_SOCK)
            send_line(n, i, line);
}

GunNetout *gun_netout_start(int port, const char *rom, char *err, size_t err_size)
{
    struct sockaddr_in a;
    GunNetout *n;
    sock_t s;
    int i, on = 1;

#if defined(_WIN32)
    static int wsa;
    WSADATA wd;
    if (!wsa) {
        if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) {
            snprintf(err, err_size, "no Winsock");
            return NULL;
        }
        wsa = 1;
    }
#endif
    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == BAD_SOCK) {
        snprintf(err, err_size, "no socket");
        return NULL;
    }
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof on);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);     /* this machine only */
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0 || listen(s, MAX_CLIENTS) != 0) {
        snprintf(err, err_size, "port %d is in use", port);
        close_sock(s);
        return NULL;
    }
    nonblocking(s);
    n = calloc(1, sizeof *n);
    if (!n) {
        close_sock(s);
        snprintf(err, err_size, "out of memory");
        return NULL;
    }
    n->listener = s;
    for (i = 0; i < MAX_CLIENTS; i++)
        n->client[i] = BAD_SOCK;
    snprintf(n->rom, sizeof n->rom, "%s", rom);
    return n;
}

void gun_netout_poll(GunNetout *n)
{
    for (;;) {
        char line[64];
        sock_t c = accept(n->listener, NULL, NULL);
        int i, k;
        if (c == BAD_SOCK)
            return;
        for (i = 0; i < MAX_CLIENTS && n->client[i] != BAD_SOCK; i++)
            ;
        if (i == MAX_CLIENTS) {         /* full: turn it away */
            close_sock(c);
            continue;
        }
        nonblocking(c);
        n->client[i] = c;
        snprintf(line, sizeof line, "mame_start = %s\r", n->rom);
        send_line(n, i, line);
        for (k = 0; k < n->nv && n->client[i] != BAD_SOCK; k++) {
            snprintf(line, sizeof line, "%s = %d\r", n->v[k].name, n->v[k].value);
            send_line(n, i, line);
        }
    }
}

void gun_netout_set(GunNetout *n, const char *name, int value)
{
    char line[64];
    int k;

    for (k = 0; k < n->nv && strcmp(n->v[k].name, name); k++)
        ;
    if (k < n->nv && n->v[k].value == value)
        return;
    if (k == n->nv) {
        if (n->nv == MAX_VALUES)
            return;
        snprintf(n->v[k].name, sizeof n->v[k].name, "%s", name);
        n->nv++;
    }
    n->v[k].value = value;
    snprintf(line, sizeof line, "%s = %d\r", name, value);
    broadcast(n, line);
}

void gun_netout_stop(GunNetout *n)
{
    int i;
    if (!n)
        return;
    broadcast(n, "mame_stop = 1\r");
    for (i = 0; i < MAX_CLIENTS; i++)
        if (n->client[i] != BAD_SOCK)
            close_sock(n->client[i]);
    close_sock(n->listener);
    free(n);
}
