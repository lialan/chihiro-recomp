/*
 * Serial light guns (gun_feedback.h): open and write a port, and find the
 * guns plugged in by USB ID.
 *
 * Found without asking (a generic ID also needs its name, so nothing else
 * that happens to share the chip gets commands):
 *   OpenFIRE      VID F143, PID = its player number (1-4)
 *   GUN4IR        VID 2341 (Arduino), name with "GUN4IR", "P1".."P4" in it
 *   RS3 Reaper    VID 0483 (STM virtual COM port), name with "Reaper" or "RS3"
 *   Blamcon       VID 3673, name with "Blamcon", "P1".."P4" in it
 * Windows reads the IDs and the device's own name (the bus-reported
 * description) through SetupAPI; Linux reads them from sysfs. Anything else
 * (and macOS) is named by hand: GUN1_PORT=COM5.
 */
#include "gun_feedback.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A player number from "P1".."P4" in a name (0: none). */
int gun_name_player(const char *s)
{
    for (; s && *s; s++)
        if ((s[0] == 'P' || s[0] == 'p') && s[1] >= '1' && s[1] <= '4'
                && (s[2] < '0' || s[2] > '9'))
            return s[1] - '0';
    return 0;
}

int gun_name_has(const char *s, const char *word)
{
    size_t n = strlen(word);
    for (; s && *s; s++) {
        size_t i;
        for (i = 0; i < n && s[i]; i++) {
            char a = s[i], b = word[i];
            if (a >= 'a' && a <= 'z') a -= 32;
            if (b >= 'a' && b <= 'z') b -= 32;
            if (a != b)
                break;
        }
        if (i == n)
            return 1;
    }
    return 0;
}

/* Is this USB device a gun? Fills proto, player and what. */
static int classify(unsigned vid, unsigned pid, const char *name, GunFound *g)
{
    g->proto = GUN_PROTO_GUN4IR;
    g->player = 0;
    if (vid == 0xF143) {
        g->player = pid >= 1 && pid <= 4 ? (int)pid : 0;
        snprintf(g->what, sizeof g->what, "OpenFIRE P%d", g->player);
        return 1;
    }
    if (vid == 0x2341 && gun_name_has(name, "GUN4IR")) {
        g->player = gun_name_player(name);
        snprintf(g->what, sizeof g->what, "GUN4IR%s", g->player ? (g->player == 1 ? " P1" : g->player == 2 ? " P2" : " P3+") : "");
        return 1;
    }
    if (vid == 0x0483 && (gun_name_has(name, "Reaper") || gun_name_has(name, "RS3"))) {
        snprintf(g->what, sizeof g->what, "Retro Shooter RS3");
        return 1;
    }
    if (vid == 0x3673 && gun_name_has(name, "Blamcon")) {
        g->proto = GUN_PROTO_BLAMCON;
        g->player = gun_name_player(name);
        snprintf(g->what, sizeof g->what, "Blamcon");
        return 1;
    }
    return 0;
}

static int by_port(const void *a, const void *b)
{
    const GunFound *x = a, *y = b;
    size_t lx = strlen(x->port), ly = strlen(y->port);
    /* COM9 before COM10: shorter first, then by name */
    return lx != ly ? (lx < ly ? -1 : 1) : strcmp(x->port, y->port);
}

void gun_found_order(GunFound *f, int n)
{
    GunFound out[16];
    int used[16] = { 0 }, slot, i, k = 0;

    if (n > 16)
        n = 16;
    qsort(f, (size_t)n, sizeof *f, by_port);
    /* players the guns name first, each in its place; then the rest */
    for (slot = 1; slot <= n; slot++) {
        int got = -1;
        for (i = 0; i < n && got < 0; i++)
            if (!used[i] && f[i].player == slot)
                got = i;
        for (i = 0; i < n && got < 0; i++)
            if (!used[i] && f[i].player == 0)
                got = i;
        if (got < 0)
            break;
        used[got] = 1;
        out[k++] = f[got];
    }
    for (i = 0; i < n; i++)          /* players beyond n: keep, at the end */
        if (!used[i])
            out[k++] = f[i];
    memcpy(f, out, sizeof *f * (size_t)k);
}

