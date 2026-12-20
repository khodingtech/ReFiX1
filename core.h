#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t byte_t;
typedef uint64_t u64;
typedef bool (*io_fn)(void *, u64, void *, unsigned);
#define BLOCK (1024 * 1024)

static bool transfer(io_fn source, void *src, io_fn dest, void *dst, u64 size, byte_t *buffer,
                     bool verify) {
    for (u64 pos = 0; pos < size;) {
        unsigned n = size - pos > BLOCK ? BLOCK : (unsigned)(size - pos);
        if (!source(src, pos, buffer, n))
            return false;
        if (verify) {
            if (!dest(dst, pos, buffer + BLOCK, n) || memcmp(buffer, buffer + BLOCK, n))
                return false;
        } else if (!dest(dst, pos, buffer, n))
            return false;
        pos += n;
    }
    return true;
}

enum type { UNKNOWN, OPTICAL, HYBRID, RAW };
static enum type classify(const byte_t *b, unsigned n, u64 size) {
    bool optical = false;
    for (unsigned i = 32768; i + 7 <= n; i += 2048)
        if (!memcmp(b + i + 1, "CD001", 5) || !memcmp(b + i + 1, "BEA01", 5))
            optical = true;
    bool disk = false;
    if (n >= 512 && b[510] == 85 && b[511] == 170 && size % 512 == 0) {
        for (int i = 446; i < 510; i += 16) {
            uint32_t start, len;
            memcpy(&start, b + i + 8, 4);
            memcpy(&len, b + i + 12, 4);
            if (!(b[i] & 127) && b[i + 4] && len && (u64)start + len <= size / 512)
                disk = true;
        }
        if (!optical && (b[0] == 235 || b[0] == 233) && b[11] == 0 && b[12] == 2)
            disk = true;
    }
    return optical ? (disk ? HYBRID : OPTICAL) : (disk ? RAW : UNKNOWN);
}

static void put16(byte_t *b, uint16_t x) { memcpy(b, &x, 2); }
static void put32(byte_t *b, uint32_t x) { memcpy(b, &x, 4); }
static void put64(byte_t *b, u64 x) { memcpy(b, &x, 8); }
static uint32_t crc32(const byte_t *b, unsigned n) {
    uint32_t r = ~0u;
    while (n--) {
        r ^= *b++;
        for (int j = 0; j < 8; j++)
            r = (r >> 1) ^ ((r & 1) ? 0xedb88320u : 0);
    }
    return ~r;
}

// Generate a single aligned, empty FAT32 partition. Caller supplies two random GUIDs.
// All offsets in the I/O interface are bytes. Only 512-byte sectors are supported.
static bool format32(io_fn out, void *ctx, u64 size, bool gpt, const byte_t *ids, byte_t *b) {
    if (size % 512 || size < 128ull * BLOCK || size > 256ull * 1024 * BLOCK)
        return false;
    uint32_t sectors = size / 512, first = 2048, end = sectors - 2048, total = end - first;
    unsigned spc = total < 2097152 ? 2 : total < 16777216 ? 8 : total < 67108864 ? 16 : 64;
    unsigned fat = (total - 32 + 2 * spc + 128 * spc + 1) / (128 * spc + 2);
    unsigned clusters = (total - 32 - 2 * fat) / spc;
    if (clusters < 65525 || clusters + 2 > fat * 128)
        return false;
    memset(b, 0, BLOCK);
    if (!out(ctx, 0, b, BLOCK) || !out(ctx, size - BLOCK, b, BLOCK))
        return false;
    unsigned meta = 32 + 2 * fat + spc;
    for (unsigned i = 0; i < meta; i += 2048)
        if (!out(ctx, (first + i) * 512ull, b, (meta - i > 2048 ? 2048 : meta - i) * 512))
            return false;
    put32(b, 0xffffff8);
    put32(b + 4, 0xfffffff);
    put32(b + 8, 0xfffffff);
    for (int j = 0; j < 2; j++)
        if (!out(ctx, (first + 32 + j * fat) * 512ull, b, 512))
            return false;
    memset(b, 0, 1024);
    memcpy(b,
           "\xeb\x58\x90"
           "MSWIN4.1",
           11);
    put16(b + 11, 512);
    b[13] = spc;
    b[14] = 32;
    b[16] = 2;
    b[21] = 248;
    b[24] = 63;
    b[26] = 255;
    put32(b + 28, first);
    put32(b + 32, total);
    put32(b + 36, fat);
    b[44] = 2;
    b[48] = 1;
    b[50] = 6;
    b[64] = 128;
    b[66] = 41;
    memcpy(b + 67, ids, 4);
    memcpy(b + 71, "NO NAME    FAT32   ", 19);
    b[90] = 235;
    b[91] = 254;
    put16(b + 510, 0xaa55);
    memcpy(b + 512, "RRaA", 4);
    memcpy(b + 996, "rrAa", 4);
    put32(b + 1000, clusters - 1);
    put32(b + 1004, 3);
    put16(b + 1022, 0xaa55);
    for (int j = 0; j < 2; j++)
        if (!out(ctx, (first + 6 * j) * 512ull, b, 1024))
            return false;
    memset(b, 0, BLOCK);
    if (gpt) {
        byte_t *h = b + 512, *p = b + 1024;
        const byte_t basic[] = {0xa2, 0xa0, 0xd0, 0xeb, 0xe5, 0xb9, 0x33, 0x44,
                                0x87, 0xc0, 0x68, 0xb6, 0xb7, 0x26, 0x99, 0xc7};
        memcpy(p, basic, 16);
        memcpy(p + 16, ids + 16, 16);
        put64(p + 32, first);
        put64(p + 40, end - 1);
        memcpy(h, "EFI PART", 8);
        put32(h + 8, 65536);
        h[12] = 92;
        put64(h + 40, 34);
        put64(h + 48, sectors - 34);
        memcpy(h + 56, ids, 16);
        put32(h + 80, 128);
        put32(h + 84, 128);
        put32(h + 88, crc32(p, 16384));
        for (int backup = 1; backup >= 0; backup--) {
            put64(h + 24, backup ? sectors - 1 : 1);
            put64(h + 32, backup ? 1 : sectors - 1);
            put64(h + 72, backup ? sectors - 33 : 2);
            put32(h + 16, 0);
            put32(h + 16, crc32(h, 92));
            if (backup && (!out(ctx, size - 33 * 512, p, 16384) || !out(ctx, size - 512, h, 512)))
                return false;
        }
    }
    memcpy(b + 440, ids, 4);
    b[450] = gpt ? 238 : 12;
    b[447] = gpt ? 0 : 32;
    b[448] = gpt ? 2 : 33;
    memset(b + 451, 255, 3);
    put32(b + 454, gpt ? 1 : first);
    put32(b + 458, gpt ? sectors - 1 : total);
    put16(b + 510, 0xaa55);
    return out(ctx, 0, b, gpt ? 34 * 512 : 512);
}
