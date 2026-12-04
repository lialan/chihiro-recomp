/*
 * The Display and Controls menus on Windows, as macos_menu.m on the Mac:
 *
 *   Display > Internal Resolution > 1x (640x480), 1.5x, 2x, 3x, 4x (2560x1920)
 *   Display > Aspect Ratio        > 4:3 / 16:9
 *   Display > Frame Rate          > 60 fps / 120 fps, Toggle (F10)
 *   Display > Fullscreen (F11)
 *   Controls > one item per cabinet action showing its key; choosing one
 *              takes the next key pressed in the game window (Escape: no
 *              key). Reset Keys to Defaults.
 *
 * a Win32 menu bar on the SDL window. The toolkit's window calls
 * vc3_menu_install on the main thread once it is up (xbox_HostWindowOnOpen);
 * this sets the menu and subclasses the window procedure, so the items'
 * WM_COMMAND, the checks (refreshed at WM_INITMENUPOPUP, so F10 pressed in
 * the game shows up) and the bar's hiding in fullscreen are all handled on
 * that thread, beside SDL's own messages. The items only set a value
 * (display_settings.c), an atomic the executor reads at its next flip; the
 * setting is saved there too.
 *
 * The keyboard never opens the bar (SC_KEYMENU is swallowed): F10 is the
 * frame-rate toggle and Alt+Enter is fullscreen, and Windows would take
 * either into the menu. The mouse opens it.
 */
#if defined(_WIN32)
#include <windows.h>
#include <stdio.h>
#include <SDL.h>
#include <SDL_syswm.h>

#include "display_settings.h"
#include "host_input.h"

extern void *xbox_HostWindowSdl(void);   /* fb_present_sdl.c */

enum {
    ID_SCALE = 1000,        /* + tenths (10, 15, 20, 30, 40) */
    ID_ASPECT = 1100,       /* + 0 (4:3) / 1 (16:9) */
    ID_RATE = 1200,         /* + fps (60, 120) */
    ID_RATE_TOGGLE = 1400,
    ID_FULLSCREEN = 1401,
    ID_GUN_BORDER = 1402,
    ID_SWITCH = 1700,       /* + VC3_SW_* */
    ID_PRESS = 1800,        /* + VC3_PRESS_* */
    ID_KEY = 1500,          /* + action */
    ID_KEY_DEFAULTS = 1600,
};

static const int k_tenths[] = { 10, 15, 20, 30, 40 };
static const int k_rates[] = { 60, 120 };

static HWND s_hwnd;
static HMENU s_bar, s_controls, s_display, s_arcade;
static WNDPROC s_old_proc;
static int s_bar_shown;

static SDL_Window *sdl_window(void)
{
    return (SDL_Window *)xbox_HostWindowSdl();
}

static int fullscreen(void)
{
    SDL_Window *w = sdl_window();
    return w && (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN);
}

static void wide_item(HMENU m, UINT id, const char *utf8)
{
    wchar_t buf[160];
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, (int)(sizeof buf / sizeof buf[0]));
    AppendMenuW(m, MF_STRING, id, buf);
}

static void set_title(HMENU m, UINT id, const char *utf8)
{
    wchar_t buf[160];
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, (int)(sizeof buf / sizeof buf[0]));
    ModifyMenuW(m, id, MF_BYCOMMAND | MF_STRING, id, buf);
}