#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <devguid.h>
#include <devpkey.h>
#include <setupapi.h>

struct GunPort { HANDLE h; };

GunPort *gun_port_open(const char *name, char *err, size_t err_size)
{
    char path[80];
    DCB dcb;
    COMMTIMEOUTS to;
    GunPort *p;
    HANDLE h;

    snprintf(path, sizeof path, "\\\\.\\%s", name);
    h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        snprintf(err, err_size, "error %lu", (unsigned long)GetLastError());
        return NULL;
    }
    memset(&dcb, 0, sizeof dcb);
    dcb.DCBlength = sizeof dcb;
    GetCommState(h, &dcb);
    dcb.BaudRate = CBR_9600;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutxCtsFlow = dcb.fOutxDsrFlow = dcb.fDsrSensitivity = FALSE;
    dcb.fOutX = dcb.fInX = FALSE;
    memset(&to, 0, sizeof to);
    to.WriteTotalTimeoutConstant = 50;     /* never hold the game up */
    if (!SetCommState(h, &dcb) || !SetCommTimeouts(h, &to)) {
        snprintf(err, err_size, "cannot set up the port (error %lu)", (unsigned long)GetLastError());
        CloseHandle(h);
        return NULL;
    }
    p = malloc(sizeof *p);
    if (!p) {
        CloseHandle(h);
        snprintf(err, err_size, "out of memory");
        return NULL;
    }
    p->h = h;
    return p;
}

int gun_port_write(GunPort *p, const char *s)
{
    DWORD n = (DWORD)strlen(s), put = 0;
    return WriteFile(p->h, s, n, &put, NULL) && put == n;
}

void gun_port_close(GunPort *p)
{
    if (p) {
        CloseHandle(p->h);
        free(p);
    }
}

int gun_port_detect(GunFound *found, int max)
{
    HDEVINFO set = SetupDiGetClassDevsA(&GUID_DEVCLASS_PORTS, NULL, NULL, DIGCF_PRESENT);
    SP_DEVINFO_DATA d;
    DWORD i;
    int n = 0;

    if (set == INVALID_HANDLE_VALUE)
        return 0;
    for (i = 0; n < max; i++) {
        char id[256], port[64], name[128] = "";
        WCHAR wname[128];
        DEVPROPTYPE type;
        DWORD size = sizeof port;
        unsigned vid = 0, pid = 0;
        const char *v;
        HKEY key;

        d.cbSize = sizeof d;
        if (!SetupDiEnumDeviceInfo(set, i, &d))
            break;
        if (!SetupDiGetDeviceInstanceIdA(set, &d, id, sizeof id, NULL))
            continue;
        v = strstr(id, "VID_");
        if (!v || sscanf(v, "VID_%4x&PID_%4x", &vid, &pid) != 2)
            continue;
        key = SetupDiOpenDevRegKey(set, &d, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if (key == INVALID_HANDLE_VALUE)
            continue;
        port[0] = 0;
        if (RegQueryValueExA(key, "PortName", NULL, NULL, (BYTE *)port, &size) != ERROR_SUCCESS)
            port[0] = 0;
        RegCloseKey(key);
        if (!port[0])
            continue;
        /* the device's own name ("GUN4IR Pro Micro P1"), as it reports it */
        if (SetupDiGetDevicePropertyW(set, &d, &DEVPKEY_Device_BusReportedDeviceDesc, &type,
                                      (BYTE *)wname, sizeof wname, NULL, 0))
            WideCharToMultiByte(CP_UTF8, 0, wname, -1, name, sizeof name, NULL, NULL);
        if (!classify(vid, pid, name, &found[n]))
            continue;
        snprintf(found[n].port, sizeof found[n].port, "%s", port);
        n++;
    }
    SetupDiDestroyDeviceInfoList(set);
    gun_found_order(found, n);
    return n;
}

#else   /* POSIX */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

struct GunPort { int fd; };

GunPort *gun_port_open(const char *name, char *err, size_t err_size)
{
    struct termios t;
    GunPort *p;
    int fd = open(name, O_RDWR | O_NOCTTY | O_NONBLOCK), bits = TIOCM_DTR | TIOCM_RTS;

    if (fd < 0) {
        snprintf(err, err_size, "%s", strerror(errno));
        return NULL;
    }
    if (tcgetattr(fd, &t) == 0) {      /* a pty (tests) or a tty */
        cfmakeraw(&t);
        cfsetispeed(&t, B9600);
        cfsetospeed(&t, B9600);
        t.c_cflag |= CLOCAL | CREAD;
        tcsetattr(fd, TCSANOW, &t);
        ioctl(fd, TIOCMBIS, &bits);    /* DTR on: the gun listens */
    }
    p = malloc(sizeof *p);
    if (!p) {
        close(fd);
        snprintf(err, err_size, "out of memory");
        return NULL;
    }
    p->fd = fd;
    return p;
}

int gun_port_write(GunPort *p, const char *s)
{
    size_t n = strlen(s);
    while (n) {
        ssize_t w = write(p->fd, s, n);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            return errno == EAGAIN;    /* full for now: drop it, keep the gun */
        }
        s += w;
        n -= (size_t)w;
    }
    return 1;
}

