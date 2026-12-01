/* squashfs-unpack <image> <folder>: the one file a player has (the
 * Batocera Chihiro repack) unpacked to a game folder, with the portable
 * reader the Windows import uses (squashfs_import.c). The Linux packages'
 * launchers run it on a first start; they check the file's and the XBE's
 * SHA-256 around it. The folder must not exist yet. */
#include "squashfs_import.h"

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

int main(int argc, char **argv)
{
    Unpack u;
    char err[512] = "";

    if (argc != 3) {
        fprintf(stderr, "usage: %s <image.squashfs> <new folder>\n", argv[0]);
        return 2;
    }
    u.fd = open(argv[1], O_RDONLY);
    if (u.fd < 0) {
        fprintf(stderr, "%s: %s\n", argv[1], strerror(errno));
        return 1;
    }
    if (snprintf(u.root, sizeof u.root, "%s", argv[2]) >= (int)sizeof u.root ||
        mkdir(u.root, 0755) != 0) {
        fprintf(stderr, "%s: %s\n", argv[2], strerror(errno));
        return 1;
    }
    SquashfsHost h = { &u, up_read, up_mkdir, up_create, up_write, up_close };
    if (!squashfs_extract(&h, err, sizeof err)) {
        fprintf(stderr, "%s: %s\n", argv[1], err[0] ? err : "could not unpack");
        return 1;
    }
    return 0;
}