static void check(HMENU m, UINT id, int on)
{
    CheckMenuItem(m, id, MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
}

/* The checks and the key titles, as validateMenuItem: does on the Mac. */
static void refresh(void)
{
    char t[160];
    int i;

    for (i = 0; i < (int)(sizeof k_tenths / sizeof k_tenths[0]); i++)
        check(s_display, ID_SCALE + k_tenths[i], vc3_scale10_get() == k_tenths[i]);
    check(s_display, ID_ASPECT + 0, !vc3_wide_get());
    check(s_display, ID_ASPECT + 1, vc3_wide_get());
    for (i = 0; i < (int)(sizeof k_rates / sizeof k_rates[0]); i++)
        check(s_display, ID_RATE + k_rates[i], vc3_fps_get() == k_rates[i]);
    check(s_display, ID_FULLSCREEN, fullscreen());
    check(s_display, ID_GUN_BORDER, vc3_gun_border_get() > 0);
    for (i = VC3_SW_AUTO_RELOAD; i <= VC3_SW_CROSSHAIR; i++)
        check(s_controls, ID_SWITCH + i, vc3_switch_get(i));
    check(s_arcade, ID_SWITCH + VC3_SW_SOUND, vc3_switch_get(VC3_SW_SOUND));
    {
        const char *k = vc3_key_name(VC3_KEY_FPS);
        snprintf(t, sizeof t, *k ? "Toggle 60/120 fps\t%s" : "Toggle 60/120 fps", k);
        set_title(s_display, ID_RATE_TOGGLE, t);
    }
    for (i = 0; i < VC3_KEY_COUNT; i++) {
        const char *k = vc3_key_name(i);
        snprintf(t, sizeof t, "%s:  %s", vc3_key_action_name(i),
                 vc3_key_learning() == i ? "press a key in the game window..."
                 : *k ? k : "(none)");
        set_title(s_controls, ID_KEY + i, t);
    }
}

/* The bar in a window, none in fullscreen: called whenever the size may
 * have changed (a fullscreen switch arrives as WM_SIZE). */
static void sync_bar(void)
{
    int want = !fullscreen();
    if (want == s_bar_shown)
        return;
    s_bar_shown = want;
    SetMenu(s_hwnd, want ? s_bar : NULL);
}

/* Hide Mouse Cursor: SDL hides it over the game only, so the menu bar
 * keeps its arrow. On this thread, the window's. */
static void apply_cursor(void)
{
    SDL_ShowCursor(vc3_switch_get(VC3_SW_HIDE_CURSOR) || vc3_switch_get(VC3_SW_CROSSHAIR)
                   ? SDL_DISABLE : SDL_ENABLE);
}

static void command(UINT id)
{
    if (id >= ID_SCALE && id < ID_SCALE + 100)
        vc3_scale10_set((int)(id - ID_SCALE));
    else if (id >= ID_ASPECT && id < ID_ASPECT + 2)
        vc3_wide_set((int)(id - ID_ASPECT));
    else if (id >= ID_RATE && id < ID_RATE + 200)
        vc3_fps_set((int)(id - ID_RATE));
    else if (id == ID_RATE_TOGGLE)
        vc3_fps_toggle();
    else if (id == ID_GUN_BORDER)
        vc3_gun_border_set(vc3_gun_border_get() > 0 ? 0 : 2);
    else if (id >= ID_SWITCH && id < ID_SWITCH + VC3_SW_COUNT) {
        vc3_switch_set((int)(id - ID_SWITCH), !vc3_switch_get((int)(id - ID_SWITCH)));
        apply_cursor();
    }
    else if (id >= ID_PRESS && id < ID_PRESS + VC3_PRESS_COUNT)
        vc3_input_press((int)(id - ID_PRESS));
    else if (id == ID_FULLSCREEN) {
        SDL_Window *w = sdl_window();
        if (w) {
            int on = !fullscreen();
            SDL_SetWindowFullscreen(w, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            vc3_fullscreen_save(on);    /* the next start opens the same way */
        }
    } else if (id >= ID_KEY && id < ID_KEY + VC3_KEY_COUNT)
        vc3_key_learn((int)(id - ID_KEY));
    else if (id == ID_KEY_DEFAULTS)
        vc3_key_defaults();
}

static LRESULT CALLBACK menu_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND:
        if (HIWORD(wp) == 0 && lp == 0) {       /* from a menu */
            command(LOWORD(wp));
            return 0;
        }
        break;
    case WM_INITMENUPOPUP:
        refresh();
        break;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_KEYMENU)
            return 0;
        break;
    case WM_SIZE: {
        LRESULT r = CallWindowProcW(s_old_proc, h, msg, wp, lp);
        sync_bar();
        return r;
    }
    }
    return CallWindowProcW(s_old_proc, h, msg, wp, lp);
}

