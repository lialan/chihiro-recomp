/* MinGW-w64 (Windows): the few POSIX calls the runtime makes that the C
 * runtime spells differently. Force-included on Windows builds only
 * (runtime/CMakeLists.txt); winpthreads already gives pthreads,
 * clock_gettime, nanosleep and <unistd.h>. */
#ifndef CHIHIRO_WIN_POSIX_H
#define CHIHIRO_WIN_POSIX_H
#if defined(_WIN32)
#include <direct.h>
#include <io.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef PATH_MAX
#define PATH_MAX 260
#endif

static inline int chihiro_setenv(const char *name, const char *value, int overwrite)
{
    if (!overwrite && getenv(name))
        return 0;
    return _putenv_s(name, value) ? -1 : 0;
}
static inline int chihiro_unsetenv(const char *name) { return _putenv_s(name, "") ? -1 : 0; }
static inline struct tm *chihiro_localtime_r(const time_t *t, struct tm *out)
{
    return localtime_s(out, t) ? NULL : out;
}
/* realpath for an existing path; '\' becomes '/' so the runtime's own
 * "%s/%s" joins stay uniform. */
static inline char *chihiro_realpath(const char *path, char *out)
{
    char *p;
    if (!_fullpath(out, path, PATH_MAX) || _access(out, 0) != 0)
        return NULL;
    for (p = out; *p; p++)
        if (*p == '\\')
            *p = '/';
    return out;
}
/* POSIX rename replaces an existing target; the C runtime's fails. */
static inline int chihiro_rename(const char *from, const char *to)
{
    if (rename(from, to) == 0)
        return 0;
    remove(to);
    return rename(from, to);
}
#define rename chihiro_rename
#define setenv chihiro_setenv
#define unsetenv chihiro_unsetenv
#define localtime_r chihiro_localtime_r
#define realpath chihiro_realpath
#define mkdir(path, mode) _mkdir(path)
#endif
#endif
