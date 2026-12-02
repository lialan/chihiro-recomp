/*
 * Windows: the game from one file (win_import.h).
 *
 * The user has the game as one file, the Batocera Chihiro repack (a
 * SquashFS image) or, for a game that has one, the arcade disc (a CHD). The
 * first start asks for it (or takes it dropped on the exe), checks it is
 * exactly the release this build was lifted from, unpacks it in-process
 * (squashfs_import.c, chd_import.c) into %LOCALAPPDATA%\<prefix>\game
 * and runs from there; later starts go straight to that folder. Nothing is
 * written next to the exe. The runtime opens files through the C library's
 * narrow calls: the manifest makes those UTF-8 (Windows 10 1903 and later);
 * before that, non-ASCII paths go as 8.3 short names.
 */
#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "win_import.h"
#include "squashfs_import.h"
#include "chd_import.h"
#include "chihiro/ch_env.h"
#include "chihiro/chihiro_profile.h"

/* What each game imports from. One entry per game that ships on Windows. */
typedef struct {
    const char *prefix;         /* the profile's env prefix */
    const wchar_t *file_name;   /* as the user has it */
    const char *file_sha256;    /* that file */
    const char *xbe_sha256;     /* the XBE in it: the one the code was lifted from */
    const wchar_t *disc_name;   /* or the arcade disc (a CHD); NULL: none */
    const char *disc_sha256;
} ImportSpec;

static const ImportSpec k_specs[] = {
    { "HOTD3", L"House Of the Dead 3.squashfs",
      "5b24985d649b4ccf9e486d8de12bf4b6508fe88740c64c9bf472bed0667308c3",
      "89a0e7778002205c114a91bc1797291344b2afeea8b5c7d5085cce7e47dc71de",
      L"gdx-0001.chd",
      "8567fac3c6e24ba56a201d6cbb3c410f70d4b08a2aa69b98bf59a0845ba0bd48" },
    { "VC3", L"Virtua Cop 3.squashfs",
      "34bdaf7234f488030584aa4d9f3e3c3241d5aeb17463f3ef090d4a0f40dcec4a",
      "85fcc40d1653609d905906f15beb507057089d2be61eadc36fe369827580a7c8",
      L"gdx-0003a.chd",
      "0d2317a6dc746b20676b345a56181fd19b2f89f829deb1191542d167b815f3eb" },
};

static const ImportSpec *s_spec;
static wchar_t s_app_w[MAX_PATH];       /* %LOCALAPPDATA%\<prefix> */
static char s_game[MAX_PATH * 2];       /* the folder returned */

static void say(const wchar_t *fmt, ...)
{
    wchar_t msg[2048], title[128];
    va_list ap;

    va_start(ap, fmt);
    _vsnwprintf(msg, sizeof msg / sizeof *msg - 1, fmt, ap);
    va_end(ap);
    msg[sizeof msg / sizeof *msg - 1] = 0;
    MultiByteToWideChar(CP_UTF8, 0, chihiro_profile()->title, -1, title, 128);
    fwprintf(stderr, L"[import] %ls\n", msg);
    MessageBoxW(NULL, msg, title, MB_OK | MB_ICONINFORMATION);
}

/* A narrow path the C library can open: UTF-8 when the manifest's code page
 * took, else the 8.3 short name when the long one is not ASCII. Forward
 * slashes, as the runtime joins with '/'. */
static int narrow_path(const wchar_t *w, char *out, size_t n)
{
    wchar_t buf[MAX_PATH * 2];
    const wchar_t *src = w;
    const wchar_t *p;
    char *q;

    if (GetACP() == CP_UTF8) {
        if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)n, NULL, NULL))
            return 0;
        for (q = out; *q; q++)
            if (*q == '\\')
                *q = '/';
        return 1;
    }
    for (p = w; *p; p++)
        if (*p > 127) {
            if (GetShortPathNameW(w, buf, MAX_PATH * 2))
                src = buf;
            break;
        }
    for (p = src; *p; p++)
        if (*p > 127)
            return 0;
    if (!WideCharToMultiByte(CP_ACP, 0, src, -1, out, (int)n, NULL, NULL))
        return 0;
    for (q = out; *q; q++)
        if (*q == '\\')
            *q = '/';
    return 1;
}

