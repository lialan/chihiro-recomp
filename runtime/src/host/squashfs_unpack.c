/* squashfs-unpack <image> <folder>: the one file a player has (the
 * Batocera Chihiro repack, or the arcade disc as a CHD) unpacked to a game
 * folder, with the portable readers the Windows import uses
 * (squashfs_import.c, chd_import.c). The Linux packages'
 * launchers run it on a first start; they check the file's and the XBE's
 * SHA-256 around it. The folder must not exist yet. Built with
 * SQUASHFS_UNPACK_NO_MAIN, only squashfs_unpack_file() (the Quest app's
 * import, runtime/src/xr/android_import.c). */
#include "squashfs_import.h"
#include "chd_import.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    int fd;
    char root[4096];
} Unpack;

static int join(const Unpack *u, const char *path, char *out, size_t n)
{
    return snprintf(out, n, "%s/%s", u->root, path) < (int)n;
}

static int up_read(void *ctx, uint64_t off, void *buf, size_t n)
{
    const Unpack *u = ctx;
    char *p = buf;
    while (n) {
        ssize_t r = pread(u->fd, p, n, (off_t)off);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            return 0;
        }
        p += r; off += (uint64_t)r; n -= (size_t)r;
    }
    return 1;
}

static int up_mkdir(void *ctx, const char *path)
{
    char full[4352];
    return join(ctx, path, full, sizeof full) && (mkdir(full, 0755) == 0 || errno == EEXIST);
}

static void *up_create(void *ctx, const char *path)
{
    char full[4352];
    return join(ctx, path, full, sizeof full) ? fopen(full, "wb") : NULL;
}

static int up_write(void *ctx, void *file, const void *buf, size_t n)
{
    (void)ctx;
    return fwrite(buf, 1, n, file) == n;
}

static int up_close(void *ctx, void *file)
{
    (void)ctx;
    return fclose(file) == 0;
}

int squashfs_unpack_file(const char *image, const char *folder, char *err, size_t err_size)
{
    Unpack u;
    int ok;

    u.fd = open(image, O_RDONLY);
    if (u.fd < 0) {
        snprintf(err, err_size, "%s: %s", image, strerror(errno));
        return 0;
    }
    if (snprintf(u.root, sizeof u.root, "%s", folder) >= (int)sizeof u.root ||
        mkdir(u.root, 0755) != 0) {
        snprintf(err, err_size, "%s: %s", folder, strerror(errno));
        close(u.fd);
        return 0;
    }
    SquashfsHost h = { &u, up_read, up_mkdir, up_create, up_write, up_close };
    err[0] = 0;
    ok = game_image_extract(&h, err, err_size);
    if (!ok && !err[0])
        snprintf(err, err_size, "could not unpack");
    close(u.fd);
    return ok;
}

#ifndef SQUASHFS_UNPACK_NO_MAIN
int main(int argc, char **argv)
{
    char err[512] = "";

    if (argc != 3) {
        fprintf(stderr, "usage: %s <image.squashfs | disc.chd> <new folder>\n", argv[0]);
        return 2;
    }
    if (!squashfs_unpack_file(argv[1], argv[2], err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        return 1;
    }
    return 0;
}
#endif
