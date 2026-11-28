#include "session_history.h"

#include <string.h>

btp_history_result btp_session_apply(btp_session_history *history,
    btp_session_event event, const char *title_id, btp_session_time time,
    btp_play_interval *interval)
{
    size_t length = 0;

    if (!history || !interval || !title_id || (unsigned int)event > BTP_EXIT)
        return BTP_HISTORY_INVALID;
    while (length < BTP_TITLE_ID_CAPACITY && title_id[length] != '\0')
        ++length;
    if (length == 0 || length == BTP_TITLE_ID_CAPACITY)
        return BTP_HISTORY_INVALID;

    if (event == BTP_LAUNCH) {
        if (history->title_id[0] != '\0')
            return BTP_HISTORY_IGNORED;
    } else {
        if (strcmp(history->title_id, title_id) != 0)
            return BTP_HISTORY_IGNORED;
        if ((event == BTP_RESUME && history->playing) ||
            (event == BTP_SUSPEND && !history->playing))
            return BTP_HISTORY_IGNORED;
    }

    if (time.monotonic_us < history->last_monotonic_us)
        return BTP_HISTORY_INVALID;

    btp_history_result result = BTP_HISTORY_UPDATED;
    if (event == BTP_LAUNCH || event == BTP_RESUME) {
        if (event == BTP_LAUNCH)
            memcpy(history->title_id, title_id, length + 1);
        history->start_unix_us = time.unix_us;
        history->playing = true;
        history->started_by_launch = event == BTP_LAUNCH;
    } else if (history->playing) {
        /* The last state change while playing was the launch or resume. */
        uint64_t duration_us = time.monotonic_us - history->last_monotonic_us;
        if (duration_us > UINT64_MAX - history->start_unix_us)
            return BTP_HISTORY_INVALID;

        *interval = (btp_play_interval){0};
        memcpy(interval->title_id, history->title_id, length + 1);
        interval->start_unix_us = history->start_unix_us;
        interval->duration_us = duration_us;
        interval->started_by_launch = history->started_by_launch;
        history->playing = false;
        result = BTP_HISTORY_INTERVAL;
    }

    if (event == BTP_EXIT)
        history->title_id[0] = '\0';
    history->last_monotonic_us = time.monotonic_us;
    return result;
}