static int is_dir(const wchar_t *w)
{
    DWORD a = GetFileAttributesW(w);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

/* SHA-256 of a file as lowercase hex; 0 if it cannot be read. */
static int sha256_file(const wchar_t *path, char hex[65])
{
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    HANDLE f;
    UCHAR digest[32];
    static UCHAR buf[1 << 20];
    DWORD got;
    int ok = 0, i;

    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                    FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0 &&
            BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0) {
        ok = 1;
        while (ok && ReadFile(f, buf, sizeof buf, &got, NULL) && got)
            ok = BCryptHashData(h, buf, got, 0) == 0;
        ok = ok && BCryptFinishHash(h, digest, sizeof digest, 0) == 0;
    }
    if (h)
        BCryptDestroyHash(h);
    if (alg)
        BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    for (i = 0; ok && i < 32; i++)
        sprintf(hex + 2 * i, "%02x", digest[i]);
    return ok;
}

static int xbe_ok(const wchar_t *dir)
{
    wchar_t xbe[MAX_PATH * 2];
    char hex[65];

    _snwprintf(xbe, MAX_PATH * 2, L"%ls\\%hs", dir, chihiro_profile()->xbe);
    return sha256_file(xbe, hex) && !strcmp(hex, s_spec->xbe_sha256);
}

/* A folder named by the user: used as it is if it holds the XBE. */
static int use_folder(const wchar_t *dir)
{
    wchar_t xbe[MAX_PATH * 2];

    _snwprintf(xbe, MAX_PATH * 2, L"%ls\\%hs", dir, chihiro_profile()->xbe);
    if (GetFileAttributesW(xbe) == INVALID_FILE_ATTRIBUTES)
        return 0;
    return narrow_path(dir, s_game, sizeof s_game);
}

static void remove_tree(const wchar_t *dir)
{
    /* SHFileOperation wants a double-NUL-terminated list. */
    wchar_t from[MAX_PATH * 2 + 2];
    SHFILEOPSTRUCTW op;

    memset(from, 0, sizeof from);
    wcsncpy(from, dir, MAX_PATH * 2);
    memset(&op, 0, sizeof op);
    op.wFunc = FO_DELETE;
    op.pFrom = from;
    op.fFlags = FOF_NO_UI;
    SHFileOperationW(&op);
}

/* The image read and the folder written, for squashfs_extract. */
typedef struct {
    HANDLE image;
    const wchar_t *out;
} Unpack;

static int up_read(void *c, uint64_t off, void *buf, size_t n)
{
    Unpack *u = c;

    while (n) {
        OVERLAPPED ov;
        DWORD want = n > (1u << 30) ? (1u << 30) : (DWORD)n, got = 0;
        memset(&ov, 0, sizeof ov);
        ov.Offset = (DWORD)off;
        ov.OffsetHigh = (DWORD)(off >> 32);
        if (!ReadFile(u->image, buf, want, &got, &ov) || got != want)
            return 0;
        buf = (uint8_t *)buf + got;
        off += got;
        n -= got;
    }
    return 1;
}

/* out\rel, rel's '/' turned to '\'. */
static int up_path(const Unpack *u, const char *rel, wchar_t *w, int cap)
{
    int k = _snwprintf(w, cap, L"%ls\\", u->out);
    wchar_t *p;

    if (k < 0 || k >= cap
            || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, rel, -1, w + k, cap - k))
        return 0;
    for (p = w + k; *p; p++)
        if (*p == L'/')
            *p = L'\\';
    return 1;
}

static int up_mkdir(void *c, const char *rel)
{
    wchar_t w[MAX_PATH * 2];
    return up_path(c, rel, w, MAX_PATH * 2) && CreateDirectoryW(w, NULL);
}

