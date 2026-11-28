#ifndef BETTERTRACKPLUG_ACTIVITY_STATS_H
#define BETTERTRACKPLUG_ACTIVITY_STATS_H

#include <stddef.h>

#include "session_history.h"

typedef struct {
    uint64_t from_unix_us;
    uint64_t to_unix_us;
} btp_activity_range;

typedef struct {
    uint64_t playtime_us;
    uint64_t launches;
    bool has_play;
    uint64_t first_played_unix_us;
    uint64_t last_played_unix_us;
} btp_activity_totals;

typedef struct {
    char title_id[BTP_TITLE_ID_CAPACITY];
    btp_activity_totals totals;
} btp_activity_title;

/*
 * Initialize with { .range = {from, to} }; do not alter fields afterwards.
 * Read totals and the title_count rows in titles. The accumulator owns the
 * rows: do not copy it, and do not retain row pointers across mutations.
 */
typedef struct {
    btp_activity_range range;
    btp_activity_totals totals;
    btp_activity_title *titles;
    size_t title_count;
    size_t capacity;
} btp_activity_stats;

/* Intersect a completed interval with [from, to). A launch outside the
 * range is cleared. A point belongs to the range containing its start.
 * Return false without writing if there is no overlap or the end overflows.
 * The output may alias the input. Both pointers must be non-null. */
bool btp_activity_clip(btp_activity_range range, const btp_play_interval *interval,
    btp_play_interval *clipped);

/*
 * Add one completed play interval, in any order. Clip playtime and first/last
 * timestamps to [from, to). Last played is the clipped end, not end minus
 * one microsecond. A zero-duration interval is a point at start. Count a
 * launch only if its start is in range and started_by_launch is true.
 * Out-of-range records and an empty range are successful no-ops.
 * Return false without changing stats on invalid input (including inverted
 * range), overflow, or allocation failure. Input must not alias stats.
 */
bool btp_activity_stats_add(btp_activity_stats *stats,
    const btp_play_interval *interval);

/* In-range playtime divided by in-range launches, rounded down to microseconds.
 * Return false without writing if there are no launches or a pointer is null. */
bool btp_activity_average(const btp_activity_totals *totals, uint64_t *average_us);

typedef enum {
    BTP_ACTIVITY_BY_PLAYTIME,
    BTP_ACTIVITY_BY_LAUNCHES,
    BTP_ACTIVITY_BY_AVERAGE,
    BTP_ACTIVITY_BY_FIRST_PLAYED,
    BTP_ACTIVITY_BY_LAST_PLAYED,
    BTP_ACTIVITY_BY_TITLE_ID
} btp_activity_rank;

/*
 * Sort rows in place: highest playtime/launches/average first, earliest first
 * play, or most recent last play. Missing averages come last. Ties and title
 * ID order use ascending bytewise title IDs. Return false for an invalid rank
 * or null stats. Sort again after adding records if order matters.
 */
bool btp_activity_stats_sort(btp_activity_stats *stats, btp_activity_rank rank);

/* Free the rows and clear the totals, keeping the range for reuse. */
void btp_activity_stats_dispose(btp_activity_stats *stats);

#endif
