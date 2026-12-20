#include "installer.h"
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
