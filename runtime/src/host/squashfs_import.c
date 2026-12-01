/*
 * SquashFS 4.0 reader: unpacks an image's directories and regular files
 * (squashfs_import.h). Only what an image from mksquashfs -comp zstd holds
 * is read: compressed or stored metadata, data blocks and fragments; sparse
 * blocks; basic and extended directory and file inodes. Symlinks, devices
 * and the like are skipped; any compressor but zstd is refused.
 *
 * Layout (all little-endian), as squashfs-tools writes it:
 *   superblock (96 bytes) | data and fragments | inode table |
 *   directory table | fragment table | export, id, xattr tables
 * Metadata (inodes, directories, the fragment table) is a run of blocks of
 * up to 8 KiB, each behind a 16-bit header: its stored size, bit 15 set when
 * stored uncompressed. An inode is named by (block offset in the inode
 * table << 16 | offset in that block once unpacked).
 */
#include "squashfs_import.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zstd.h>

#define SQFS_MAGIC          0x73717368u
#define SQFS_META_SIZE      8192u
#define SQFS_COMP_ZSTD      6
#define SQFS_DATA_STORED    (1u << 24)      /* data/fragment size: not compressed */
#define SQFS_NO_FRAGMENT    0xFFFFFFFFu
#define SQFS_DIR            1
#define SQFS_FILE           2
#define SQFS_LDIR           8
#define SQFS_LFILE          9

typedef struct {
    const SquashfsHost *h;
    char *err;
    size_t err_size;
    uint32_t block_size;
    uint32_t frag_count;
    uint64_t root_ref;
    uint64_t inode_table, dir_table, frag_table;
    uint8_t *blk, *zbuf;            /* a data block, and its stored bytes */
    uint8_t *frag;                  /* the fragment block last read */
    uint32_t frag_cached;           /* its index, or SQFS_NO_FRAGMENT */
    uint32_t frag_len;
    int files, dirs;
} Sqfs;

static int fail(Sqfs *s, const char *fmt, ...)
{
    va_list ap;
    if (s->err && s->err_size) {
        va_start(ap, fmt);
        vsnprintf(s->err, s->err_size, fmt, ap);
        va_end(ap);
    }
    return 0;
}

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)le16(p) | (uint32_t)le16(p + 2) << 16; }
static uint64_t le64(const uint8_t *p) { return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32; }

/* Stored bytes to out (exactly want bytes when compressed: no more). */
static int unpack(Sqfs *s, const void *in, size_t n, int stored, void *out, size_t cap,
                  size_t *got)
{
    if (stored) {
        if (n > cap)
            return fail(s, "a stored block is larger than a block");
        memcpy(out, in, n);
        *got = n;
        return 1;
    }
    *got = ZSTD_decompress(out, cap, in, n);
    if (ZSTD_isError(*got))
        return fail(s, "zstd: %s", ZSTD_getErrorName(*got));
    return 1;
}

/* The metadata block at pos: unpacked to out (8 KiB), its length to *len,
 * the position of the block after it to *next. */
static int meta_block(Sqfs *s, uint64_t pos, uint8_t *out, size_t *len, uint64_t *next)
{
    uint8_t hdr[2], in[SQFS_META_SIZE];
    uint16_t h;
    size_t n;

    if (!s->h->read_at(s->h->ctx, pos, hdr, 2))
        return fail(s, "cannot read the image at %llu", (unsigned long long)pos);
    h = le16(hdr);
    n = h & 0x7FFF;
    if (!n || n > SQFS_META_SIZE || !s->h->read_at(s->h->ctx, pos + 2, in, n))
        return fail(s, "bad metadata block at %llu", (unsigned long long)pos);
    *next = pos + 2 + n;
    return unpack(s, in, n, h & 0x8000, out, SQFS_META_SIZE, len);
}

/* n bytes of a metadata table: from the block at table + block, offset
 * bytes into it unpacked, continuing into the blocks after it. Advances
 * block/offset past what was read. */
static int meta_read(Sqfs *s, uint64_t table, uint64_t *block, uint32_t *offset,
                     void *dst, size_t n)
{
    uint8_t buf[SQFS_META_SIZE];
    uint8_t *d = dst;
    size_t len, take;
    uint64_t next;

    while (n) {
        if (!meta_block(s, table + *block, buf, &len, &next))
            return 0;
        if (*offset > len)
            return fail(s, "metadata offset past its block");
        take = len - *offset < n ? len - *offset : n;
        memcpy(d, buf + *offset, take);
        d += take;
        n -= take;
        *offset += (uint32_t)take;
        if (*offset == len) {           /* on into the next block */
            *block = next - table;
            *offset = 0;
        }
    }
    return 1;
}

