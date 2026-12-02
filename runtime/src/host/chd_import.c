/*
 * The arcade disc, unpacked (chd_import.h). A Chihiro game ships on a
 * GD-ROM: its high-density area (track 3, from LBA 45000) is an ISO 9660
 * volume holding one large file, the game's image, DES-encrypted with the
 * key in the cartridge's security PIC. Decrypted, that image is an Xbox
 * FATX volume with the game's files (the XBE, FS/, MVI/), the same files
 * the Batocera SquashFS repack holds.
 *
 * Read here, as MAME's chdman writes it, only what such a disc needs:
 *   - CHD v5 (all big-endian): a 124-byte header, a Huffman-coded hunk map,
 *     hunks of whole CD frames (2352 bytes of sector and 96 of subcode),
 *     compressed with the CD codecs "cdlz" (LZMA) or "cdzl" (Deflate), stored
 *     as they are, or the copy of an earlier hunk. The sectors' sync header
 *     and ECC, which a codec may leave out, are not rebuilt: only the 2048
 *     user bytes of each Mode 1 sector are read. Other codecs (FLAC, used
 *     for audio tracks) and parent CHDs are refused.
 *   - The track list (CHGD metadata), for where track 3 starts in the CHD.
 *   - The ISO 9660 root directory, for the image file.
 *   - DES in ECB mode, each 8-byte block stored byte-reversed (the DIMM
 *     board reads it as a little-endian 64-bit word).
 *   - FATX: a 4 KiB header, the FAT (16-bit entries below 0xFFF0 clusters),
 *     then the clusters, from 1; directories of 64-byte entries.
 *
 * The keys are built in (k_discs): the release asks for the disc alone.
 */
#include "chd_import.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "LzmaDec.h"

/* The discs this reads: the image's name on the disc and its DES key
 * (from the PIC, as MAME's <part>.data has it). */
static const struct {
    const char *image;
    uint8_t key[8];
} k_discs[] = {
    /* The House of the Dead III, GDX-0001; PIC 317-0348-COM */
    { "HOD3AC_S.BIN", { 0x97, 0xb9, 0x20, 0xb9, 0xf2, 0xf8, 0x0b, 0xa8 } },
    /* Virtua Cop 3, GDX-0003A; PIC 317-0354-COM */
    { "VC3.BIN", { 0x5d, 0x9d, 0x79, 0x52, 0xa7, 0xf8, 0xe5, 0x15 } },
};

#define CD_FRAME        2448u       /* a CHD's CD frame: sector + subcode */
#define CD_SECTOR       2352u
#define CD_USER         2048u
#define GD_HD_LBA       45000u      /* the high-density area's first sector */
#define GD_HD_TRACK     3

enum { HUNK_CODEC0 = 0, HUNK_NONE = 4, HUNK_SELF = 5, HUNK_PARENT = 6,
       HUNK_RLE_SMALL = 7, HUNK_RLE_LARGE = 8, HUNK_SELF_0 = 9, HUNK_SELF_1 = 10 };

typedef struct {
    const SquashfsHost *h;
    char *err;
    size_t err_size;

    /* the CHD */
    uint32_t codec[4];
    uint32_t hunk_bytes, frames, hunks;
    uint8_t *type;                  /* per hunk */
    uint64_t *offset;               /* file offset; for HUNK_SELF, the hunk copied */
    uint32_t *length;
    uint8_t *src, *data;            /* a hunk as stored; its sectors (frames * 2352) */
    uint32_t cached;                /* the hunk in data, or UINT32_MAX */
    uint64_t track_frame;           /* track 3's first frame in the CHD */
    z_stream z;
    int z_ready;

    /* the image */
    uint32_t image_lba;
    uint64_t image_size;
    uint32_t subkey[16][8];         /* DES: the 6-bit round keys, for decryption */

    /* its FATX volume */
    uint32_t cluster;
    uint64_t data_start;
    uint8_t *fat;
    int fat_wide;
    uint32_t clusters;
    uint8_t *buf;                   /* a cluster */
    int files, dirs;
} Chd;

static int fail(Chd *c, const char *fmt, ...)
{
    va_list ap;
    if (c->err && c->err_size) {
        va_start(ap, fmt);
        vsnprintf(c->err, c->err_size, fmt, ap);
        va_end(ap);
    }
    return 0;
}

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)be16(p) << 16 | be16(p + 2); }
static uint64_t be64(const uint8_t *p) { return (uint64_t)be32(p) << 32 | be32(p + 4); }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)le16(p) | (uint32_t)le16(p + 2) << 16; }

