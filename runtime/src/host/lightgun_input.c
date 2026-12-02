/*
 * Light guns as the players' guns (lightgun_input.h).
 *
 * Windows: a hidden window on its own thread takes the mice's Raw Input
 * (RIDEV_INPUTSINK: with or without focus), as the toolkit's mkb_input.c
 * does; a device that moves in absolute positions is a gun. Its USB IDs come
 * from its device path, its name from HidD_GetProductString.
 * Linux: the evdev nodes with absolute X and Y and a left button (not a touch
 * screen or a tablet), opened non-blocking and read at each poll; checked
 * for new ones every two seconds.
 * Elsewhere (macOS): none -- a gun works as the mouse, for one player.
 */
#include "lightgun_input.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gun_feedback.h"           /* gun_name_player, gun_name_has */
#include "chihiro/ch_env.h"
#include "display_settings.h"

/* ---- the rules ---- */

int lightgun_player_hint(unsigned vid, unsigned pid, const char *name)
{
    if (vid == 0xF143 && pid >= 1 && pid <= 4)          /* OpenFIRE: PID = player */
        return (int)pid;
    if (gun_name_has(name, "GUN4IR") || gun_name_has(name, "Blamcon")
            || gun_name_has(name, "OpenFIRE"))
        return gun_name_player(name);
    return 0;
}

void lg_assign_init(LgAssign *a)
{
    int p;
    for (p = 0; p < LG_PLAYERS; p++)
        a->slot[p] = -1;
}

int lg_assign_event(LgAssign *a, int device, int hint, int trigger)
{
    int p;
    for (p = 0; p < LG_PLAYERS; p++)
        if (a->slot[p] == device)
            return p;
    if (hint >= 1 && hint <= LG_PLAYERS && a->slot[hint - 1] < 0) {
        a->slot[hint - 1] = device;
        return hint - 1;
    }
    if (!trigger)
        return -1;
    for (p = 0; p < LG_PLAYERS; p++)
        if (a->slot[p] < 0) {
            a->slot[p] = device;
            return p;
        }
    return -1;
}

static int enabled(void)
{
    const char *v = ch_env("LIGHTGUNS");
    if (!v || !*v)
        v = vc3_setting_get("lightguns=");
    return !(v && (v[0] == '0' || !strcmp(v, "off")));
}

#define LG_MAX 8

#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <hidsdi.h>

static CRITICAL_SECTION s_lock;
static struct {
    HANDLE dev;
    int hint;
    char what[64];
    LightGun g;
} s_dev[LG_MAX];
static int s_ndev;
static LgAssign s_assign;
static int s_injected;              /* <prefix>_LIGHTGUN_INJECTED: SendInput's (tests) */
static volatile int s_ready;        /* the lock is there */

/* A new device: its IDs and name, its player hint. */
static int add_device(HANDLE h)
{
    char path[512] = "";
    UINT n = sizeof path;
    unsigned vid = 0, pid = 0;
    char name[64] = "";
    const char *v;
    int i = s_ndev;

    if (i == LG_MAX)
        return -1;
    if (h && GetRawInputDeviceInfoA(h, RIDI_DEVICENAME, path, &n) != (UINT)-1) {
        HANDLE f;
        v = strstr(path, "VID_");
        if (!v)
            v = strstr(path, "vid_");
        if (v)
            sscanf(v + 4, "%4x", &vid);
        v = strstr(path, "PID_");
        if (!v)
            v = strstr(path, "pid_");
        if (v)
            sscanf(v + 4, "%4x", &pid);
        f = CreateFileA(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            WCHAR w[64];
            if (HidD_GetProductString(f, w, sizeof w))
                WideCharToMultiByte(CP_UTF8, 0, w, -1, name, sizeof name, NULL, NULL);
            CloseHandle(f);
        }
    }
    memset(&s_dev[i], 0, sizeof s_dev[i]);
    s_dev[i].dev = h;
    s_dev[i].hint = lightgun_player_hint(vid, pid, name);
    snprintf(s_dev[i].what, sizeof s_dev[i].what, "%s (%04X:%04X)",
             name[0] ? name : h ? "light gun" : "injected input", vid, pid);
    s_ndev++;
    return i;
}