/* Fragment block i into s->frag. */
static int fragment(Sqfs *s, uint32_t i)
{
    uint8_t ptr[8], ent[16];
    uint64_t block = 0, start;
    uint32_t off = (i * 16u) % SQFS_META_SIZE, size;
    size_t got;

    if (s->frag_cached == i)
        return 1;
    if (i >= s->frag_count)
        return fail(s, "fragment %u of %u", i, s->frag_count);
    /* The table is a list of pointers to the metadata blocks holding the
     * 16-byte entries (start, size, unused). */
    if (!s->h->read_at(s->h->ctx, s->frag_table + (i * 16u / SQFS_META_SIZE) * 8, ptr, 8)
            || !meta_read(s, le64(ptr), &block, &off, ent, 16))
        return fail(s, "cannot read fragment entry %u", i);
    start = le64(ent);
    size = le32(ent + 8);
    if ((size & ~SQFS_DATA_STORED) > s->block_size
            || !s->h->read_at(s->h->ctx, start, s->zbuf, size & ~SQFS_DATA_STORED))
        return fail(s, "cannot read fragment %u", i);
    if (!unpack(s, s->zbuf, size & ~SQFS_DATA_STORED, size & SQFS_DATA_STORED,
                s->frag, s->block_size, &got))
        return 0;
    s->frag_cached = i;
    s->frag_len = (uint32_t)got;
    return 1;
}

static int extract_dir(Sqfs *s, uint64_t ref, const char *path, int depth);

/* A regular file: its inode read up to the block list at (block, offset). */
static int extract_file(Sqfs *s, const char *path, uint64_t blocks_start, uint64_t size,
                        uint32_t frag, uint32_t frag_off, uint64_t block, uint32_t offset)
{
    uint64_t nblocks = frag == SQFS_NO_FRAGMENT
        ? (size + s->block_size - 1) / s->block_size : size / s->block_size;
    uint64_t pos = blocks_start, left = size, b;
    void *f = s->h->create(s->h->ctx, path);
    int ok = f != NULL;

    if (!f)
        return fail(s, "cannot create %s", path);
    for (b = 0; ok && b < nblocks; b++) {
        uint8_t e[4];
        uint32_t entry, n;
        size_t want = left < s->block_size ? (size_t)left : s->block_size, got;

        ok = meta_read(s, s->inode_table, &block, &offset, e, 4);
        if (!ok)
            break;
        entry = le32(e);
        n = entry & ~SQFS_DATA_STORED;
        if (n == 0) {                       /* sparse: zeros */
            memset(s->blk, 0, want);
            got = want;
        } else if (n > s->block_size || !s->h->read_at(s->h->ctx, pos, s->zbuf, n)) {
            ok = fail(s, "cannot read a block of %s", path);
            break;
        } else if (!unpack(s, s->zbuf, n, entry & SQFS_DATA_STORED, s->blk, s->block_size, &got)) {
            ok = 0;
            break;
        }
        if (got < want) {
            ok = fail(s, "short block in %s", path);
            break;
        }
        ok = s->h->write(s->h->ctx, f, s->blk, want) || fail(s, "cannot write %s", path);
        pos += n;
        left -= want;
    }
    if (ok && left) {                       /* the tail, in a fragment */
        ok = frag != SQFS_NO_FRAGMENT && fragment(s, frag)
             && (frag_off + left <= s->frag_len || fail(s, "fragment too short for %s", path))
             && (s->h->write(s->h->ctx, f, s->frag + frag_off, (size_t)left)
                 || fail(s, "cannot write %s", path));
        if (ok)
            left = 0;
    }
    if (!s->h->close(s->h->ctx, f) && ok)
        ok = fail(s, "cannot finish %s", path);
    if (ok)
        s->files++;
    return ok;
}

/* The inode at ref: a directory (recursed into) or a regular file. */
static int extract_inode(Sqfs *s, uint64_t ref, const char *path, int depth)
{
    uint64_t block = ref >> 16;
    uint32_t offset = (uint32_t)(ref & 0xFFFF);
    uint8_t hdr[16], b[40];
    uint16_t type;

    if (!meta_read(s, s->inode_table, &block, &offset, hdr, 16))
        return 0;
    type = le16(hdr);
    switch (type) {
    case SQFS_DIR: case SQFS_LDIR:
        return extract_dir(s, ref, path, depth + 1);
    case SQFS_FILE:                 /* start, fragment, its offset, size */
        if (!meta_read(s, s->inode_table, &block, &offset, b, 16))
            return 0;
        return extract_file(s, path, le32(b), le32(b + 12), le32(b + 4), le32(b + 8),
                            block, offset);
    case SQFS_LFILE:                /* start, size, sparse, links, fragment, offset, xattr */
        if (!meta_read(s, s->inode_table, &block, &offset, b, 40))
            return 0;
        return extract_file(s, path, le64(b), le64(b + 8), le32(b + 28), le32(b + 32),
                            block, offset);
    default:                        /* symlinks, devices, fifos, sockets */
        return 1;
    }
}