/* ---- DES ------------------------------------------------------------- */

static const uint8_t k_ip[64] = {
    58, 50, 42, 34, 26, 18, 10, 2, 60, 52, 44, 36, 28, 20, 12, 4,
    62, 54, 46, 38, 30, 22, 14, 6, 64, 56, 48, 40, 32, 24, 16, 8,
    57, 49, 41, 33, 25, 17, 9, 1, 59, 51, 43, 35, 27, 19, 11, 3,
    61, 53, 45, 37, 29, 21, 13, 5, 63, 55, 47, 39, 31, 23, 15, 7 };
static const uint8_t k_pc1[56] = {
    57, 49, 41, 33, 25, 17, 9, 1, 58, 50, 42, 34, 26, 18,
    10, 2, 59, 51, 43, 35, 27, 19, 11, 3, 60, 52, 44, 36,
    63, 55, 47, 39, 31, 23, 15, 7, 62, 54, 46, 38, 30, 22,
    14, 6, 61, 53, 45, 37, 29, 21, 13, 5, 28, 20, 12, 4 };
static const uint8_t k_pc2[48] = {
    14, 17, 11, 24, 1, 5, 3, 28, 15, 6, 21, 10,
    23, 19, 12, 4, 26, 8, 16, 7, 27, 20, 13, 2,
    41, 52, 31, 37, 47, 55, 30, 40, 51, 45, 33, 48,
    44, 49, 39, 56, 34, 53, 46, 42, 50, 36, 29, 32 };
static const uint8_t k_shift[16] = { 1, 1, 2, 2, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 2, 1 };
static const uint8_t k_p[32] = {
    16, 7, 20, 21, 29, 12, 28, 17, 1, 15, 23, 26, 5, 18, 31, 10,
    2, 8, 24, 14, 32, 27, 3, 9, 19, 13, 30, 6, 22, 11, 4, 25 };
static const uint8_t k_sbox[8][64] = {
    { 14, 4, 13, 1, 2, 15, 11, 8, 3, 10, 6, 12, 5, 9, 0, 7,
      0, 15, 7, 4, 14, 2, 13, 1, 10, 6, 12, 11, 9, 5, 3, 8,
      4, 1, 14, 8, 13, 6, 2, 11, 15, 12, 9, 7, 3, 10, 5, 0,
      15, 12, 8, 2, 4, 9, 1, 7, 5, 11, 3, 14, 10, 0, 6, 13 },
    { 15, 1, 8, 14, 6, 11, 3, 4, 9, 7, 2, 13, 12, 0, 5, 10,
      3, 13, 4, 7, 15, 2, 8, 14, 12, 0, 1, 10, 6, 9, 11, 5,
      0, 14, 7, 11, 10, 4, 13, 1, 5, 8, 12, 6, 9, 3, 2, 15,
      13, 8, 10, 1, 3, 15, 4, 2, 11, 6, 7, 12, 0, 5, 14, 9 },
    { 10, 0, 9, 14, 6, 3, 15, 5, 1, 13, 12, 7, 11, 4, 2, 8,
      13, 7, 0, 9, 3, 4, 6, 10, 2, 8, 5, 14, 12, 11, 15, 1,
      13, 6, 4, 9, 8, 15, 3, 0, 11, 1, 2, 12, 5, 10, 14, 7,
      1, 10, 13, 0, 6, 9, 8, 7, 4, 15, 14, 3, 11, 5, 2, 12 },
    { 7, 13, 14, 3, 0, 6, 9, 10, 1, 2, 8, 5, 11, 12, 4, 15,
      13, 8, 11, 5, 6, 15, 0, 3, 4, 7, 2, 12, 1, 10, 14, 9,
      10, 6, 9, 0, 12, 11, 7, 13, 15, 1, 3, 14, 5, 2, 8, 4,
      3, 15, 0, 6, 10, 1, 13, 8, 9, 4, 5, 11, 12, 7, 2, 14 },
    { 2, 12, 4, 1, 7, 10, 11, 6, 8, 5, 3, 15, 13, 0, 14, 9,
      14, 11, 2, 12, 4, 7, 13, 1, 5, 0, 15, 10, 3, 9, 8, 6,
      4, 2, 1, 11, 10, 13, 7, 8, 15, 9, 12, 5, 6, 3, 0, 14,
      11, 8, 12, 7, 1, 14, 2, 13, 6, 15, 0, 9, 10, 4, 5, 3 },
    { 12, 1, 10, 15, 9, 2, 6, 8, 0, 13, 3, 4, 14, 7, 5, 11,
      10, 15, 4, 2, 7, 12, 9, 5, 6, 1, 13, 14, 0, 11, 3, 8,
      9, 14, 15, 5, 2, 8, 12, 3, 7, 0, 4, 10, 1, 13, 11, 6,
      4, 3, 2, 12, 9, 5, 15, 10, 11, 14, 1, 7, 6, 0, 8, 13 },
    { 4, 11, 2, 14, 15, 0, 8, 13, 3, 12, 9, 7, 5, 10, 6, 1,
      13, 0, 11, 7, 4, 9, 1, 10, 14, 3, 5, 12, 2, 15, 8, 6,
      1, 4, 11, 13, 12, 3, 7, 14, 10, 15, 6, 8, 0, 5, 9, 2,
      6, 11, 13, 8, 1, 4, 10, 7, 9, 5, 0, 15, 14, 2, 3, 12 },
    { 13, 2, 8, 4, 6, 15, 11, 1, 10, 9, 3, 14, 5, 0, 12, 7,
      1, 15, 13, 8, 10, 3, 7, 4, 12, 5, 6, 11, 0, 14, 9, 2,
      7, 11, 4, 1, 9, 12, 14, 2, 0, 6, 10, 13, 15, 3, 5, 8,
      2, 1, 14, 7, 4, 10, 8, 13, 15, 12, 9, 0, 3, 5, 6, 11 } };

