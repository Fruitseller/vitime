#include "calendar.h"

#include <assert.h>

#define DAY(n) ((n) * UINT64_C(86400000000))

int main(void)
{
    /* 2024-02-29, a Thursday in a leap year. */
    uint32_t day = 19782;
    btp_period p = btp_calendar_period(day, BTP_PERIOD_MONTH);
    assert(p.range.from_unix_us == DAY(19754));
    assert(p.range.to_unix_us == DAY(19783));
    assert(p.bucket_count == 29);
    assert(p.buckets[28] == DAY(day));
    assert(btp_calendar_date(day).day == 29);
    assert(btp_calendar_weekday(day) == 3);
    assert(btp_calendar_move(day, BTP_PERIOD_MONTH, 1) == 19783);

    p = btp_calendar_period(day, BTP_PERIOD_WEEK);
    assert(p.range.from_unix_us == DAY(19779));
    assert(p.range.to_unix_us == DAY(19786));
    assert(p.bucket_count == 7);
    assert(btp_calendar_move(day, BTP_PERIOD_WEEK, -1) == 19772);

    p = btp_calendar_period(day, BTP_PERIOD_YEAR);
    assert(p.range.from_unix_us == DAY(19723));
    assert(p.range.to_unix_us == DAY(20089));
    assert(p.bucket_count == 12 && p.buckets[2] == DAY(19783));
    assert(btp_calendar_move(day, BTP_PERIOD_YEAR, 1) == 20089);

    p = btp_calendar_period(day, BTP_PERIOD_DAY);
    assert(p.range.from_unix_us == DAY(day) && p.range.to_unix_us == DAY(day + 1));
    assert(btp_calendar_move(day, BTP_PERIOD_DAY, 1) == day + 1);
    assert(btp_calendar_day(DAY(day + 1) - 1) == day);
    assert(btp_calendar_move(0, BTP_PERIOD_WEEK, -1) == 0);
    p = btp_calendar_period(0, BTP_PERIOD_WEEK);
    assert(p.range.from_unix_us == 0 && p.range.to_unix_us == DAY(4));
    assert(p.bucket_count == 4);
    assert(btp_calendar_move(4, BTP_PERIOD_WEEK, -1) == 0);

    assert(btp_calendar_move(BTP_CALENDAR_LAST_DAY, BTP_PERIOD_MONTH, 1) == BTP_CALENDAR_LAST_DAY);
    p = btp_calendar_period(BTP_CALENDAR_LAST_DAY, BTP_PERIOD_WEEK);
    assert(p.range.to_unix_us == DAY(BTP_CALENDAR_LAST_DAY + 1));
    p = btp_calendar_period(0, BTP_PERIOD_ALL);
    assert(p.range.from_unix_us == 0 && p.range.to_unix_us == UINT64_MAX);
    return 0;
}
