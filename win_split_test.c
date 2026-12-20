// Run on Windows with a disposable WIM containing several incompressible resources.
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <assert.h>
#include "core.h"
#include "installer.h"
#include "power.h"
#include "split.h"
int wmain(int argc, wchar_t **argv) {
    if (argc != 2)
        return 2;
    Stage s = {0};
    bool ok = splitImage(&s, argv[1], 64ull * BLOCK, 8ull * BLOCK);
    BYTE guid[16];
    for (unsigned i = 1; ok && (i == 1 || i <= s.count); i++) {
        WCHAR path[MAX_PATH];
        stagePath(&s, i, path);
        FILE *part = _wfopen(path, L"rb");
        if (!part) {
            ok = false;
            break;
        }
        BYTE header[44];
        ok = checkPart(header, fread(header, 1, 44, part), i, &s.count, guid);
        fclose(part);
    }
    printf("Windows imaging API produced %u parts\n", s.count);
    return clearStage(&s) && ok && s.count >= 2 ? 0 : 1;
}
