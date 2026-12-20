#pragma once
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <wchar.h>

static bool splitCandidate(const wchar_t *name, uint64_t size) {
    return size > UINT32_MAX && sameName(name, L"sources\\install.wim");
}
// WIM headers store the set GUID at 24 and the one-based part pair at 40.
static bool checkPart(const unsigned char *h, size_t n, unsigned index, unsigned *count,
                      unsigned char guid[16]) {
    if (n < 44 || memcmp(h, "MSWIM\0\0\0", 8))
        return false;
    unsigned part = h[40] + 256 * h[41], total = h[42] + 256 * h[43];
    if (part != index || total < 2 || part > total || total > 999)
        return false;
    if (index == 1) {
        *count = total;
        memcpy(guid, h + 24, 16);
    }
    return *count == total && !memcmp(h + 24, guid, 16);
}
static const wchar_t *imageHint(const unsigned char *data, size_t n, wchar_t title[33]) {
    title[0] = 0;
    for (size_t pos = 32768; pos + 2048 <= n; pos += 2048) {
        const unsigned char *p = data + pos;
        if (p[0] != 1 || memcmp(p + 1, "CD001", 5))
            continue;
        char label[33] = {0};
        for (int i = 0; i < 32; i++) {
            unsigned c = p[40 + i];
            label[i] = c >= 32 && c < 127 ? c : ' ';
            title[i] = label[i];
            if (c >= 'a' && c <= 'z')
                label[i] = c - 32;
        }
        title[32] = 0;
        for (int i = 31; i >= 0 && title[i] == ' '; i--)
            title[i] = 0;
        if (strstr(label, "UBUNTU") || strstr(label, "DEBIAN") || strstr(label, "FEDORA") ||
            strstr(label, "LINUX"))
            return L"Linux label. Confirm USB writing support with the publisher.";
        if (strstr(label, "WINDOWS") || strstr(label, "CCCOMA") || strstr(label, "CPBA") ||
            strstr(label, "ESD-ISO"))
            return L"Windows label. Choose Windows ISO for x64 UEFI setup.";
        break;
    }
    return L"Check the publisher's boot instructions before writing.";
}
