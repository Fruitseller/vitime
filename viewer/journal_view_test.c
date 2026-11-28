#include "journal_view.h"
#include "session_journal.h"

#include <assert.h>
#include <string.h>

static void append(FILE *file, btp_play_interval interval)
{
    uint8_t bytes[BTP_JOURNAL_RECORD_SIZE];
    assert(btp_journal_encode(&interval, bytes, sizeof(bytes)));
    assert(fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes));
}

static void period_summary(void)
{
    const uint64_t day = BTP_CALENDAR_DAY_US;
    const uint64_t start = 19779 * day;
    btp_period period = btp_calendar_period(19779, BTP_PERIOD_WEEK);
    btp_journal_view view = {0};
    FILE *file = tmpfile();
    assert(file);
    append(file, (btp_play_interval){"VITA00001", start - 10, 40, true});
    append(file, (btp_play_interval){"PSP000001", start + day - 20, 100, true});
    append(file, (btp_play_interval){"VITA00001", start + 7 * day - 5, 20, false});
    append(file, (btp_play_interval){"OFF000001", start + 7 * day, 0, true});
    assert(fwrite("BT", 1, 2, file) == 2);
    rewind(file);
    btp_view_read_period(&view, file, &period);
    assert(view.status == BTP_VIEW_SHORT_TAIL && view.records == 3);
    assert(view.stats.title_count == 2);
    assert(view.stats.totals.playtime_us == 135 && view.stats.totals.launches == 1);
    assert(view.buckets[0].playtime_us == 50 && view.buckets[0].has_play);
    assert(view.buckets[1].playtime_us == 80 && view.buckets[1].has_play);
    assert(view.buckets[2].playtime_us == 0 && !view.buckets[2].has_play);
    assert(view.buckets[6].playtime_us == 5 && view.buckets[6].has_play);
    assert(btp_activity_stats_sort(&view.stats, BTP_ACTIVITY_BY_AVERAGE));
    assert(!strcmp(view.stats.titles[0].title_id, "PSP000001"));
    const btp_activity_title *vita = &view.stats.titles[1];
    assert(!strcmp(vita->title_id, "VITA00001") && vita->totals.playtime_us == 35);
    assert(vita->totals.launches == 0 && vita->totals.first_played_unix_us == start);
    assert(vita->totals.last_played_unix_us == start + 7 * day);
    const btp_view_history *history = btp_view_title_history(&view, vita->title_id);
    assert(history && history->intervals == 2);
    assert(history->recent[0].start_unix_us == start + 7 * day - 5);
    assert(history->recent[0].duration_us == 5);
    assert(history->recent[1].start_unix_us == start && !history->recent[1].started_by_launch);

    period = btp_calendar_period(19779, BTP_PERIOD_ALL);
    rewind(file);
    btp_view_read_period(&view, file, &period);
    assert(view.status == BTP_VIEW_SHORT_TAIL && view.records == 4 && view.stats.title_count == 3);
    assert(view.stats.totals.playtime_us == 160 && view.stats.totals.launches == 3);
    fclose(file);
    btp_view_clear(&view);
}

int main(void)
{
    period_summary();
    btp_period all = btp_calendar_period(0, BTP_PERIOD_ALL);
    btp_journal_view view = {0};
    FILE *file = tmpfile();
    assert(file);
    btp_view_read_period(&view, file, &all);
    assert(view.status == BTP_VIEW_READY && view.stats.title_count == 0);
    rewind(file);
    append(file, (btp_play_interval){"VITA00001", 300, 40, true});
    append(file, (btp_play_interval){"PSP000001", 250, 80, true});
    append(file, (btp_play_interval){"VITA00001", 100, 20, false});
    assert(fwrite("BT", 1, 2, file) == 2);
    rewind(file);
    btp_view_read_period(&view, file, &all);
    assert(view.status == BTP_VIEW_SHORT_TAIL && view.records == 3 && view.stats.title_count == 2);
    assert(btp_activity_stats_sort(&view.stats, BTP_ACTIVITY_BY_PLAYTIME));
    assert(!strcmp(view.stats.titles[0].title_id, "PSP000001"));
    const btp_activity_title *vita = &view.stats.titles[1];
    assert(!strcmp(vita->title_id, "VITA00001") && vita->totals.playtime_us == 60);
    assert(vita->totals.launches == 1);
    assert(vita->totals.first_played_unix_us == 100 && vita->totals.last_played_unix_us == 340);
    const btp_view_history *history = btp_view_title_history(&view, vita->title_id);
    assert(history && history->intervals == 2);
    assert(history->recent[0].start_unix_us == 100 && history->recent[1].start_unix_us == 300);
    fclose(file);

    file = tmpfile();
    assert(file);
    assert(fwrite("BTPJ\2", 1, 5, file) == 5);
    rewind(file);
    btp_view_read_period(&view, file, &all);
    assert(view.status == BTP_VIEW_NEW_VERSION && view.stats.title_count == 0);
    fclose(file);

    file = tmpfile();
    assert(file);
    append(file, (btp_play_interval){"VITA00001", 100, 20, true});
    assert(fseek(file, 46, SEEK_SET) == 0 && fputc(0, file) == 0);
    assert(fseek(file, 0, SEEK_END) == 0);
    append(file, (btp_play_interval){"PSP000001", 250, 80, true});
    rewind(file);
    btp_view_read_period(&view, file, &all);
    assert(view.status == BTP_VIEW_BAD_RECORD && view.stats.title_count == 0);
    fclose(file);
    btp_view_clear(&view);
    return 0;
}
