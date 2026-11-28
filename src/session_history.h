#ifndef BETTERTRACKPLUG_SESSION_HISTORY_H
#define BETTERTRACKPLUG_SESSION_HISTORY_H

#include <stdbool.h>
#include <stdint.h>

#define BTP_TITLE_ID_CAPACITY 32

typedef enum {
    BTP_LAUNCH,
    BTP_RESUME,
    BTP_SUSPEND,
    BTP_EXIT
} btp_session_event;

typedef struct {
    uint64_t monotonic_us;
    uint64_t unix_us; /* Microseconds since the Unix epoch. */
} btp_session_time;

typedef struct {
    char title_id[BTP_TITLE_ID_CAPACITY];
    uint64_t start_unix_us;
    uint64_t duration_us;
    bool started_by_launch;
} btp_play_interval;

/* Caller-owned state. Initialize with {0}; do not modify its fields directly. */
typedef struct {
    char title_id[BTP_TITLE_ID_CAPACITY];
    uint64_t start_unix_us;
    uint64_t last_monotonic_us;
    bool playing;
    bool started_by_launch;
} btp_session_history;

typedef enum {
    BTP_HISTORY_IGNORED,
    BTP_HISTORY_UPDATED,
    BTP_HISTORY_INTERVAL,
    BTP_HISTORY_INVALID
} btp_history_result;

/*
 * Feed events for one tracked title at a time, in monotonic clock order.
 * Launch starts a session. Suspend closes its play interval, resume opens
 * another, and exit ends the session (without an interval if suspended).
 * Duplicate/inapplicable events are ignored. Exit the old title before
 * launching a different one. Reinitialize after a monotonic clock reset.
 *
 * The title ID is copied and must be a nonempty string of at most 31 bytes.
 * All pointers must be non-null. Events that would change state cannot go back
 * in monotonic time or produce an interval with an unrepresentable Unix end.
 * Invalid events do not change state or output.
 * Only BTP_HISTORY_INTERVAL writes to interval, including for zero duration.
 * The interval begins at the launch/resume Unix timestamp and has monotonic
 * duration. Only launch/resume use unix_us, so wall clock changes cannot
 * change the duration of an open interval.
 */
btp_history_result btp_session_apply(btp_session_history *history,
    btp_session_event event, const char *title_id, btp_session_time time,
    btp_play_interval *interval);

#endif