void gun_port_close(GunPort *p)
{
    if (p) {
        close(p->fd);
        free(p);
    }
}

#if defined(__linux__)
static int read_line(const char *path, char *out, size_t n)
{
    FILE *f = fopen(path, "r");
    size_t len;
    if (!f)
        return 0;
    if (!fgets(out, (int)n, f))
        out[0] = 0;
    fclose(f);
    len = strlen(out);
    while (len && (out[len - 1] == '\n' || out[len - 1] == '\r'))
        out[--len] = 0;
    return 1;
}

int gun_port_detect(GunFound *found, int max)
{
    DIR *dir = opendir("/sys/class/tty");
    struct dirent *e;
    int n = 0;

    if (!dir)
        return 0;
    while ((e = readdir(dir)) && n < max) {
        char link[PATH_MAX], path[PATH_MAX + 64], vid_s[16], pid_s[16], name[128] = "", man[64] = "";
        unsigned vid, pid;

        if (strncmp(e->d_name, "ttyACM", 6) && strncmp(e->d_name, "ttyUSB", 6))
            continue;
        /* /sys/class/tty/ttyACM0/device is the USB interface; its parent
         * the device, with the IDs and names */
        snprintf(link, sizeof link, "/sys/class/tty/%s/device/..", e->d_name);
        snprintf(path, sizeof path, "%s/idVendor", link);
        if (!read_line(path, vid_s, sizeof vid_s)) {
            snprintf(link, sizeof link, "/sys/class/tty/%s/device/../..", e->d_name);   /* ttyUSB */
            snprintf(path, sizeof path, "%s/idVendor", link);
            if (!read_line(path, vid_s, sizeof vid_s))
                continue;
        }
        snprintf(path, sizeof path, "%s/idProduct", link);
        if (!read_line(path, pid_s, sizeof pid_s))
            continue;
        snprintf(path, sizeof path, "%s/product", link);
        read_line(path, name, sizeof name);
        snprintf(path, sizeof path, "%s/manufacturer", link);
        read_line(path, man, sizeof man);
        if (strlen(name) + strlen(man) + 2 < sizeof name && man[0]) {   /* "Props3D Blamcon..." */
            char both[128];
            snprintf(both, sizeof both, "%s %s", man, name);
            snprintf(name, sizeof name, "%s", both);
        }
        vid = (unsigned)strtoul(vid_s, NULL, 16);
        pid = (unsigned)strtoul(pid_s, NULL, 16);
        if (!classify(vid, pid, name, &found[n]))
            continue;
        snprintf(found[n].port, sizeof found[n].port, "/dev/%s", e->d_name);
        n++;
    }
    closedir(dir);
    gun_found_order(found, n);
    return n;
}
#else
int gun_port_detect(GunFound *found, int max)
{
    (void)found; (void)max;     /* macOS: named by hand (GUN1_PORT=/dev/cu.usbmodem...) */
    (void)classify;
    return 0;
}
#endif

#endif
