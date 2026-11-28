#include "legacy_view.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

void btp_legacy_view_clear(btp_legacy_view *view)
{
    free(view->titles);
    *view = (btp_legacy_view){0};
}

static size_t record_id_length(const char *name)
{
    size_t length = strlen(name);
    if (length <= 4 || length - 4 >= BTP_TITLE_ID_CAPACITY || strcmp(name + length - 4, ".bin"))
        return 0;
    length -= 4;
    for (size_t i = 0; i < length; ++i) {
        char c = name[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return 0;
    }
    return length;
}

static bool read_seconds(const char *path, uint64_t *seconds)
{
    FILE *file = fopen(path, "rb");
    if (!file) return false;

    /* Read one extra byte to reject trailing data. Legacy files are LE seconds. */
    unsigned char bytes[9];
    size_t count = fread(bytes, 1, sizeof(bytes), file);
    bool valid = !ferror(file) && (count == 4 || count == 8);
    fclose(file);
    if (!valid) return false;

    *seconds = 0;
    for (size_t i = 0; i < count; ++i)
        *seconds |= (uint64_t)bytes[i] << (8 * i);
    return true;
}

static bool append_title(btp_legacy_view *view, size_t *capacity, const btp_legacy_title *title)
{
    if (view->count == *capacity) {
        if (*capacity > SIZE_MAX / sizeof(*view->titles) / 2) return false;
        size_t next = *capacity ? *capacity * 2 : 16;
        btp_legacy_title *titles = realloc(view->titles, next * sizeof(*titles));
        if (!titles) return false;
        view->titles = titles;
        *capacity = next;
    }
    view->titles[view->count++] = *title;
    return true;
}

void btp_legacy_read(btp_legacy_view *view, const char *directory)
{
    btp_legacy_view_clear(view);
    DIR *dir = opendir(directory);
    if (!dir) {
        view->status = errno == ENOENT ? BTP_LEGACY_MISSING : BTP_LEGACY_IO_ERROR;
        return;
    }

    size_t length = strlen(directory), capacity = 0;
    enum { PATH_EXTRA = 1 + BTP_TITLE_ID_CAPACITY + 4 }; /* Slash, ID, suffix, NUL. */
    char *path = length <= SIZE_MAX - PATH_EXTRA ? malloc(length + PATH_EXTRA) : NULL;
    if (!path) {
        view->status = BTP_LEGACY_NO_MEMORY;
    } else {
        memcpy(path, directory, length);
        path[length] = '/';
        for (;;) {
            errno = 0;
            struct dirent *entry = readdir(dir);
            if (!entry) {
                if (errno) view->status = BTP_LEGACY_IO_ERROR;
                break;
            }
            size_t id_length = record_id_length(entry->d_name);
            if (!id_length) continue;
            memcpy(path + length + 1, entry->d_name, id_length + 5);
            struct stat st;
            if (stat(path, &st) != 0) {
                ++view->skipped;
                continue;
            }
            if (!S_ISREG(st.st_mode)) continue;

            btp_legacy_title title = {0};
            if (!read_seconds(path, &title.seconds)) {
                ++view->skipped;
                continue;
            }
            memcpy(title.title_id, entry->d_name, id_length);
            if (!append_title(view, &capacity, &title)) {
                view->status = BTP_LEGACY_NO_MEMORY;
                break;
            }
        }
    }
    free(path);
    if (closedir(dir) != 0 && view->status == BTP_LEGACY_READY)
        view->status = BTP_LEGACY_IO_ERROR;
}

static int compare_id(const void *left, const void *right)
{
    const btp_legacy_title *a = left, *b = right;
    return strcmp(a->title_id, b->title_id);
}

static int compare_seconds(const void *left, const void *right)
{
    const btp_legacy_title *a = left, *b = right;
    if (a->seconds != b->seconds) return a->seconds > b->seconds ? -1 : 1;
    return compare_id(left, right);
}

void btp_legacy_sort(btp_legacy_view *view, bool by_id)
{
    if (view->count > 1)
        qsort(view->titles, view->count, sizeof(*view->titles), by_id ? compare_id : compare_seconds);
}