static void *up_create(void *c, const char *rel)
{
    wchar_t w[MAX_PATH * 2];
    HANDLE f;

    if (!up_path(c, rel, w, MAX_PATH * 2))
        return NULL;
    f = CreateFileW(w, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    return f == INVALID_HANDLE_VALUE ? NULL : f;
}

static int up_write(void *c, void *f, const void *buf, size_t n)
{
    DWORD put;
    (void)c;

    while (n) {
        DWORD want = n > (1u << 30) ? (1u << 30) : (DWORD)n;
        if (!WriteFile((HANDLE)f, buf, want, &put, NULL) || put != want)
            return 0;
        buf = (const uint8_t *)buf + put;
        n -= put;
    }
    return 1;
}

static int up_close(void *c, void *f)
{
    (void)c;
    return CloseHandle((HANDLE)f);
}

/* Unpacks the image into the new folder out. */
static int unpack_image(const wchar_t *file, const wchar_t *out, char *err, size_t err_size)
{
    Unpack u;
    SquashfsHost h = { &u, up_read, up_mkdir, up_create, up_write, up_close };
    int ok;

    u.out = out;
    u.image = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                          FILE_FLAG_RANDOM_ACCESS, NULL);
    if (u.image == INVALID_HANDLE_VALUE) {
        snprintf(err, err_size, "cannot open the file");
        return 0;
    }
    if (!CreateDirectoryW(out, NULL)) {
        CloseHandle(u.image);
        snprintf(err, err_size, "cannot create the folder");
        return 0;
    }
    ok = game_image_extract(&h, err, err_size);
    CloseHandle(u.image);
    return ok;
}

/* Checks the file, unpacks it beside the final folder, checks the XBE,
 * then moves it into place. */
static int import_file(const wchar_t *file, const wchar_t *game)
{
    wchar_t tmp[MAX_PATH * 2];
    char hex[65], err[512];
    HCURSOR cursor;

    fwprintf(stderr, L"[import] checking %ls\n", file);
    if (!sha256_file(file, hex)) {
        say(L"Could not read\n%ls", file);
        return 0;
    }
    if (strcmp(hex, s_spec->file_sha256)
            && !(s_spec->disc_sha256 && !strcmp(hex, s_spec->disc_sha256))) {
        if (s_spec->disc_name)
            say(L"This is not a file this build needs.\n\n%ls\n\n"
                L"Choose \"%ls\" (SHA-256 %hs)\nor the arcade disc \"%ls\" (SHA-256 %hs).\n"
                L"Its SHA-256 is %hs.",
                file, s_spec->file_name, s_spec->file_sha256,
                s_spec->disc_name, s_spec->disc_sha256, hex);
        else
            say(L"This is not the file this build needs.\n\n%ls\n\n"
                L"Choose \"%ls\" (SHA-256 %hs).\nIts SHA-256 is %hs.",
                file, s_spec->file_name, s_spec->file_sha256, hex);
        return 0;
    }
    _snwprintf(tmp, MAX_PATH * 2, L"%ls.importing", game);
    remove_tree(tmp);
    fwprintf(stderr, L"[import] unpacking into %ls\n", tmp);
    cursor = SetCursor(LoadCursor(NULL, IDC_WAIT));
    if (!unpack_image(file, tmp, err, sizeof err)) {
        SetCursor(cursor);
        remove_tree(tmp);
        say(L"Unpacking\n%ls\nfailed: %hs.\n\nIs there enough free space (about 400 MB) in\n%ls ?",
            file, err, s_app_w);
        return 0;
    }
    SetCursor(cursor);
    if (!xbe_ok(tmp)) {
        remove_tree(tmp);
        say(L"The unpacked game is not the version this build needs (%hs).",
            chihiro_profile()->xbe);
        return 0;
    }
    remove_tree(game);
    if (!MoveFileW(tmp, game)) {
        remove_tree(tmp);
        say(L"Could not move the unpacked game into\n%ls", game);
        return 0;
    }
    fwprintf(stderr, L"[import] done: %ls\n", game);
    return 1;
}

static int pick_file(wchar_t *out, DWORD n)
{
    OPENFILENAMEW of;
    wchar_t filter[256], title[256];
    size_t k;

    /* "<name>\0*.squashfs[;*.chd]\0All files\0*.*\0\0" */
    memset(filter, 0, sizeof filter);
    k = (size_t)_snwprintf(filter, 100, L"%ls", s_spec->file_name) + 1;
    k += (size_t)_snwprintf(filter + k, 100, s_spec->disc_name ? L"*.squashfs;*.chd" : L"*.squashfs") + 1;
    k += (size_t)_snwprintf(filter + k, 20, L"All files") + 1;
    _snwprintf(filter + k, 10, L"*.*");
    _snwprintf(title, 256, L"Choose your \"%ls\"", s_spec->file_name);
    out[0] = 0;
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of;
    of.lpstrFilter = filter;
    of.lpstrFile = out;
    of.nMaxFile = n;
    of.lpstrTitle = title;
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    return GetOpenFileNameW(&of);
}

