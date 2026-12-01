/* Unpacking a SquashFS 4.0 image (zstd) to a folder: the one file a player
 * has (the Batocera Chihiro repack) to the game folder the runtime reads.
 * Portable C; the host supplies the file access (squashfs_import.c). */
#ifndef CHIHIRO_SQUASHFS_IMPORT_H
#define CHIHIRO_SQUASHFS_IMPORT_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    void *ctx;
    /* Read exactly n bytes of the image at off; 0 on failure. */
    int (*read_at)(void *ctx, uint64_t off, void *buf, size_t n);
    /* Paths are relative to the output folder, '/'-separated, UTF-8. */
    int (*make_dir)(void *ctx, const char *path);              /* 0: failed */
    void *(*create)(void *ctx, const char *path);              /* NULL: failed */
    int (*write)(void *ctx, void *file, const void *buf, size_t n);  /* 0: failed */
    int (*close)(void *ctx, void *file);                       /* 0: failed */
} SquashfsHost;

/* 1 when every directory and regular file was written. On 0, err holds why. */
int squashfs_extract(const SquashfsHost *host, char *err, size_t err_size);

/* POSIX (squashfs_unpack.c): the image at path unpacked into folder, which
 * must not exist yet. 1 on success; on 0, err holds why. */
int squashfs_unpack_file(const char *image, const char *folder, char *err, size_t err_size);

#endif
