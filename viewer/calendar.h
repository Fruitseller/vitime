#ifndef BTP_CALENDAR_H
#define BTP_CALENDAR_H

#include "activity_stats.h"

#define BTP_CALENDAR_DAY_US UINT64_C(86400000000)
#define BTP_CALENDAR_LAST_DAY UINT32_C(2932896) /* 9999-12-31 */
#define BTP_CALENDAR_BUCKETS 31

typedef enum {
    BTP_PERIOD_ALL, BTP_PERIOD_DAY, BTP_PERIOD_WEEK, BTP_PERIOD_MONTH,
    BTP_PERIOD_YEAR, BTP_PERIOD_COUNT
} btp_period_kind;

typedef struct { unsigned year, month, day; } btp_date;

typedef struct {
    btp_activity_range range;
    size_t bucket_count;
    /* UTC starts of the days (week/month) or months (year), plus the end. */
    uint64_t buckets[BTP_CALENDAR_BUCKETS + 1];
} btp_period;

/* UTC Gregorian dates. Days are zero-based from 1970-01-01. */
uint32_t btp_calendar_day(uint64_t unix_us);
btp_date btp_calendar_date(uint32_t day);
unsigned btp_calendar_weekday(uint32_t day); /* Monday = 0 */
btp_period btp_calendar_period(uint32_t day, btp_period_kind kind);
/* Return the first day of the adjacent period, or day at the calendar limit.
 * direction must be -1 or 1. */
uint32_t btp_calendar_move(uint32_t day, btp_period_kind kind, int direction);

#endif
