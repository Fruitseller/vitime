#ifndef BTP_JOURNAL_VIEW_H
#define BTP_JOURNAL_VIEW_H

#include <stdio.h>

#include "calendar.h"

#define BTP_VIEW_RECENT 4
#define BTP_VIEW_JOURNAL_PATH "ux0:/data/TrackPlug/sessions.bin"

typedef struct {
    char title_id[BTP_TITLE_ID_CAPACITY];
    uint64_t intervals;
    btp_play_interval recent[BTP_VIEW_RECENT];
} btp_view_history;

typedef enum {
    BTP_VIEW_READY,
    BTP_VIEW_MISSING,
    BTP_VIEW_IO_ERROR,
    BTP_VIEW_SHORT_TAIL,
    BTP_VIEW_BAD_RECORD,
    BTP_VIEW_NEW_VERSION,
    BTP_VIEW_STATS_ERROR
} btp_view_status;

typedef struct {
    btp_activity_stats stats;
    btp_view_history *histories;
    struct {
        uint64_t playtime_us;
        bool has_play;
    } buckets[BTP_CALENDAR_BUCKETS];
    uint64_t records; /* Intervals overlapping the selected period. */
    btp_view_status status;
} btp_journal_view;

/* Initialize with {0}. Scan from the stream's current position, replacing
 * the view with the selected period's data from the valid prefix. Pass a
 * period from btp_calendar_period. The caller owns the stream. */
void btp_view_read_period(btp_journal_view *view, FILE *journal, const btp_period *period);
void btp_view_clear(btp_journal_view *view);
/* Returns a view-owned pointer, valid until the view is cleared or reloaded. */
const btp_view_history *btp_view_title_history(const btp_journal_view *view, const char *id);

#endif
