#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "activity_stats.h"

static void add(btp_activity_stats *stats, const char *id, uint64_t start,
    uint64_t duration, bool launch)
{
    btp_play_interval interval = { .start_unix_us = start,
        .duration_us = duration, .started_by_launch = launch };
    strcpy(interval.title_id, id);
    assert(btp_activity_stats_add(stats, &interval));
}

static void test_range_clips_playtime_but_only_counts_launch_starts(void)
{
    btp_activity_stats stats = { .range = {100, 200} };
    add(&stats, "A", 180, 50, true);
    add(&stats, "A", 90, 40, true);
    add(&stats, "B", 140, 10, false);
    add(&stats, "outside", 80, 20, true);
    add(&stats, "outside", 200, 50, true);
    assert(stats.title_count == 2);
    assert(stats.totals.playtime_us == 60);
    assert(stats.totals.launches == 1);
    assert(stats.totals.has_play);
    assert(stats.totals.first_played_unix_us == 100);
    assert(stats.totals.last_played_unix_us == 200);
    assert(strcmp(stats.titles[0].title_id, "A") == 0);
    assert(stats.titles[0].totals.playtime_us == 50);
    assert(stats.titles[0].totals.launches == 1);
    assert(strcmp(stats.titles[1].title_id, "B") == 0);
    assert(stats.titles[1].totals.playtime_us == 10);
    assert(stats.titles[1].totals.launches == 0);
    assert(stats.titles[1].totals.first_played_unix_us == 140);
    assert(stats.titles[1].totals.last_played_unix_us == 150);
    btp_activity_stats_dispose(&stats);
}

static void test_overflow_does_not_change_totals_or_insert_a_title(void)
{
    btp_activity_stats stats = { .range = {0, UINT64_MAX} };
    add(&stats, "A", 0, UINT64_MAX - 1, true);
    const btp_play_interval b = { "B", 10, 2, true };
    assert(!btp_activity_stats_add(&stats, &b));
    assert(stats.title_count == 1);
    assert(stats.totals.playtime_us == UINT64_MAX - 1);
    assert(stats.totals.launches == 1);
    assert(stats.titles[0].totals.playtime_us == UINT64_MAX - 1);

    add(&stats, "A", 0, 1, false);
    assert(stats.totals.playtime_us == UINT64_MAX);
    btp_activity_stats_dispose(&stats);
}

static void test_adjacent_ranges_split_playtime_and_assign_boundary_launch_once(void)
{
    btp_activity_stats before = { .range = {0, 100} };
    btp_activity_stats after = { .range = {100, 200} };
    add(&before, "A", 80, 30, true);
    add(&before, "B", 100, 0, true);
    add(&after, "A", 80, 30, true);
    add(&after, "B", 100, 0, true);
    assert(before.title_count == 1);
    assert(before.totals.playtime_us == 20);
    assert(before.totals.launches == 1);
    assert(after.title_count == 2);
    assert(after.totals.playtime_us == 10);
    assert(after.totals.launches == 1);
    assert(after.titles[1].totals.has_play);
    assert(after.titles[1].totals.first_played_unix_us == 100);
    assert(after.titles[1].totals.last_played_unix_us == 100);
    btp_activity_stats_dispose(&before);
    btp_activity_stats_dispose(&after);
}

static void test_empty_range_and_invalid_intervals(void)
{
    btp_activity_stats empty = { .range = {50, 50} };
    add(&empty, "A", 0, 100, true);
    assert(empty.title_count == 0);
    assert(!empty.totals.has_play);
    assert(btp_activity_stats_sort(&empty, BTP_ACTIVITY_BY_PLAYTIME));
    btp_activity_stats_dispose(&empty);

    const btp_play_interval interval = { "A", 0, 2, true };
    btp_activity_stats inverted = { .range = {2, 1} };
    assert(!btp_activity_stats_add(&inverted, &interval));
    btp_activity_stats stats = { .range = {0, UINT64_MAX} };
    const btp_play_interval no_id = { .duration_us = 2 };
    const btp_play_interval overflowing_end = { "A", UINT64_MAX, 1, false };
    btp_play_interval unterminated = interval;
    memset(unterminated.title_id, 'A', sizeof(unterminated.title_id));
    assert(!btp_activity_stats_add(&stats, &no_id));
    assert(!btp_activity_stats_add(&stats, &overflowing_end));
    assert(!btp_activity_stats_add(&stats, &unterminated));
    assert(stats.title_count == 0);

    add(&stats, "A", 0, 2, true);
    assert(stats.totals.has_play && stats.totals.first_played_unix_us == 0);
    btp_activity_stats_dispose(&stats);
    assert(stats.title_count == 0 && !stats.totals.has_play);
    add(&stats, "A", 0, 1, true);
    assert(stats.totals.playtime_us == 1);
    btp_activity_stats_dispose(&stats);
}

static void assert_order(const btp_activity_stats *stats, const char *ids)
{
    assert(stats->title_count == strlen(ids));
    for (size_t i = 0; ids[i]; ++i)
        assert(stats->titles[i].title_id[0] == ids[i]);
}

static void test_rankings_offer_distinct_orders_with_title_id_tiebreaks(void)
{
    btp_activity_stats stats = { .range = {0, 100} };
    add(&stats, "B", 10, 20, true);
    add(&stats, "B", 40, 3, true);
    add(&stats, "A", 10, 20, true);
    add(&stats, "A", 40, 3, true);
    add(&stats, "C", 48, 21, true);
    add(&stats, "D", 1, 30, false);
    add(&stats, "E", 3, 0, true);

    uint64_t average = 99;
    assert(btp_activity_average(&stats.titles[0].totals, &average));
    assert(average == 11);
    assert(!btp_activity_average(&stats.titles[3].totals, &average));
    assert(average == 11);
    assert(btp_activity_average(&stats.titles[4].totals, &average));
    assert(average == 0);

    const struct { btp_activity_rank rank; const char *order; } expected[] = {
        {BTP_ACTIVITY_BY_PLAYTIME, "DABCE"},
        {BTP_ACTIVITY_BY_LAUNCHES, "ABCED"},
        {BTP_ACTIVITY_BY_AVERAGE, "CABED"},
        {BTP_ACTIVITY_BY_FIRST_PLAYED, "DEABC"},
        {BTP_ACTIVITY_BY_LAST_PLAYED, "CABDE"},
        {BTP_ACTIVITY_BY_TITLE_ID, "ABCDE"},
    };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        assert(btp_activity_stats_sort(&stats, expected[i].rank));
        assert_order(&stats, expected[i].order);
    }
    add(&stats, "B", 77, 20, false);
    assert(btp_activity_stats_sort(&stats, BTP_ACTIVITY_BY_PLAYTIME));
    assert_order(&stats, "BDACE");
    btp_activity_stats_dispose(&stats);
}

int main(void)
{
    test_range_clips_playtime_but_only_counts_launch_starts();
    test_overflow_does_not_change_totals_or_insert_a_title();
    test_adjacent_ranges_split_playtime_and_assign_boundary_launch_once();
    test_empty_range_and_invalid_intervals();
    test_rankings_offer_distinct_orders_with_title_id_tiebreaks();
    puts("activity statistics tests passed");
    return 0;
}
