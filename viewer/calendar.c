#include "calendar.h"

static unsigned leaps_through(unsigned year)
{
    return year / 4 - year / 100 + year / 400;
}

static uint32_t year_start(unsigned year)
{
    return 365 * (year - 1970) + leaps_through(year - 1) - leaps_through(1969);
}

static unsigned month_length(unsigned year, unsigned month)
{
    static const unsigned lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return lengths[month - 1] + (month == 2 && leaps_through(year) != leaps_through(year - 1));
}

uint32_t btp_calendar_day(uint64_t unix_us)
{
    uint64_t day = unix_us / BTP_CALENDAR_DAY_US;
    return day <= BTP_CALENDAR_LAST_DAY ? (uint32_t)day : BTP_CALENDAR_LAST_DAY;
}

btp_date btp_calendar_date(uint32_t day)
{
    if (day > BTP_CALENDAR_LAST_DAY) day = BTP_CALENDAR_LAST_DAY;
    unsigned low = 1970, high = 10000;
    while (high - low > 1) {
        unsigned middle = (low + high) / 2;
        if (year_start(middle) <= day) low = middle;
        else high = middle;
    }
    day -= year_start(low);
    unsigned month = 1;
    while (day >= month_length(low, month))
        day -= month_length(low, month++);
    return (btp_date){low, month, day + 1};
}

unsigned btp_calendar_weekday(uint32_t day)
{
    return (day % 7 + 3) % 7;
}

btp_period btp_calendar_period(uint32_t day, btp_period_kind kind)
{
    btp_period period = {0};
    if (day > BTP_CALENDAR_LAST_DAY) day = BTP_CALENDAR_LAST_DAY;
    uint32_t start = day, end = day + 1;
    switch (kind) {
    case BTP_PERIOD_DAY:
        break;
    case BTP_PERIOD_WEEK: {
        unsigned weekday = btp_calendar_weekday(day);
        start = day >= weekday ? day - weekday : 0;
        end = day + 7 - weekday;
        if (end > BTP_CALENDAR_LAST_DAY + 1) end = BTP_CALENDAR_LAST_DAY + 1;
        break;
    }
    case BTP_PERIOD_MONTH: {
        btp_date date = btp_calendar_date(day);
        start = day - (date.day - 1);
        end = start + month_length(date.year, date.month);
        break;
    }
    case BTP_PERIOD_YEAR: {
        unsigned year = btp_calendar_date(day).year;
        start = year_start(year);
        end = year_start(year + 1);
        uint32_t month_start = start;
        for (unsigned month = 1; month <= 12; ++month) {
            period.buckets[period.bucket_count++] = month_start * BTP_CALENDAR_DAY_US;
            month_start += month_length(year, month);
        }
        break;
    }
    default:
        period.range.to_unix_us = UINT64_MAX;
        return period;
    }
    if (kind == BTP_PERIOD_WEEK || kind == BTP_PERIOD_MONTH) {
        for (uint32_t d = start; d < end; ++d)
            period.buckets[period.bucket_count++] = d * BTP_CALENDAR_DAY_US;
    }
    period.range = (btp_activity_range){start * BTP_CALENDAR_DAY_US, end * BTP_CALENDAR_DAY_US};
    period.buckets[period.bucket_count] = period.range.to_unix_us;
    return period;
}

uint32_t btp_calendar_move(uint32_t day, btp_period_kind kind, int direction)
{
    if (kind == BTP_PERIOD_ALL) return day;
    btp_period period = btp_calendar_period(day, kind);
    if (direction > 0) {
        uint64_t next = period.range.to_unix_us / BTP_CALENDAR_DAY_US;
        return next <= BTP_CALENDAR_LAST_DAY ? (uint32_t)next : day;
    }
    if (period.range.from_unix_us == 0) return day;
    btp_period previous = btp_calendar_period(
        btp_calendar_day(period.range.from_unix_us - 1), kind);
    return btp_calendar_day(previous.range.from_unix_us);
}