const char *chihiro_win_setup(int argc, char **argv)
{
    const char *prefix = ch_env_prefix();
    wchar_t base[MAX_PATH], game[MAX_PATH * 2], arg[MAX_PATH * 2], path[MAX_PATH * 2];
    char app[MAX_PATH * 2], buf[MAX_PATH * 3];
    wchar_t **wargv;
    int wargc = 0;
    size_t i;
    (void)argc; (void)argv;     /* the wide command line instead */

    for (i = 0; i < sizeof k_specs / sizeof *k_specs; i++)
        if (!strcmp(k_specs[i].prefix, prefix))
            s_spec = &k_specs[i];

    /* %LOCALAPPDATA%\<prefix>: the log first, so everything after is in it. */
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH))
        wcscpy(base, L".");
    _snwprintf(s_app_w, MAX_PATH, L"%ls\\%hs", base, prefix);
    CreateDirectoryW(s_app_w, NULL);
    _snwprintf(path, MAX_PATH * 2, L"%ls\\%hs.log", s_app_w, chihiro_profile()->id);
    if (!getenv("CHIHIRO_LOG_CONSOLE")) {
        _wfreopen(path, L"w", stderr);
        _wfreopen(path, L"a", stdout);
    }
    if (narrow_path(s_app_w, app, sizeof app)) {
        if (!ch_env("CONFIG_DIR"))
            ch_setenv("CONFIG_DIR", app, 1);
        if (!ch_env("SAVE_DIR")) {
            snprintf(buf, sizeof buf, "%s/save", app);
            ch_setenv("SAVE_DIR", buf, 1);
        }
    }
    /* A game to play, not a test run: with sound. */
    if (!ch_env("SOUND"))
        ch_setenv("SOUND", "1", 1);

    wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    arg[0] = 0;
    if (wargv && wargc > 1)
        wcsncpy(arg, wargv[1], MAX_PATH * 2 - 1);
    if (wargv)
        LocalFree(wargv);

    /* A folder on the command line or in <prefix>_GAME_DIR: as given. */
    if (arg[0] && is_dir(arg)) {
        if (use_folder(arg))
            return s_game;
        say(L"%ls\nhas no %hs.", arg, chihiro_profile()->xbe);
        return NULL;
    }
    if (!arg[0] && ch_env("GAME_DIR")) {
        MultiByteToWideChar(CP_ACP, 0, ch_env("GAME_DIR"), -1, path, MAX_PATH * 2);
        if (use_folder(path))
            return s_game;
    }

    if (!s_spec) {
        say(L"No game folder: start it with the game's folder, or set %hs_GAME_DIR.", prefix);
        return NULL;
    }
    _snwprintf(game, MAX_PATH * 2, L"%ls\\game", s_app_w);
    if (arg[0]) {
        /* A file dropped on the exe (or named): import it, even over an
         * earlier copy. */
        if (!import_file(arg, game))
            return NULL;
    } else if (!xbe_ok(game)) {
        if (s_spec->disc_name)
            say(L"Welcome! This port needs your copy of the game: the file\n\n"
                L"    %ls\n\nor the arcade disc\n\n    %ls\n\n"
                L"Choose it in the next window. It is checked and unpacked once into\n"
                L"%ls\\game\n(about 360 MB); the file itself is not changed.",
                s_spec->file_name, s_spec->disc_name, s_app_w);
        else
            say(L"Welcome! This port needs your copy of the game: the file\n\n"
                L"    %ls\n\n"
                L"Choose it in the next window. It is checked and unpacked once into\n"
                L"%ls\\game\n(about 360 MB); the file itself is not changed.",
                s_spec->file_name, s_app_w);
        for (;;) {
            if (!pick_file(path, MAX_PATH * 2))
                return NULL;
            if (import_file(path, game))
                break;
        }
    }
    if (!narrow_path(game, s_game, sizeof s_game)) {
        say(L"The folder\n%ls\ncannot be opened by this program (no short name for it).", game);
        return NULL;
    }
    return s_game;
}

#endif /* _WIN32 */
