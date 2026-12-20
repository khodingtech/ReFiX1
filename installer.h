#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <wchar.h>
#include <string.h>
typedef struct {
    uint64_t bytes, allocated;
    unsigned files, required;
} Plan;
enum issue { OK_PLAN, TOO_LARGE, NO_SPACE, INCOMPLETE };
static bool sameName(const wchar_t *s, const wchar_t *lower) {
    while (*s && *lower) {
        wchar_t c = *s++;
        if (c >= L'A' && c <= L'Z')
            c += 32;
        if (c != *lower++)
            return false;
    }
    return !*s && !*lower;
}
static bool safeName(const wchar_t *s) {
    size_t n = wcslen(s);
    if (!n || n > 255 || s[n - 1] == '.' || s[n - 1] == ' ' || wcspbrk(s, L"\\/:*?\"<>|"))
        return false;
    for (; *s; s++)
        if (*s < 32)
            return false;
    return true;
}
static enum issue account(Plan *p, const wchar_t *relative, bool dir, uint64_t size, unsigned cluster,
                          uint64_t available) {
    if (size > UINT32_MAX)
        return TOO_LARGE;
    if (!cluster || p->allocated > available)
        return NO_SPACE;
    uint64_t cost = dir ? cluster : ((size + cluster - 1) / cluster) * cluster;
    // Reserve directory space for a short entry and the maximum long filename.
    cost += 704;
    if (cost > available - p->allocated)
        return NO_SPACE;
    p->allocated += cost;
    if (dir)
        return OK_PLAN;
    p->bytes += size;
    p->files++;
    if (size) {
        if (sameName(relative, L"efi\\boot\\bootx64.efi"))
            p->required |= 1;
        if (sameName(relative, L"sources\\boot.wim"))
            p->required |= 2;
        if (sameName(relative, L"sources\\install.wim") ||
            sameName(relative, L"sources\\install.esd") || sameName(relative, L"sources\\install.swm"))
            p->required |= 4;
        if (sameName(relative, L"setup.exe"))
            p->required |= 8;
    }
    return OK_PLAN;
}
static enum issue complete(const Plan *p) { return p->required == 15 ? OK_PLAN : INCOMPLETE; }
typedef bool (*chunk_fn)(void *, bool, unsigned char *, unsigned);
static bool copyStream(chunk_fn io, void *ctx, uint64_t size, unsigned char *scratch, unsigned block,
                       bool verify) {
    while (size) {
        unsigned n = size > block ? block : (unsigned)size;
        if (!io(ctx, false, scratch, n))
            return false;
        if (!io(ctx, true, scratch + (verify ? block : 0), n))
            return false;
        if (verify && memcmp(scratch, scratch + block, n))
            return false;
        size -= n;
    }
    return true;
}