/* Built once: IP and its inverse a byte at a time, the S-boxes with P. */
static uint64_t s_ip[8][256], s_fp[8][256];
static uint32_t s_sp[8][64];
static int s_des_ready;

/* Bit n (1 = most significant) of a width-bit value, moved by table. */
static uint64_t permute(uint64_t in, int width, const uint8_t *table, int n)
{
    uint64_t out = 0;
    int i;
    for (i = 0; i < n; i++)
        out = out << 1 | ((in >> (width - table[i])) & 1);
    return out;
}

static void des_init(void)
{
    uint8_t fp[64];
    int i, b, v;

    if (s_des_ready)
        return;
    for (i = 0; i < 64; i++)
        fp[k_ip[i] - 1] = (uint8_t)(i + 1);
    for (b = 0; b < 8; b++)
        for (v = 0; v < 256; v++) {
            uint64_t in = (uint64_t)v << (56 - 8 * b);
            s_ip[b][v] = permute(in, 64, k_ip, 64);
            s_fp[b][v] = permute(in, 64, fp, 64);
        }
    for (b = 0; b < 8; b++)
        for (v = 0; v < 64; v++) {
            int row = (v >> 4 & 2) | (v & 1), col = v >> 1 & 15;
            uint32_t s = (uint32_t)k_sbox[b][row * 16 + col] << (28 - 4 * b);
            s_sp[b][v] = (uint32_t)permute(s, 32, k_p, 32);
        }
    s_des_ready = 1;
}

/* The round keys, last round first: decryption. */
static void des_key(Chd *c, const uint8_t key[8])
{
    uint64_t k = 0, cd;
    uint32_t l, r;
    int i, j;

    for (i = 0; i < 8; i++)
        k = k << 8 | key[i];
    cd = permute(k, 64, k_pc1, 56);
    l = (uint32_t)(cd >> 28);
    r = (uint32_t)(cd & 0x0FFFFFFF);
    for (i = 0; i < 16; i++) {
        uint64_t sub;
        l = ((l << k_shift[i]) | (l >> (28 - k_shift[i]))) & 0x0FFFFFFF;
        r = ((r << k_shift[i]) | (r >> (28 - k_shift[i]))) & 0x0FFFFFFF;
        sub = permute((uint64_t)l << 28 | r, 56, k_pc2, 48);
        for (j = 0; j < 8; j++)
            c->subkey[15 - i][j] = (uint32_t)(sub >> (42 - 6 * j)) & 0x3F;
    }
}

static uint64_t des_decrypt(const Chd *c, uint64_t in)
{
    uint64_t x = 0;
    uint32_t l, r, t;
    int i, b;

    for (b = 0; b < 8; b++)
        x |= s_ip[b][(in >> (56 - 8 * b)) & 0xFF];
    l = (uint32_t)(x >> 32);
    r = (uint32_t)x;
    for (i = 0; i < 16; i++) {
        /* E: the 34 bits r32 r1..r32 r1, six at a time from each fourth */
        uint64_t e = (uint64_t)(r & 1) << 33 | (uint64_t)r << 1 | r >> 31;
        uint32_t f = 0;
        for (b = 0; b < 8; b++)
            f |= s_sp[b][((e >> (28 - 4 * b)) & 0x3F) ^ c->subkey[i][b]];
        t = r;
        r = l ^ f;
        l = t;
    }
    x = (uint64_t)r << 32 | l;
    in = 0;
    for (b = 0; b < 8; b++)
        in |= s_fp[b][(x >> (56 - 8 * b)) & 0xFF];
    return in;
}