static int extract_dir(Sqfs *s, uint64_t ref, const char *path, int depth)
{
    uint64_t block = ref >> 16, dblock;
    uint32_t offset = (uint32_t)(ref & 0xFFFF), doffset, size;
    uint8_t hdr[16], b[24];
    int64_t left;

    if (depth > 64)
        return fail(s, "directories nested too deep");
    if (!meta_read(s, s->inode_table, &block, &offset, hdr, 16))
        return 0;
    if (le16(hdr) == SQFS_DIR) {    /* start block, links, size, offset, parent */
        if (!meta_read(s, s->inode_table, &block, &offset, b, 16))
            return 0;
        dblock = le32(b);
        size = le16(b + 8);
        doffset = le16(b + 10);
    } else if (le16(hdr) == SQFS_LDIR) {  /* links, size, start, parent, count, offset, xattr */
        if (!meta_read(s, s->inode_table, &block, &offset, b, 24))
            return 0;
        size = le32(b + 4);
        dblock = le32(b + 8);
        doffset = le16(b + 18);
    } else {
        return fail(s, "%s is not a directory", path[0] ? path : "the root");
    }
    if (path[0]) {
        if (!s->h->make_dir(s->h->ctx, path))
            return fail(s, "cannot create the folder %s", path);
        s->dirs++;
    }
    /* The listing is size - 3 bytes: runs of a header (count - 1, the
     * inodes' block, a base inode number) and its entries (offset in that
     * block, inode number delta, type, name length - 1, name). */
    left = (int64_t)size - 3;
    while (left > 0) {
        uint32_t count, start, i;
        if (!meta_read(s, s->dir_table, &dblock, &doffset, b, 12))
            return 0;
        count = le32(b) + 1;
        start = le32(b + 4);
        left -= 12;
        if (count > 256)
            return fail(s, "bad directory in %s", path);
        for (i = 0; i < count; i++) {
            char name[257], child[4096];
            uint32_t len;
            if (!meta_read(s, s->dir_table, &dblock, &doffset, b, 8))
                return 0;
            len = le16(b + 6) + 1u;
            if (!meta_read(s, s->dir_table, &dblock, &doffset, name, len))
                return 0;
            name[len] = 0;
            left -= 8 + (int64_t)len;
            if (!strcmp(name, ".") || !strcmp(name, "..") || strchr(name, '/')
                    || memchr(name, 0, len) || strchr(name, '\\'))
                return fail(s, "unsafe name in the image: %s", name);
            if (snprintf(child, sizeof child, "%s%s%s", path, path[0] ? "/" : "", name)
                    >= (int)sizeof child)
                return fail(s, "path too long in the image");
            if (!extract_inode(s, ((uint64_t)start << 16) | le16(b), child, depth))
                return 0;
        }
    }
    return 1;
}

int squashfs_extract(const SquashfsHost *host, char *err, size_t err_size)
{
    uint8_t sb[96];
    Sqfs s;
    int ok;

    memset(&s, 0, sizeof s);
    s.h = host;
    s.err = err;
    s.err_size = err_size;
    if (err && err_size)
        err[0] = 0;
    if (!host->read_at(host->ctx, 0, sb, sizeof sb))
        return fail(&s, "cannot read the file");
    if (le32(sb) != SQFS_MAGIC || le16(sb + 28) != 4)
        return fail(&s, "not a SquashFS 4 image");
    if (le16(sb + 20) != SQFS_COMP_ZSTD)
        return fail(&s, "the image is compressed with method %u; only zstd (6) is read",
                    le16(sb + 20));
    s.block_size = le32(sb + 12);
    if (s.block_size < 4096 || s.block_size > (1u << 20) || (s.block_size & (s.block_size - 1)))
        return fail(&s, "bad block size %u", s.block_size);
    s.frag_count = le32(sb + 16);
    s.root_ref = le64(sb + 32);
    s.inode_table = le64(sb + 64);
    s.dir_table = le64(sb + 72);
    s.frag_table = le64(sb + 80);
    s.frag_cached = SQFS_NO_FRAGMENT;
    s.blk = malloc(s.block_size);
    s.zbuf = malloc(s.block_size);
    s.frag = malloc(s.block_size);
    ok = s.blk && s.zbuf && s.frag ? extract_dir(&s, s.root_ref, "", 0)
                                   : fail(&s, "out of memory");
    free(s.blk);
    free(s.zbuf);
    free(s.frag);
    if (ok && !s.files)
        ok = fail(&s, "the image holds no files");
    return ok;
}