static void handle_raw(HRAWINPUT hr)
{
    BYTE buf[sizeof(RAWINPUT) + 64];
    UINT size = sizeof buf;
    RAWINPUT *ri = (RAWINPUT *)buf;
    const RAWMOUSE *m;
    USHORT f;
    int i, trig_down, p;

    if (GetRawInputData(hr, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1
            || ri->header.dwType != RIM_TYPEMOUSE)
        return;
    if (!ri->header.hDevice && !s_injected)
        return;                     /* SendInput's: no device */
    m = &ri->data.mouse;
    f = m->usButtonFlags;
    EnterCriticalSection(&s_lock);
    for (i = 0; i < s_ndev && s_dev[i].dev != ri->header.hDevice; i++)
        ;
    if (i == s_ndev) {
        if (!(m->usFlags & MOUSE_MOVE_ABSOLUTE)) {   /* an ordinary mouse */
            LeaveCriticalSection(&s_lock);
            return;
        }
        i = add_device(ri->header.hDevice);
        if (i < 0) {
            LeaveCriticalSection(&s_lock);
            return;
        }
    }
    if (m->usFlags & MOUSE_MOVE_ABSOLUTE) {
        if (m->usFlags & MOUSE_VIRTUAL_DESKTOP) {
            s_dev[i].g.x = GetSystemMetrics(SM_XVIRTUALSCREEN)
                + m->lLastX * (double)GetSystemMetrics(SM_CXVIRTUALSCREEN) / 65536.0;
            s_dev[i].g.y = GetSystemMetrics(SM_YVIRTUALSCREEN)
                + m->lLastY * (double)GetSystemMetrics(SM_CYVIRTUALSCREEN) / 65536.0;
        } else {
            s_dev[i].g.x = m->lLastX * (double)GetSystemMetrics(SM_CXSCREEN) / 65536.0;
            s_dev[i].g.y = m->lLastY * (double)GetSystemMetrics(SM_CYSCREEN) / 65536.0;
        }
        s_dev[i].g.has_pos = 1;
    }
    trig_down = (f & RI_MOUSE_LEFT_BUTTON_DOWN) != 0;
    if (f & RI_MOUSE_LEFT_BUTTON_DOWN)   s_dev[i].g.buttons |= LG_TRIGGER;
    if (f & RI_MOUSE_LEFT_BUTTON_UP)     s_dev[i].g.buttons &= ~LG_TRIGGER;
    if (f & RI_MOUSE_RIGHT_BUTTON_DOWN)  s_dev[i].g.buttons |= LG_RELOAD;
    if (f & RI_MOUSE_RIGHT_BUTTON_UP)    s_dev[i].g.buttons &= ~LG_RELOAD;
    if (f & RI_MOUSE_MIDDLE_BUTTON_DOWN) s_dev[i].g.buttons |= LG_MIDDLE;
    if (f & RI_MOUSE_MIDDLE_BUTTON_UP)   s_dev[i].g.buttons &= ~LG_MIDDLE;
    {
        int was[LG_PLAYERS], k;
        for (k = 0; k < LG_PLAYERS; k++)
            was[k] = s_assign.slot[k];
        p = lg_assign_event(&s_assign, i, s_dev[i].hint, trig_down);
        if (p >= 0 && was[p] != i)
            fprintf(stderr, "[LIGHTGUN] player %d: %s\n", p + 1, s_dev[i].what);
    }
    LeaveCriticalSection(&s_lock);
}

static LRESULT CALLBACK lg_wndproc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_INPUT) {
        handle_raw((HRAWINPUT)l);
        return 0;
    }
    return DefWindowProcA(h, msg, w, l);
}