/* n bytes (a multiple of 8) decrypted in place, each block byte-reversed. */
static void decrypt(const Chd *c, uint8_t *p, size_t n)
{
    size_t i;
    int b;
    for (i = 0; i + 8 <= n; i += 8) {
        uint64_t v = 0;
        for (b = 7; b >= 0; b--)
            v = v << 8 | p[i + b];
        v = des_decrypt(c, v);
        for (b = 0; b < 8; b++, v >>= 8)
            p[i + b] = (uint8_t)v;
    }
}

/* ---- the CHD's hunk map ------------------------------------------------ */

typedef struct {
    const uint8_t *p;
    size_t bytes;
    uint64_t pos;                   /* in bits; past the end reads zeros */
} Bits;

static uint32_t bits_peek(const Bits *b, int n)
{
    uint32_t v = 0;
    int i;
    for (i = 0; i < n; i++) {
        uint64_t at = b->pos + (uint64_t)i;
        size_t byte = (size_t)(at >> 3);
        v = v << 1 | (byte < b->bytes ? (uint32_t)(b->p[byte] >> (7 - (at & 7))) & 1 : 0);
    }
    return v;
}

static uint32_t bits_read(Bits *b, int n)
{
    uint32_t v = bits_peek(b, n);
    b->pos += (uint64_t)n;
    return v;
}

/* The hunk types' Huffman code: 16 symbols, at most 8 bits, its lengths
 * stored run-length coded in 4-bit fields; canonical codes, the longest
 * first. lut maps the next 8 bits to symbol << 4 | length. */
static int huff_tree(Chd *c, Bits *b, uint8_t lut[256])
{
    uint8_t len[16] = { 0 };
    uint32_t start[33] = { 0 }, cur = 0, code;
    int n = 0, i, k;

    while (n < 16) {
        int v = (int)bits_read(b, 4);
        if (v != 1) {
            len[n++] = (uint8_t)v;
            continue;
        }
        v = (int)bits_read(b, 4);
        if (v == 1) {
            len[n++] = 1;
            continue;
        }
        k = (int)bits_read(b, 4) + 3;
        if (n + k > 16)
            return fail(c, "bad hunk map");
        while (k--)
            len[n++] = (uint8_t)v;
    }
    for (i = 0; i < 16; i++) {
        if (len[i] > 8)
            return fail(c, "bad hunk map");
        start[len[i]]++;
    }
    for (k = 32; k > 0; k--) {      /* each length's first code */
        uint32_t next = (cur + start[k]) >> 1;
        start[k] = cur;
        cur = next;
    }
    memset(lut, 0xFF, 256);
    for (i = 0; i < 16; i++) {
        if (!len[i])
            continue;
        code = start[len[i]]++;
        for (k = (int)(code << (8 - len[i])); k < (int)((code + 1) << (8 - len[i])); k++)
            lut[k] = (uint8_t)(i << 4 | len[i]);
    }
    return 1;
}

static int huff_one(const uint8_t lut[256], Bits *b)
{
    uint8_t e = lut[bits_peek(b, 8)];
    if (e == 0xFF)
        return -1;
    b->pos += e & 15;
    return e >> 4;
}

