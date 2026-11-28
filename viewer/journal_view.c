#include "journal_view.h"
#include "session_journal.h"

#include <stdlib.h>
#include <string.h>

void btp_view_clear(btp_journal_view *view)
{
    btp_activity_stats_dispose(&view->stats);
    free(view->histories);
    *view = (btp_journal_view){0};
}

static size_t history_index(const btp_journal_view *view, const char *id)
{
    size_t i = 0;
    while (i < view->stats.title_count && strcmp(view->histories[i].title_id, id))
        ++i;
    return i;
}

const btp_view_history *btp_view_title_history(const btp_journal_view *view, const char *id)
{
    size_t i = history_index(view, id);
    return i < view->stats.title_count ? &view->histories[i] : NULL;
}

static bool reserve_history(btp_journal_view *view, size_t *capacity)
{
    if (view->stats.title_count < *capacity) return true;
    if (*capacity > SIZE_MAX / sizeof(*view->histories) / 2) return false;
    size_t next = *capacity ? *capacity * 2 : 16;
    btp_view_history *histories = realloc(view->histories, next * sizeof(*histories));
    if (!histories) return false;
    view->histories = histories;
    *capacity = next;
    return true;
}

static bool add_interval(btp_journal_view *view, const btp_period *period,
    const btp_play_interval *interval, size_t *capacity)
{
    btp_play_interval clipped;
    if (!btp_activity_clip(period->range, interval, &clipped)) return true;

    size_t i = history_index(view, clipped.title_id);
    bool new_title = i == view->stats.title_count;
    if (new_title && !reserve_history(view, capacity)) return false;
    if (!btp_activity_stats_add(&view->stats, &clipped)) return false;

    btp_view_history *history = &view->histories[i];
    if (new_title) {
        *history = (btp_view_history){0};
        strcpy(history->title_id, clipped.title_id);
    }
    ++history->intervals;
    memmove(history->recent + 1, history->recent,
        (BTP_VIEW_RECENT - 1) * sizeof(*history->recent));
    history->recent[0] = clipped;
    ++view->records;

    for (size_t bucket = 0; bucket < period->bucket_count; ++bucket) {
        btp_activity_range range = {period->buckets[bucket], period->buckets[bucket + 1]};
        btp_play_interval part;
        if (btp_activity_clip(range, &clipped, &part)) {
            view->buckets[bucket].has_play = true;
            /* Each bucket is a subset of the checked period total. */
            view->buckets[bucket].playtime_us += part.duration_us;
        }
    }
    return true;
}

void btp_view_read_period(btp_journal_view *view, FILE *journal, const btp_period *period)
{
    btp_view_clear(view);
    view->stats.range = period->range;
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
        if (!add_interval(view, period, &interval, &capacity)) {
            view->status = BTP_VIEW_STATS_ERROR;
            return;
        }
    }
}