static DWORD WINAPI lg_thread(LPVOID unused)
{
    WNDCLASSA wc;
    RAWINPUTDEVICE rid;
    HWND hwnd;
    MSG msg;

    (void)unused;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = lg_wndproc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "ChihiroLightGuns";
    RegisterClassA(&wc);
    /* not shown: it is there to take the mice's WM_INPUT */
    hwnd = CreateWindowExA(0, wc.lpszClassName, "lightguns", WS_OVERLAPPED,
                           0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
    if (!hwnd) {
        fprintf(stderr, "[LIGHTGUN] no input window (%lu)\n", (unsigned long)GetLastError());
        return 0;
    }
    memset(&rid, 0, sizeof rid);
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x02;             /* mice: light guns are mice */
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd;
    if (!RegisterRawInputDevices(&rid, 1, sizeof rid)) {
        fprintf(stderr, "[LIGHTGUN] Raw Input refused (%lu)\n", (unsigned long)GetLastError());
        return 0;
    }
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}

void lightgun_start(void)
{
    static int started;
    const char *inj;
    HANDLE t;

    if (started)
        return;
    started = 1;
    if (!enabled())
        return;
    inj = ch_env("LIGHTGUN_INJECTED");
    s_injected = inj && inj[0] == '1';
    InitializeCriticalSection(&s_lock);
    lg_assign_init(&s_assign);
    s_ready = 1;
    t = CreateThread(NULL, 0, lg_thread, NULL, 0, NULL);
    if (t)
        CloseHandle(t);
}

int lightgun_get(int player, LightGun *out)
{
    int d;

    if (!s_ready || player < 0 || player >= LG_PLAYERS)
        return 0;
    EnterCriticalSection(&s_lock);
    d = s_assign.slot[player];
    if (d >= 0)
        *out = s_dev[d].g;
    LeaveCriticalSection(&s_lock);
    return d >= 0;
}

#elif defined(__linux__) && !defined(__ANDROID__)

#include <SDL.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define BITS_LONG (8 * sizeof(long))
#define TEST_BIT(b, a) (((a)[(b) / BITS_LONG] >> ((b) % BITS_LONG)) & 1)

static struct {
    int fd;
    int num;                        /* eventN */
    int hint;
    char what[96];
    int minx, maxx, miny, maxy;
    LightGun g;
} s_dev[LG_MAX];
static int s_ndev, s_on, s_warned;
static LgAssign s_assign;
static time_t s_scanned;

static int is_open(int num)
{
    int i;
    for (i = 0; i < s_ndev; i++)
        if (s_dev[i].num == num)
            return 1;
    return 0;
}

/* Opens the absolute pointers not open yet. */
static void scan(void)
{
    int num;
    for (num = 0; num < 64 && s_ndev < LG_MAX; num++) {
        char path[32], name[80] = "";
        unsigned long ev[(EV_MAX + BITS_LONG) / BITS_LONG] = { 0 };
        unsigned long abs[(ABS_MAX + BITS_LONG) / BITS_LONG] = { 0 };
        unsigned long key[(KEY_MAX + BITS_LONG) / BITS_LONG] = { 0 };
        struct input_absinfo ax, ay;
        struct input_id id;
        int fd, i;

        if (is_open(num))
            continue;
        snprintf(path, sizeof path, "/dev/input/event%d", num);
        fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            if (errno == EACCES && !s_warned) {
                s_warned = 1;
                fprintf(stderr, "[LIGHTGUN] cannot read %s: add your user to the \"input\" group"
                        " for light guns\n", path);
            }
            continue;
        }
        if (ioctl(fd, EVIOCGBIT(0, sizeof ev), ev) < 0 || !TEST_BIT(EV_ABS, ev) || !TEST_BIT(EV_KEY, ev)
                || ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs) < 0
                || ioctl(fd, EVIOCGBIT(EV_KEY, sizeof key), key) < 0
                || !TEST_BIT(ABS_X, abs) || !TEST_BIT(ABS_Y, abs) || !TEST_BIT(BTN_LEFT, key)
                || TEST_BIT(BTN_TOUCH, key) || TEST_BIT(BTN_TOOL_PEN, key)   /* touch, tablet */
                || ioctl(fd, EVIOCGABS(ABS_X), &ax) < 0 || ioctl(fd, EVIOCGABS(ABS_Y), &ay) < 0
                || ax.maximum <= ax.minimum || ay.maximum <= ay.minimum) {
            close(fd);
            continue;
        }
        memset(&id, 0, sizeof id);
        ioctl(fd, EVIOCGID, &id);
        ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
        i = s_ndev++;
        memset(&s_dev[i], 0, sizeof s_dev[i]);
        s_dev[i].fd = fd;
        s_dev[i].num = num;
        s_dev[i].minx = ax.minimum; s_dev[i].maxx = ax.maximum;
        s_dev[i].miny = ay.minimum; s_dev[i].maxy = ay.maximum;
        s_dev[i].hint = lightgun_player_hint(id.vendor, id.product, name);
        snprintf(s_dev[i].what, sizeof s_dev[i].what, "%s (%04X:%04X, event%d)",
                 name[0] ? name : "light gun", id.vendor, id.product, num);
        fprintf(stderr, "[LIGHTGUN] found %s\n", s_dev[i].what);
    }
}