static int read_map(Chd *c, uint64_t map_at)
{
    uint8_t hdr[16], lut[256], *raw, last = 0;
    uint32_t bytes, i, repeat = 0;
    uint64_t at;
    int lbits, sbits, v;
    uint64_t last_self = 0;
    Bits b;

    if (!c->h->read_at(c->h->ctx, map_at, hdr, 16))
        return fail(c, "cannot read the hunk map");
    bytes = be32(hdr);
    at = (uint64_t)be16(hdr + 4) << 32 | be32(hdr + 6);
    lbits = hdr[12];
    sbits = hdr[13];
    raw = malloc(bytes ? bytes : 1);
    if (!raw)
        return fail(c, "out of memory");
    if (!c->h->read_at(c->h->ctx, map_at + 16, raw, bytes)) {
        free(raw);
        return fail(c, "cannot read the hunk map");
    }
    b.p = raw;
    b.bytes = bytes;
    b.pos = 0;
    if (!huff_tree(c, &b, lut)) {
        free(raw);
        return 0;
    }
    for (i = 0; i < c->hunks; i++) {    /* the types, run-length coded */
        if (repeat) {
            c->type[i] = last;
            repeat--;
            continue;
        }
        v = huff_one(lut, &b);
        if (v == HUNK_RLE_SMALL) {
            c->type[i] = last;
            repeat = 2 + (uint32_t)huff_one(lut, &b);
        } else if (v == HUNK_RLE_LARGE) {
            c->type[i] = last;
            repeat = 2 + 16 + ((uint32_t)huff_one(lut, &b) << 4);
            repeat += (uint32_t)huff_one(lut, &b);
        } else if (v < 0) {
            free(raw);
            return fail(c, "bad hunk map");
        } else {
            c->type[i] = last = (uint8_t)v;
        }
    }
    for (i = 0; i < c->hunks; i++) {    /* then each one's place */
        switch (c->type[i]) {
        case 0: case 1: case 2: case 3:
            c->offset[i] = at;
            c->length[i] = bits_read(&b, lbits);
            at += c->length[i];
            bits_read(&b, 16);          /* its CRC */
            break;
        case HUNK_NONE:
            c->offset[i] = at;
            c->length[i] = c->hunk_bytes;
            at += c->hunk_bytes;
            bits_read(&b, 16);
            break;
        case HUNK_SELF:
            c->offset[i] = last_self = bits_read(&b, sbits);
            break;
        case HUNK_SELF_1:
            last_self++;
            /* fall through */
        case HUNK_SELF_0:
            c->type[i] = HUNK_SELF;
            c->offset[i] = last_self;
            break;
        default:                        /* a parent's hunk: no parent here */
            break;
        }
    }
    free(raw);
    return 1;
}

/* ---- a hunk's sectors -------------------------------------------------- */

static void *lzma_alloc(ISzAllocPtr p, size_t size) { (void)p; return malloc(size); }
static void lzma_free(ISzAllocPtr p, void *a) { (void)p; free(a); }

static int lzma_hunk(Chd *c, const uint8_t *in, size_t n, uint8_t *out, size_t want)
{
    /* chdman's LZMA: level 9 for the hunk's size; lc 3, lp 0, pb 2. */
    static const ISzAlloc alloc = { lzma_alloc, lzma_free };
    uint8_t props[5];
    uint32_t dict = 1u << 26;
    SizeT out_len = want, in_len = n;
    ELzmaStatus status;
    int i;

    for (i = 11; i <= 30; i++) {
        if (want <= (2u << i)) { dict = 2u << i; break; }
        if (want <= (3u << i)) { dict = 3u << i; break; }
    }
    props[0] = 3 + 0 * 9 + 2 * 45;
    for (i = 0; i < 4; i++)
        props[1 + i] = (uint8_t)(dict >> (8 * i));
    if (LzmaDecode(out, &out_len, in, &in_len, props, 5, LZMA_FINISH_ANY, &status,
                   &alloc) != SZ_OK || out_len != want)
        return fail(c, "LZMA: a damaged hunk");
    return 1;
}

static int deflate_hunk(Chd *c, const uint8_t *in, size_t n, uint8_t *out, size_t want)
{
    if (!c->z_ready) {
        memset(&c->z, 0, sizeof c->z);
        if (inflateInit2(&c->z, -MAX_WBITS) != Z_OK)
            return fail(c, "zlib: cannot start");
        c->z_ready = 1;
    } else if (inflateReset(&c->z) != Z_OK) {
        return fail(c, "zlib: cannot reset");
    }
    c->z.next_in = (Bytef *)in;
    c->z.avail_in = (uInt)n;
    c->z.next_out = out;
    c->z.avail_out = (uInt)want;
    inflate(&c->z, Z_FINISH);
    if (c->z.total_out != want)
        return fail(c, "Deflate: a damaged hunk");
    return 1;
}

