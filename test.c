#include "core.h"
#include <assert.h>
#include <stdio.h>
static byte_t scratch[2 * BLOCK], image[BLOCK + 512], copy[sizeof image], ids[32] = {1};
static bool rd(void *p, u64 offset, void *b, unsigned n) {
    assert(offset + n <= sizeof image);
    memcpy(b, (byte_t *)p + offset, n);
    return true;
}
static bool wr(void *p, u64 offset, void *b, unsigned n) {
    assert(offset + n <= sizeof image);
    memcpy((byte_t *)p + offset, b, n);
    return true;
}
static bool save(void *p, u64 offset, void *b, unsigned n) {
    assert(offset + n <= 128 * BLOCK && !(offset % 512) && !(n % 512));
    return !fseek(p, offset, SEEK_SET) && fwrite(b, 1, n, p) == n;
}
int main(int argc, char **argv) {
    assert(classify(image, sizeof image, sizeof image) == UNKNOWN);
    memcpy(image + 32769, "CD001", 5);
    assert(classify(image, sizeof image, sizeof image) == OPTICAL);
    image[510] = 85;
    image[511] = 170;
    image[450] = 12;
    image[458] = 4;
    assert(classify(image, sizeof image, sizeof image) == HYBRID);
    image[32769] = 0;
    assert(classify(image, sizeof image, sizeof image) == RAW);
    image[BLOCK + 1] = 23;
    assert(transfer(rd, image, wr, copy, sizeof image, scratch, false));
    assert(transfer(rd, image, rd, copy, sizeof image, scratch, true));
    copy[BLOCK + 1]++;
    assert(!transfer(rd, image, rd, copy, sizeof image, scratch, true));
    assert(!format32(save, NULL, 64 * BLOCK, 0, ids, scratch));
    for (int i = 0; i < 2; i++) {
        FILE *f = argc == 3 ? fopen(argv[i + 1], "wb+x") : tmpfile();
        assert(f && format32(save, f, 128 * BLOCK, i, ids, scratch));
        rewind(f);
        assert(fread(image, 1, sizeof image, f) == sizeof image);
        assert(classify(image, 65536, 128 * BLOCK) == RAW);
        assert(image[450] == (i ? 238 : 12));
        assert(!memcmp(image + BLOCK + 82, "FAT32   ", 8));
        if (i) {
            assert(!memcmp(image + 512, "EFI PART", 8));
            uint32_t crc;
            memcpy(&crc, image + 528, 4);
            put32(image + 528, 0);
            assert(crc == crc32(image + 512, 92));
        }
        fclose(f);
    }
    puts("Classification, write, verification, corruption and FAT32 layout checks passed");
}
