#include "installer.h"
#include "power.h"
#include <assert.h>
#include <stdio.h>
typedef struct {
    FILE *src, *dst;
    bool verify;
} Files;
static bool fileio(void *context, bool dest, unsigned char *b, unsigned n) {
    Files *f = context;
    if (dest && !f->verify)
        return fwrite(b, 1, n, f->dst) == n;
    return fread(b, 1, n, dest ? f->dst : f->src) == n;
}
int main(void) {
    assert(splitCandidate(L"SOURCES\\Install.WIM", 1ull << 32));
    assert(!splitCandidate(L"sources\\install.esd", 1ull << 32));
    assert(!splitCandidate(L"sources\\install.wim", UINT32_MAX));
    unsigned count = 0;
    unsigned char header[44] = "MSWIM", guid[16];
    header[40] = 1;
    header[42] = 3;
    assert(checkPart(header, 44, 1, &count, guid) && count == 3);
    header[40] = 3;
    assert(!checkPart(header, 44, 2, &count, guid));
    header[40] = 2;
    header[24] = 1;
    assert(!checkPart(header, 44, 2, &count, guid));
    header[24] = 0;
    assert(checkPart(header, 44, 2, &count, guid));
    assert(!checkPart(header, 43, 2, &count, guid));
    header[42] = 2;
    assert(!checkPart(header, 44, 2, &count, guid));
    unsigned char iso[34816] = {0};
    wchar_t title[33];
    iso[32768] = 1;
    memcpy(iso + 32769, "CD001", 5);
    memcpy(iso + 32808, "CCCOMA_X64", 10);
    assert(wcsstr(imageHint(iso, sizeof iso, title), L"Windows") && !wcscmp(title, L"CCCOMA_X64"));
    memcpy(iso + 32808, "Ubuntu LTS", 10);
    assert(wcsstr(imageHint(iso, sizeof iso, title), L"Linux"));
    assert(!wcsstr(imageHint(iso, 33000, title), L"Linux"));
    puts("SWM header consistency, splitting policy and ISO labels passed");
    Plan p = {0};
    assert(safeName(L"bootx64.efi"));
    assert(!safeName(L"..") && !safeName(L"a:b") && !safeName(L"a\\b") && !safeName(L"dir. "));
    assert(account(&p, L"setup.exe", 0, 12, 4096, 1024) == NO_SPACE);
    assert(account(&p, L"large.wim", 0, 1ull << 32, 4096, 1ull << 34) == TOO_LARGE);
    assert(!p.files);
    assert(account(&p, L"setup.exe", 0, 12, 4096, 65536) == OK_PLAN);
    assert(account(&p, L"EFI\\BOOT\\BOOTX64.EFI", 0, 4096, 4096, 65536) == OK_PLAN);
    assert(account(&p, L"sources\\boot.wim", 0, 64, 4096, 65536) == OK_PLAN);
    assert(complete(&p) == INCOMPLETE);
    const wchar_t *payloads[] = {L"sources\\INSTALL.WIM", L"Sources\\install.esd",
                                 L"sources\\install.swm"};
    for (int i = 0; i < 3; i++) {
        Plan q = p;
        assert(account(&q, payloads[i], false, UINT32_MAX, 4096, 1ull << 34) == OK_PLAN);
        assert(complete(&q) == OK_PLAN && q.files == 4);
    }
    Files f = {tmpfile(), tmpfile(), false};
    assert(f.src && f.dst);
    for (int i = 0; i < 9001; i++)
        fputc(i % 251, f.src);
    rewind(f.src);
    unsigned char scratch[8192];
    assert(copyStream(fileio, &f, 9001, scratch, 4096, false));
    f.verify = true;
    rewind(f.src);
    rewind(f.dst);
    assert(copyStream(fileio, &f, 9001, scratch, 4096, true));
    rewind(f.src);
    fseek(f.dst, 8921, SEEK_SET);
    fputc(255, f.dst);
    rewind(f.dst);
    assert(!copyStream(fileio, &f, 9001, scratch, 4096, true));
    rewind(f.src);
    rewind(f.dst);
    f.verify = false;
    assert(!copyStream(fileio, &f, 9002, scratch, 4096, false));
    fclose(f.src);
    fclose(f.dst);
    puts("Installer plan, FAT32 boundaries, copy, corruption and short-read tests passed");
}