/* Hunk i's sectors (frames * 2352 bytes) into c->data. */
static int load_hunk(Chd *c, uint32_t i, int depth)
{
    uint32_t want = c->frames * CD_SECTOR, f;

    if (c->cached == i)
        return 1;
    if (i >= c->hunks || depth > 4)
        return fail(c, "bad hunk %u", i);
    switch (c->type[i]) {
    case 0: case 1: case 2: case 3: {
        uint32_t ecc = (c->frames + 7) / 8, lenb = c->hunk_bytes < 65536 ? 2 : 3;
        uint32_t base, n = c->length[i];
        uint32_t codec = c->codec[c->type[i]];
        if (n > c->hunk_bytes * 2u || n < ecc + lenb
                || !c->h->read_at(c->h->ctx, c->offset[i], c->src, n))
            return fail(c, "cannot read hunk %u", i);
        /* ECC flags, the sectors' compressed length, the sectors, the subcode */
        base = lenb == 2 ? be16(c->src + ecc) : (uint32_t)be16(c->src + ecc) << 8 | c->src[ecc + 2];
        if (base > n - ecc - lenb)
            return fail(c, "bad hunk %u", i);
        if (codec == 0x63646C7Au) {                         /* "cdlz" */
            if (!lzma_hunk(c, c->src + ecc + lenb, base, c->data, want))
                return 0;
        } else if (codec == 0x63647A6Cu) {                  /* "cdzl" */
            if (!deflate_hunk(c, c->src + ecc + lenb, base, c->data, want))
                return 0;
        } else {
            return fail(c, "hunk %u: codec %c%c%c%c is not read", i, codec >> 24,
                        (codec >> 16) & 0xFF, (codec >> 8) & 0xFF, codec & 0xFF);
        }
        break;
    }
    case HUNK_NONE:                 /* frames as they are: sector, subcode */
        if (!c->h->read_at(c->h->ctx, c->offset[i], c->src, c->hunk_bytes))
            return fail(c, "cannot read hunk %u", i);
        for (f = 0; f < c->frames; f++)
            memcpy(c->data + f * CD_SECTOR, c->src + f * CD_FRAME, CD_SECTOR);
        break;
    case HUNK_SELF:
        if (!load_hunk(c, (uint32_t)c->offset[i], depth + 1))
            return 0;
        break;
    default:
        return fail(c, "hunk %u is in a parent CHD", i);
    }
    c->cached = i;
    return 1;
}

/* The 2048 user bytes of the Mode 1 sector at a disc LBA in track 3. */
static int sector(Chd *c, uint32_t lba, uint8_t *out)
{
    uint64_t frame;
    if (lba < GD_HD_LBA)
        return fail(c, "sector %u is outside the data track", lba);
    frame = c->track_frame + (lba - GD_HD_LBA);
    if (!load_hunk(c, (uint32_t)(frame / c->frames), 0))
        return 0;
    memcpy(out, c->data + (frame % c->frames) * CD_SECTOR + 16, CD_USER);
    return 1;
}

/* Track 3's first frame: the frames of the tracks before it, each padded to
 * a multiple of 4 (CHGD entries: "TRACK:%d TYPE:%s ... FRAMES:%d ..."). */
static int find_track(Chd *c, uint64_t meta)
{
    uint64_t frame = 0;
    int seen = 0;

    while (meta) {
        uint8_t h[16];
        char text[256];
        uint32_t len;
        int track = 0, frames = 0;
        const char *p;

        if (!c->h->read_at(c->h->ctx, meta, h, 16))
            return fail(c, "cannot read the track list");
        len = (uint32_t)h[5] << 16 | be16(h + 6);
        if (be32(h) == 0x43484744u && len < sizeof text) {  /* "CHGD" */
            if (!c->h->read_at(c->h->ctx, meta + 16, text, len))
                return fail(c, "cannot read the track list");
            text[len] = 0;
            p = strstr(text, "FRAMES:");
            if (sscanf(text, "TRACK:%d", &track) != 1 || !p || sscanf(p, "FRAMES:%d", &frames) != 1)
                return fail(c, "bad track list entry");
            if (track == GD_HD_TRACK) {
                c->track_frame = frame;
                seen = 1;
            } else if (track < GD_HD_TRACK) {
                frame += ((uint64_t)frames + 3) & ~(uint64_t)3;
            }
        }
        meta = be64(h + 8);
    }
    return seen || fail(c, "this is not a GD-ROM (no track %d)", GD_HD_TRACK);
}

/* ---- the game image on the disc ----------------------------------------- */

static int find_image(Chd *c)
{
    uint8_t s[CD_USER];
    uint32_t root, size, at, i, k;

    if (!sector(c, GD_HD_LBA + 16, s))
        return 0;
    if (memcmp(s, "\001CD001", 6))
        return fail(c, "no ISO 9660 volume on the disc");
    root = le32(s + 156 + 2);
    size = le32(s + 156 + 10);
    for (at = 0; at < size; at += CD_USER) {
        if (!sector(c, root + at / CD_USER, s))
            return 0;
        for (i = 0; i < CD_USER && s[i]; i += s[i]) {
            uint8_t nl = s[i + 32];
            if (i + 33u + nl > CD_USER)
                break;
            for (k = 0; k < sizeof k_discs / sizeof *k_discs; k++) {
                size_t n = strlen(k_discs[k].image);
                if (nl >= n && !memcmp(s + i + 33, k_discs[k].image, n)
                        && (nl == n || s[i + 33 + n] == ';')) {
                    c->image_lba = le32(s + i + 2);
                    c->image_size = le32(s + i + 10);
                    des_key(c, k_discs[k].key);
                    return 1;
                }
            }
        }
    }
    return fail(c, "this disc holds no game this release knows");
}

