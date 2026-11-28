#define _POSIX_C_SOURCE 200809L
#include "legacy_view.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void fixture(const char *dir, const char *name, const void *bytes, size_t size)
{
    char path[512];
    assert(snprintf(path, sizeof(path), "%s/%s", dir, name) < (int)sizeof(path));
    FILE *file = fopen(path, "wb");
    assert(file);
    assert(fwrite(bytes, 1, size, file) == size);
    assert(fclose(file) == 0);
}

int main(void)
{
    char dir[512];
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !*tmp) tmp = ".";
    assert(snprintf(dir, sizeof(dir), "%s/btp-legacy.XXXXXX", tmp) < (int)sizeof(dir));
    assert(mkdtemp(dir));
    const unsigned char four[] = {0x01, 0x02, 0x03, 0xf4};
    const unsigned char eight[] = {0x02, 0, 0, 0, 1, 0, 0, 0};
    const unsigned char zero[4] = {0};
    const unsigned char too_long[9] = {0};
    const unsigned char max[] = {255, 255, 255, 255, 255, 255, 255, 255};
    fixture(dir, "AAAA00001.bin", four, sizeof(four));
    fixture(dir, "BBBB00002.bin", eight, sizeof(eight));
    fixture(dir, "C-0_3.bin", four, sizeof(four));
    fixture(dir, "ZERO.bin", zero, sizeof(zero));
    fixture(dir, "MAX.bin", max, sizeof(max));
    fixture(dir, "short.bin", four, 3);
    fixture(dir, "partial.bin", eight, 7);
    fixture(dir, "extra.bin", too_long, sizeof(too_long));
    fixture(dir, "empty.bin", zero, 0);
    fixture(dir, "notes.txt", four, sizeof(four));
    fixture(dir, "bad id.bin", four, sizeof(four));
    fixture(dir, ".bin", four, sizeof(four));
    fixture(dir, "ABCDEFGHIJKLMNOPQRSTUVWXYZ123456.bin", four, sizeof(four));
    char nested[1024];
    snprintf(nested, sizeof(nested), "%s/folder.bin", dir);
    assert(mkdir(nested, 0700) == 0);

    btp_legacy_view view = {0};
    btp_legacy_read(&view, dir);
    assert(view.status == BTP_LEGACY_READY);
    assert(view.skipped == 4);
    assert(view.count == 5);
    btp_legacy_sort(&view, false);
    assert(!strcmp(view.titles[0].title_id, "MAX"));
    assert(view.titles[0].seconds == UINT64_MAX);
    assert(!strcmp(view.titles[1].title_id, "BBBB00002"));
    assert(view.titles[1].seconds == UINT64_C(4294967298));
    assert(!strcmp(view.titles[2].title_id, "AAAA00001"));
    assert(view.titles[2].seconds == UINT64_C(4093837825));
    assert(!strcmp(view.titles[3].title_id, "C-0_3"));
    assert(view.titles[4].seconds == 0);
    btp_legacy_sort(&view, true);
    assert(!strcmp(view.titles[0].title_id, "AAAA00001"));
    assert(!strcmp(view.titles[4].title_id, "ZERO"));

    btp_legacy_read(&view, nested);
    assert(view.status == BTP_LEGACY_READY && view.count == 0 && view.skipped == 0);
    assert(rmdir(nested) == 0);
    btp_legacy_read(&view, nested);
    assert(view.status == BTP_LEGACY_MISSING && view.count == 0);
    btp_legacy_view_clear(&view);

    const char *files[] = {"AAAA00001.bin", "BBBB00002.bin", "C-0_3.bin", "ZERO.bin",
        "MAX.bin", "short.bin", "partial.bin", "extra.bin", "empty.bin", "notes.txt",
        "bad id.bin", ".bin", "ABCDEFGHIJKLMNOPQRSTUVWXYZ123456.bin"};
    for (size_t i = 0; i < sizeof(files) / sizeof(*files); ++i) {
        snprintf(nested, sizeof(nested), "%s/%s", dir, files[i]);
        assert(unlink(nested) == 0);
    }
    assert(rmdir(dir) == 0);
}
