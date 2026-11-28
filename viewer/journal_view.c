#include "journal_view.h"
#include "session_journal.h"

#include <stdlib.h>
#include <string.h>

void btp_view_clear(btp_journal_view *view)
{
    free(view->titles);
    *view = (btp_journal_view){0};
}

static btp_view_title *find_title(btp_journal_view *view, const char *id, size_t *capacity)
{
    for (size_t i = 0; i < view->count; ++i) {
        if (!strcmp(view->titles[i].title_id, id))
            return &view->titles[i];
    }

    if (view->count == *capacity) {
        if (*capacity > SIZE_MAX / sizeof(*view->titles) / 2)
            return NULL;
        size_t next = *capacity ? *capacity * 2 : 16;
        btp_view_title *titles = realloc(view->titles, next * sizeof(*titles));
        if (!titles)
            return NULL;
        view->titles = titles;
        *capacity = next;
    }

    btp_view_title *title = &view->titles[view->count++];
    *title = (btp_view_title){.first_us = UINT64_MAX};
    strcpy(title->title_id, id);
    return title;
}

static void add_interval(btp_view_title *title, btp_play_interval interval)
{
    uint64_t end = interval.start_unix_us + interval.duration_us;
    if (title->first_us > interval.start_unix_us)
        title->first_us = interval.start_unix_us;
    if (title->last_us < end)
        title->last_us = end;
    if (interval.duration_us > UINT64_MAX - title->playtime_us)
        title->playtime_us = UINT64_MAX;
    else
        title->playtime_us += interval.duration_us;
    title->launches += interval.started_by_launch;
    ++title->intervals;
    memmove(title->recent + 1, title->recent,
        (BTP_VIEW_RECENT - 1) * sizeof(*title->recent));
    title->recent[0] = interval;
}

void btp_view_read(btp_journal_view *view, FILE *journal)
{
    btp_view_clear(view);
    size_t capacity = 0;
    uint8_t bytes[BTP_JOURNAL_RECORD_SIZE];
    for (;;) {
        size_t size = fread(bytes, 1, sizeof(bytes), journal);
        if (ferror(journal)) {
            view->status = BTP_VIEW_IO_ERROR;
            return;
        }
        if (size == 0)
            return;

        btp_play_interval interval;
        switch (btp_journal_decode(bytes, size, &interval)) {
        case BTP_JOURNAL_OK:
            break;
        case BTP_JOURNAL_TRUNCATED:
            view->status = BTP_VIEW_SHORT_TAIL;
            return;
        case BTP_JOURNAL_UNSUPPORTED_VERSION:
            view->status = BTP_VIEW_NEW_VERSION;
            return;
        default:
            view->status = BTP_VIEW_BAD_RECORD;
            return;
        }
        btp_view_title *title = find_title(view, interval.title_id, &capacity);
        if (!title) {
            view->status = BTP_VIEW_NO_MEMORY;
            return;
        }
        add_interval(title, interval);
        ++view->records;
    }
}

static int compare_playtime(const void *a, const void *b)
{
    const btp_view_title *left = a, *right = b;
    if (left->playtime_us != right->playtime_us)
        return left->playtime_us > right->playtime_us ? -1 : 1;
    return strcmp(left->title_id, right->title_id);
}

static int compare_launches(const void *a, const void *b)
{
    const btp_view_title *left = a, *right = b;
    if (left->launches != right->launches)
        return left->launches > right->launches ? -1 : 1;
    return compare_playtime(a, b);
}

void btp_view_sort(btp_journal_view *view, bool by_launches)
{
    if (view->count > 1)
        qsort(view->titles, view->count, sizeof(*view->titles),
            by_launches ? compare_launches : compare_playtime);
}