/* n bytes of the decrypted image at off (off and n multiples of 8). */
static int image_read(Chd *c, uint64_t off, uint8_t *out, size_t n)
{
    uint8_t s[CD_USER];
    if (off + n > c->image_size)
        return fail(c, "the game image is shorter than its files");
    while (n) {
        uint32_t in = (uint32_t)(off % CD_USER);
        size_t take = CD_USER - in < n ? CD_USER - in : n;
        if (!sector(c, c->image_lba + (uint32_t)(off / CD_USER), s))
            return 0;
        memcpy(out, s + in, take);
        decrypt(c, out, take);
        out += take;
        off += take;
        n -= take;
    }
    return 1;
}

/* ---- FATX --------------------------------------------------------------- */

static uint32_t fat_next(const Chd *c, uint32_t cl)
{
    return c->fat_wide ? le32(c->fat + 4 * (size_t)cl) : le16(c->fat + 2 * (size_t)cl);
}

static int fat_end(const Chd *c, uint32_t cl)
{
    return cl == 0 || cl >= (c->fat_wide ? 0xFFFFFFF0u : 0xFFF0u) || cl > c->clusters;
}

static int read_cluster(Chd *c, uint32_t cl)
{
    return image_read(c, c->data_start + (uint64_t)(cl - 1) * c->cluster, c->buf, c->cluster);
}

static int extract_dir(Chd *c, uint32_t first, const char *path, int depth);

static int extract_file(Chd *c, uint32_t cl, uint32_t size, const char *path)
{
    void *f = c->h->create(c->h->ctx, path);
    uint32_t left = size, steps = 0;
    int ok = f != NULL;

    if (!f)
        return fail(c, "cannot create %s", path);
    while (ok && left) {
        uint32_t take = left < c->cluster ? left : c->cluster;
        if (fat_end(c, cl) || ++steps > c->clusters) {
            ok = fail(c, "%s is cut short in the image", path);
            break;
        }
        ok = read_cluster(c, cl)
             && (c->h->write(c->h->ctx, f, c->buf, take) || fail(c, "cannot write %s", path));
        left -= take;
        cl = fat_next(c, cl);
    }
    if (!c->h->close(c->h->ctx, f) && ok)
        ok = fail(c, "cannot finish %s", path);
    if (ok)
        c->files++;
    return ok;
}

/* Walks the directory, a cluster chain of 64-byte entries: name length
 * (0xE5 deleted; 0x00 or 0xFF the end), attributes (0x10 a directory), the
 * name (42 bytes), first cluster, size, times. */
static int extract_dir(Chd *c, uint32_t cl, const char *path, int depth)
{
    uint8_t *dir;
    uint32_t steps = 0, i;
    int ok = 1, done = 0;

    if (depth > 32)
        return fail(c, "directories nested too deep");
    dir = malloc(c->cluster);
    if (!dir)
        return fail(c, "out of memory");
    while (ok && !done && !fat_end(c, cl)) {
        if (++steps > c->clusters) {
            ok = fail(c, "a directory loops in the image");
            break;
        }
        ok = read_cluster(c, cl);
        if (!ok)
            break;
        memcpy(dir, c->buf, c->cluster);
        for (i = 0; ok && i + 64 <= c->cluster; i += 64) {
            const uint8_t *e = dir + i;
            char name[43], child[4096];
            uint8_t nl = e[0];
            if (nl == 0x00 || nl == 0xFF) {
                done = 1;
                break;
            }
            if (nl == 0xE5)
                continue;
            if (nl > 42)
                return free(dir), fail(c, "bad directory entry in the image");
            memcpy(name, e + 2, nl);
            name[nl] = 0;
            if (!nl || !strcmp(name, ".") || !strcmp(name, "..") || strchr(name, '/')
                    || strchr(name, '\\') || memchr(name, 0, nl))
                return free(dir), fail(c, "unsafe name in the image: %s", name);
            if (snprintf(child, sizeof child, "%s%s%s", path, path[0] ? "/" : "", name)
                    >= (int)sizeof child)
                return free(dir), fail(c, "path too long in the image");
            if (e[1] & 0x10) {
                ok = c->h->make_dir(c->h->ctx, child) || fail(c, "cannot create the folder %s", child);
                if (ok) {
                    c->dirs++;
                    ok = extract_dir(c, le32(e + 44), child, depth + 1);
                }
            } else {
                ok = extract_file(c, le32(e + 44), le32(e + 48), child);
            }
        }
        cl = fat_next(c, cl);
    }
    free(dir);
    return ok;
}

