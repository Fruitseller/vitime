#ifndef BTP_JOURNAL_VIEW_H
#define BTP_JOURNAL_VIEW_H

#include <stdio.h>

#include "session_history.h"

#define BTP_VIEW_RECENT 4
#define BTP_VIEW_JOURNAL_PATH "ux0:/data/TrackPlug/sessions.bin"

typedef struct {
    char title_id[BTP_TITLE_ID_CAPACITY];
    uint64_t playtime_us, launches, intervals, first_us, last_us;
    btp_play_interval recent[BTP_VIEW_RECENT];
} btp_view_title;

typedef enum {
    BTP_VIEW_READY,
    BTP_VIEW_MISSING,
    BTP_VIEW_IO_ERROR,
    BTP_VIEW_SHORT_TAIL,
    BTP_VIEW_BAD_RECORD,
    BTP_VIEW_NEW_VERSION,
    BTP_VIEW_NO_MEMORY
} btp_view_status;

typedef struct {
    btp_view_title *titles;
    size_t count;
    uint64_t records;
    btp_view_status status;
} btp_journal_view;

/* Initialize with {0}. Scan a binary stream from its current position, replacing
 * the old view with the valid prefix. The caller owns the stream. */
void btp_view_read(btp_journal_view *view, FILE *journal);
void btp_view_clear(btp_journal_view *view);
void btp_view_sort(btp_journal_view *view, bool by_launches);

#endif
