#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "session_history.h"

static void launch_to_exit_emits_one_interval(void)
{
    btp_session_history history = {0};
    btp_play_interval interval = {0};
    char title[] = "PCSE00001";

    assert(btp_session_apply(&history, BTP_LAUNCH, title,
        (btp_session_time){10, 1704067199500000}, &interval) == BTP_HISTORY_UPDATED);
    assert(interval.title_id[0] == '\0');
    title[8] = '2';
    assert(btp_session_apply(&history, BTP_EXIT, "PCSE00001",
        (btp_session_time){1500010, 1704067190000000}, &interval) == BTP_HISTORY_INTERVAL);
    assert(strcmp(interval.title_id, "PCSE00001") == 0);
    assert(interval.start_unix_us == 1704067199500000);
    assert(interval.duration_us == 1500000);
    assert(interval.started_by_launch);
}

static void resume_starts_a_new_interval_without_counting_suspended_time(void)
{
    btp_session_history history = {0};
    btp_play_interval interval = {0};
    const char *title = "ULUS00001";

    assert(btp_session_apply(&history, BTP_LAUNCH, title,
        (btp_session_time){0, 10000000}, &interval) == BTP_HISTORY_UPDATED);
    assert(btp_session_apply(&history, BTP_SUSPEND, title,
        (btp_session_time){2000000, 12000000}, &interval) == BTP_HISTORY_INTERVAL);
    assert(interval.start_unix_us == 10000000);
    assert(interval.duration_us == 2000000);
    assert(interval.started_by_launch);
    assert(btp_session_apply(&history, BTP_RESUME, title,
        (btp_session_time){10000000, 20000000}, &interval) == BTP_HISTORY_UPDATED);
    assert(btp_session_apply(&history, BTP_EXIT, title,
        (btp_session_time){13000000, 23000000}, &interval) == BTP_HISTORY_INTERVAL);
    assert(interval.start_unix_us == 20000000);
    assert(interval.duration_us == 3000000);
    assert(!interval.started_by_launch);
}

static void exiting_while_suspended_does_not_emit_another_interval(void)
{
    btp_session_history history = {0};
    btp_play_interval interval = {0};
    const char *title = "PCSE00001";

    assert(btp_session_apply(&history, BTP_LAUNCH, title,
        (btp_session_time){1, 100}, &interval) == BTP_HISTORY_UPDATED);
    assert(btp_session_apply(&history, BTP_LAUNCH, title,
        (btp_session_time){2, 101}, &interval) == BTP_HISTORY_IGNORED);
    assert(btp_session_apply(&history, BTP_EXIT, "PCSE00002",
        (btp_session_time){3, 102}, &interval) == BTP_HISTORY_IGNORED);
    assert(btp_session_apply(&history, BTP_SUSPEND, title,
        (btp_session_time){4, 103}, &interval) == BTP_HISTORY_INTERVAL);
    assert(interval.duration_us == 3);
    assert(btp_session_apply(&history, BTP_SUSPEND, title,
        (btp_session_time){5, 104}, &interval) == BTP_HISTORY_IGNORED);
    assert(btp_session_apply(&history, BTP_EXIT, title,
        (btp_session_time){6, 105}, &interval) == BTP_HISTORY_UPDATED);
    assert(interval.duration_us == 3);
    assert(btp_session_apply(&history, BTP_EXIT, title,
        (btp_session_time){7, 106}, &interval) == BTP_HISTORY_IGNORED);
    assert(btp_session_apply(&history, BTP_RESUME, title,
        (btp_session_time){8, 107}, &interval) == BTP_HISTORY_IGNORED);
    assert(btp_session_apply(&history, BTP_LAUNCH, "PCSE00002",
        (btp_session_time){9, 108}, &interval) == BTP_HISTORY_UPDATED);
}

static void invalid_events_leave_the_open_interval_intact(void)
{
    btp_session_history history = {0};
    btp_play_interval interval = {.duration_us = 99};
    const char *title = "1234567890123456789012345678901";
    const char too_long[] = "12345678901234567890123456789012";
    btp_session_time start = {10, UINT64_MAX - 30};

    assert(btp_session_apply(&history, (btp_session_event)99, title,
        start, &interval) == BTP_HISTORY_INVALID);
    assert(btp_session_apply(&history, BTP_LAUNCH, too_long,
        start, &interval) == BTP_HISTORY_INVALID);
    assert(btp_session_apply(&history, BTP_LAUNCH, "",
        start, &interval) == BTP_HISTORY_INVALID);
    assert(btp_session_apply(&history, BTP_LAUNCH, title,
        start, &interval) == BTP_HISTORY_UPDATED);
    assert(btp_session_apply(&history, BTP_EXIT, title,
        (btp_session_time){9, 0}, &interval) == BTP_HISTORY_INVALID);
    assert(btp_session_apply(&history, BTP_EXIT, title,
        (btp_session_time){41, 0}, &interval) == BTP_HISTORY_INVALID);
    assert(interval.duration_us == 99);
    assert(btp_session_apply(&history, BTP_SUSPEND, title,
        (btp_session_time){40, 0}, &interval) == BTP_HISTORY_INTERVAL);
    assert(interval.duration_us == 30);
    assert(strcmp(interval.title_id, title) == 0);
    assert(btp_session_apply(&history, BTP_RESUME, title,
        (btp_session_time){39, 50}, &interval) == BTP_HISTORY_INVALID);
    assert(btp_session_apply(&history, BTP_RESUME, title,
        (btp_session_time){40, 50}, &interval) == BTP_HISTORY_UPDATED);
    assert(btp_session_apply(&history, BTP_EXIT, title,
        (btp_session_time){40, 50}, &interval) == BTP_HISTORY_INTERVAL);
    assert(interval.duration_us == 0);
}

int main(void)
{
    launch_to_exit_emits_one_interval();
    resume_starts_a_new_interval_without_counting_suspended_time();
    exiting_while_suspended_does_not_emit_another_interval();
    invalid_events_leave_the_open_interval_intact();
    puts("session history tests passed");
    return 0;
}