static int extract_fatx(Chd *c)
{
    uint8_t hdr[16];
    uint64_t fat_bytes;
    uint32_t root;

    if (!image_read(c, 0, hdr, 16))
        return 0;
    if (memcmp(hdr, "FATX", 4))
        return fail(c, "the game image does not decrypt (no FATX volume)");
    c->cluster = le32(hdr + 8) * 512u;
    root = le32(hdr + 12);
    if (c->cluster < 512 || c->cluster > (1u << 20) || c->image_size < 0x1000 + (uint64_t)c->cluster)
        return fail(c, "bad FATX volume");
    c->clusters = (uint32_t)((c->image_size - 0x1000) / c->cluster);
    c->fat_wide = c->clusters >= 0xFFF0;
    /* The FAT, from 4 KiB; on these discs padded to 64 KiB. */
    fat_bytes = ((uint64_t)(c->clusters + 1) * (c->fat_wide ? 4 : 2) + 0xFFFF) & ~(uint64_t)0xFFFF;
    c->data_start = 0x1000 + fat_bytes;
    c->fat = malloc((size_t)fat_bytes);
    c->buf = malloc(c->cluster);
    if (!c->fat || !c->buf)
        return fail(c, "out of memory");
    if (!image_read(c, 0x1000, c->fat, (size_t)fat_bytes))
        return 0;
    return extract_dir(c, root, "", 0);
}

/* ---- entry points ------------------------------------------------------- */

int chd_extract(const SquashfsHost *host, char *err, size_t err_size)
{
    uint8_t h[124];
    uint64_t logical, map_at, meta_at;
    uint32_t unit;
    Chd c;
    int ok, i;

    memset(&c, 0, sizeof c);
    c.h = host;
    c.err = err;
    c.err_size = err_size;
    c.cached = UINT32_MAX;
    if (err && err_size)
        err[0] = 0;
    if (!host->read_at(host->ctx, 0, h, sizeof h))
        return fail(&c, "cannot read the file");
    if (memcmp(h, "MComprHD", 8) || be32(h + 12) != 5)
        return fail(&c, "not a CHD version 5");
    for (i = 0; i < 4; i++)
        c.codec[i] = be32(h + 16 + 4 * i);
    logical = be64(h + 32);
    map_at = be64(h + 40);
    meta_at = be64(h + 48);
    c.hunk_bytes = be32(h + 56);
    unit = be32(h + 60);
    if (unit != CD_FRAME || !c.hunk_bytes || c.hunk_bytes % CD_FRAME || c.hunk_bytes > (1u << 20))
        return fail(&c, "not a CD or GD-ROM CHD");
    for (i = 0; i < 20 && !h[104 + i]; i++)
        ;
    if (i < 20)
        return fail(&c, "a CHD with a parent is not read");
    c.frames = c.hunk_bytes / CD_FRAME;
    c.hunks = (uint32_t)((logical + c.hunk_bytes - 1) / c.hunk_bytes);
    c.type = malloc(c.hunks);
    c.offset = malloc(sizeof *c.offset * c.hunks);
    c.length = calloc(c.hunks, sizeof *c.length);
    c.src = malloc(c.hunk_bytes * 2u);
    c.data = malloc(c.frames * CD_SECTOR);
    des_init();
    ok = c.type && c.offset && c.length && c.src && c.data ? 1 : fail(&c, "out of memory");
    ok = ok && read_map(&c, map_at) && find_track(&c, meta_at) && find_image(&c) && extract_fatx(&c);
    if (ok && !c.files)
        ok = fail(&c, "the disc's game image holds no files");
    if (c.z_ready)
        inflateEnd(&c.z);
    free(c.type);
    free(c.offset);
    free(c.length);
    free(c.src);
    free(c.data);
    free(c.fat);
    free(c.buf);
    return ok;
}

int game_image_extract(const SquashfsHost *host, char *err, size_t err_size)
{
    uint8_t magic[8];

    if (!host->read_at(host->ctx, 0, magic, sizeof magic)) {
        if (err && err_size)
            snprintf(err, err_size, "cannot read the file");
        return 0;
    }
    if (!memcmp(magic, "MComprHD", 8))
        return chd_extract(host, err, err_size);
    return squashfs_extract(host, err, err_size);
}
