#include "activity_stats.h"

#include <stdlib.h>
#include <string.h>

static bool reserve_title(btp_activity_stats *stats)
{
    const size_t max_capacity = SIZE_MAX / sizeof(*stats->titles);
    if (stats->title_count < stats->capacity) return true;
    if (stats->capacity == max_capacity) return false;
    size_t capacity = stats->capacity > max_capacity / 2 ? max_capacity :
        (stats->capacity ? stats->capacity * 2 : 1);
    btp_activity_title *titles = realloc(stats->titles, capacity * sizeof(*titles));
    if (!titles) return false;
    stats->titles = titles;
    stats->capacity = capacity;
    return true;
}

static void update_totals(btp_activity_totals *totals, uint64_t start,
    uint64_t end, bool launch)
{
    totals->playtime_us += end - start;
    totals->launches += launch;
    if (!totals->has_play || start < totals->first_played_unix_us)
        totals->first_played_unix_us = start;
    if (!totals->has_play || end > totals->last_played_unix_us)
        totals->last_played_unix_us = end;
    totals->has_play = true;
}

bool btp_activity_clip(btp_activity_range range, const btp_play_interval *interval,
    btp_play_interval *clipped)
{
    uint64_t from = range.from_unix_us, to = range.to_unix_us;
    if (from >= to ||
        interval->duration_us > UINT64_MAX - interval->start_unix_us)
        return false;

    uint64_t start = interval->start_unix_us;
    uint64_t end = start + interval->duration_us;
    if (start >= to || (start == end ? start < from : end <= from)) return false;
    bool launch = start >= from && interval->started_by_launch;
    if (start < from) start = from;
    if (end > to) end = to;
    *clipped = *interval;
    clipped->start_unix_us = start;
    clipped->duration_us = end - start;
    clipped->started_by_launch = launch;
    return true;
}

bool btp_activity_stats_add(btp_activity_stats *stats,
    const btp_play_interval *interval)
{
    if (!stats || !interval || !interval->title_id[0] ||
        !memchr(interval->title_id, '\0', sizeof(interval->title_id)) ||
        interval->duration_us > UINT64_MAX - interval->start_unix_us ||
        stats->range.from_unix_us > stats->range.to_unix_us)
        return false;

    btp_play_interval clipped;
    if (!btp_activity_clip(stats->range, interval, &clipped)) return true;
    uint64_t start = clipped.start_unix_us;
    uint64_t end = start + clipped.duration_us;
    bool launch = clipped.started_by_launch;

    /* No title can exceed the corresponding total across all titles. */
    if (end - start > UINT64_MAX - stats->totals.playtime_us ||
        (launch && stats->totals.launches == UINT64_MAX)) return false;

    size_t index = 0;
    while (index < stats->title_count &&
        strcmp(stats->titles[index].title_id, interval->title_id) != 0)
        ++index;
    if (index == stats->title_count) {
        if (!reserve_title(stats)) return false;
        stats->titles[index] = (btp_activity_title){0};
        strcpy(stats->titles[index].title_id, interval->title_id);
        ++stats->title_count;
    }
    update_totals(&stats->titles[index].totals, start, end, launch);
    update_totals(&stats->totals, start, end, launch);
    return true;
}

bool btp_activity_average(const btp_activity_totals *totals, uint64_t *average_us)
{
    if (!totals || !totals->launches || !average_us) return false;
    *average_us = totals->playtime_us / totals->launches;
    return true;
}

static int compare_title_id(const void *left, const void *right)
{
    const btp_activity_title *a = left, *b = right;
    return strcmp(a->title_id, b->title_id);
}

#define COMPARE_FIELD(field, first, second) \
    static int compare_##field(const void *left, const void *right) \
    { \
        const btp_activity_title *a = left, *b = right; \
        if (first->totals.field < second->totals.field) return -1; \
        if (first->totals.field > second->totals.field) return 1; \
        return compare_title_id(left, right); \
    }

COMPARE_FIELD(playtime_us, b, a)
COMPARE_FIELD(launches, b, a)
COMPARE_FIELD(first_played_unix_us, a, b)
COMPARE_FIELD(last_played_unix_us, b, a)
#undef COMPARE_FIELD

static int compare_average(const void *left, const void *right)
{
    const btp_activity_title *a = left, *b = right;
    uint64_t avg_a = 0, avg_b = 0;
    bool has_a = btp_activity_average(&a->totals, &avg_a);
    bool has_b = btp_activity_average(&b->totals, &avg_b);
    if (has_a != has_b) return has_a ? -1 : 1;
    if (avg_a != avg_b) return avg_a > avg_b ? -1 : 1;
    return compare_title_id(left, right);
}

bool btp_activity_stats_sort(btp_activity_stats *stats, btp_activity_rank rank)
{
    int (*compare)(const void *, const void *);
    switch (rank) {
        case BTP_ACTIVITY_BY_PLAYTIME: compare = compare_playtime_us; break;
        case BTP_ACTIVITY_BY_LAUNCHES: compare = compare_launches; break;
        case BTP_ACTIVITY_BY_AVERAGE: compare = compare_average; break;
        case BTP_ACTIVITY_BY_FIRST_PLAYED: compare = compare_first_played_unix_us; break;
        case BTP_ACTIVITY_BY_LAST_PLAYED: compare = compare_last_played_unix_us; break;
        case BTP_ACTIVITY_BY_TITLE_ID: compare = compare_title_id; break;
        default: return false;
    }
    if (!stats) return false;
    if (stats->title_count > 1)
        qsort(stats->titles, stats->title_count, sizeof(*stats->titles), compare);
    return true;
}

void btp_activity_stats_dispose(btp_activity_stats *stats)
{
    if (!stats) return;
    free(stats->titles);
    *stats = (btp_activity_stats){ .range = stats->range };
}