/* The desktop the absolute positions span: every display together. */
static void desktop(double *x0, double *y0, double *w, double *h)
{
    int n = SDL_GetNumVideoDisplays(), i;
    int minx = 0, miny = 0, maxx = 0, maxy = 0;
    for (i = 0; i < n; i++) {
        SDL_Rect r;
        if (SDL_GetDisplayBounds(i, &r) != 0)
            continue;
        if (i == 0 || r.x < minx) minx = r.x;
        if (i == 0 || r.y < miny) miny = r.y;
        if (i == 0 || r.x + r.w > maxx) maxx = r.x + r.w;
        if (i == 0 || r.y + r.h > maxy) maxy = r.y + r.h;
    }
    *x0 = minx; *y0 = miny;
    *w = maxx > minx ? maxx - minx : 1;
    *h = maxy > miny ? maxy - miny : 1;
}

static void read_all(void)
{
    double dx0, dy0, dw, dh;
    int i;

    desktop(&dx0, &dy0, &dw, &dh);
    for (i = 0; i < s_ndev; i++) {
        struct input_event e[32];
        ssize_t n;
        if (s_dev[i].fd < 0)
            continue;
        while ((n = read(s_dev[i].fd, e, sizeof e)) > 0) {
            int k, trig = 0, p, was[LG_PLAYERS], q;
            for (k = 0; k < (int)(n / (ssize_t)sizeof e[0]); k++) {
                LightGun *g = &s_dev[i].g;
                if (e[k].type == EV_ABS && e[k].code == ABS_X) {
                    g->x = dx0 + (e[k].value - s_dev[i].minx) * dw / (s_dev[i].maxx - s_dev[i].minx);
                    g->has_pos = 1;
                } else if (e[k].type == EV_ABS && e[k].code == ABS_Y) {
                    g->y = dy0 + (e[k].value - s_dev[i].miny) * dh / (s_dev[i].maxy - s_dev[i].miny);
                    g->has_pos = 1;
                } else if (e[k].type == EV_KEY) {
                    int bit = e[k].code == BTN_LEFT ? LG_TRIGGER : e[k].code == BTN_RIGHT ? LG_RELOAD
                            : e[k].code == BTN_MIDDLE ? LG_MIDDLE : 0;
                    if (bit && e[k].value)
                        g->buttons |= bit;
                    else if (bit)
                        g->buttons &= ~bit;
                    if (bit == LG_TRIGGER && e[k].value == 1)
                        trig = 1;
                }
            }
            for (q = 0; q < LG_PLAYERS; q++)
                was[q] = s_assign.slot[q];
            p = lg_assign_event(&s_assign, i, s_dev[i].hint, trig);
            if (p >= 0 && was[p] != i)
                fprintf(stderr, "[LIGHTGUN] player %d: %s\n", p + 1, s_dev[i].what);
        }
        if (n < 0 && errno != EAGAIN && errno != EINTR) {   /* unplugged */
            int q;
            close(s_dev[i].fd);
            s_dev[i].fd = -1;
            s_dev[i].num = -1;
            for (q = 0; q < LG_PLAYERS; q++)
                if (s_assign.slot[q] == i)
                    s_assign.slot[q] = -1;
        }
    }
}

void lightgun_start(void)
{
    static int started;
    if (started)
        return;
    started = 1;
    if (!enabled())
        return;
    lg_assign_init(&s_assign);
    s_on = 1;
    scan();
    s_scanned = time(NULL);
}

int lightgun_get(int player, LightGun *out)
{
    int d;
    if (!s_on || player < 0 || player >= LG_PLAYERS)
        return 0;
    if (player == 0) {              /* asked for first at each poll: read, maybe rescan */
        if (time(NULL) - s_scanned >= 2) {
            scan();
            s_scanned = time(NULL);
        }
        read_all();
    }
    d = s_assign.slot[player];
    if (d < 0 || s_dev[d].fd < 0)
        return 0;
    *out = s_dev[d].g;
    return 1;
}

#else   /* macOS, Android: none */

void lightgun_start(void)
{
    (void)enabled;
}

int lightgun_get(int player, LightGun *out)
{
    (void)player;
    (void)out;
    return 0;
}

#endif