void vc3_menu_install(void)
{
    SDL_Window *w = sdl_window();
    SDL_SysWMinfo info;
    HMENU res, aspect, rates;
    char t[64];
    int i;

    if (!w || s_hwnd)
        return;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(w, &info) || info.subsystem != SDL_SYSWM_WINDOWS)
        return;
    s_hwnd = info.info.win.window;

    res = CreatePopupMenu();
    for (i = 0; i < (int)(sizeof k_tenths / sizeof k_tenths[0]); i++) {
        snprintf(t, sizeof t, "%gx (%dx%d)", k_tenths[i] / 10.0,
                 64 * k_tenths[i], 48 * k_tenths[i]);
        wide_item(res, ID_SCALE + k_tenths[i], t);
    }
    aspect = CreatePopupMenu();
    wide_item(aspect, ID_ASPECT + 0, "4:3");
    wide_item(aspect, ID_ASPECT + 1, "16:9 (wider view)");
    rates = CreatePopupMenu();
    for (i = 0; i < (int)(sizeof k_rates / sizeof k_rates[0]); i++) {
        snprintf(t, sizeof t, "%d fps", k_rates[i]);
        wide_item(rates, ID_RATE + k_rates[i], t);
    }
    AppendMenuW(rates, MF_SEPARATOR, 0, NULL);
    wide_item(rates, ID_RATE_TOGGLE, "Toggle 60/120 fps");

    s_display = CreatePopupMenu();
    AppendMenuW(s_display, MF_POPUP, (UINT_PTR)res, L"Internal Resolution");
    AppendMenuW(s_display, MF_POPUP, (UINT_PTR)aspect, L"Aspect Ratio");
    AppendMenuW(s_display, MF_POPUP, (UINT_PTR)rates, L"Frame Rate");
    AppendMenuW(s_display, MF_SEPARATOR, 0, NULL);
    wide_item(s_display, ID_FULLSCREEN, "Fullscreen\tF11");
    wide_item(s_display, ID_GUN_BORDER, "Light Gun Border (Sinden)");

    s_controls = CreatePopupMenu();
    AppendMenuW(s_controls, MF_STRING | MF_GRAYED, 0,
                L"Mouse: aim; left button fires, right reloads");
    AppendMenuW(s_controls, MF_SEPARATOR, 0, NULL);
    for (i = VC3_SW_AUTO_RELOAD; i <= VC3_SW_CROSSHAIR; i++)
        wide_item(s_controls, ID_SWITCH + i, vc3_switch_title(i));
    AppendMenuW(s_controls, MF_SEPARATOR, 0, NULL);
    for (i = 0; i < VC3_KEY_COUNT; i++)
        wide_item(s_controls, ID_KEY + i, vc3_key_action_name(i));
    AppendMenuW(s_controls, MF_SEPARATOR, 0, NULL);
    wide_item(s_controls, ID_KEY_DEFAULTS, "Reset Keys to Defaults");

    s_arcade = CreatePopupMenu();
    wide_item(s_arcade, ID_PRESS + VC3_PRESS_COIN1, "Insert Coin (Player 1)");
    wide_item(s_arcade, ID_PRESS + VC3_PRESS_COIN2, "Insert Coin (Player 2)");
    wide_item(s_arcade, ID_PRESS + VC3_PRESS_TEST, "Test Button (operator menu: difficulty, lives, free play)");
    wide_item(s_arcade, ID_PRESS + VC3_PRESS_SERVICE, "Service Button");
    AppendMenuW(s_arcade, MF_SEPARATOR, 0, NULL);
    wide_item(s_arcade, ID_SWITCH + VC3_SW_SOUND, vc3_switch_title(VC3_SW_SOUND));

    s_bar = CreateMenu();
    AppendMenuW(s_bar, MF_POPUP, (UINT_PTR)s_display, L"Display");
    AppendMenuW(s_bar, MF_POPUP, (UINT_PTR)s_controls, L"Controls");
    AppendMenuW(s_bar, MF_POPUP, (UINT_PTR)s_arcade, L"Arcade");
    refresh();

    s_old_proc = (WNDPROC)SetWindowLongPtrW(s_hwnd, GWLP_WNDPROC, (LONG_PTR)menu_proc);
    s_bar_shown = -1;
    sync_bar();
    apply_cursor();
    fprintf(stderr, "[VC3] Display menu: Internal Resolution, Aspect Ratio,"
            " Frame Rate, Fullscreen, Light Gun Border; Controls menu: Auto Reload,"
            " Light Guns, Recoil, MAME Outputs, Hide Mouse Cursor, Crosshair, key bindings; Arcade menu: coins,"
            " Test, Service, Sound\n");
}
#endif /* _WIN32 */
