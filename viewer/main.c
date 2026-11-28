#include "journal_view.h"
#include "legacy_view.h"

#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <string.h>

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/rtc.h>
#include <psp2/touch.h>
#include <vita2d.h>

#define COLOR(r, g, b) (UINT32_C(0xff000000) | ((b) << 16) | ((g) << 8) | (r))
#define INK COLOR(236, 243, 249)
#define MUTED COLOR(164, 184, 201)
#define PANEL COLOR(27, 40, 56)
#define SELECTED COLOR(39, 67, 83)
#define ACCENT COLOR(106, 232, 200)
#define WARNING COLOR(255, 192, 129)
#define US_PER_SEC UINT64_C(1000000)

enum {
    WIDTH = 960, HEIGHT = 544, LEFT = 36, RIGHT = 924,
    TAB_Y = 61, TAB_STEP = 94, BUTTON_H = 38, FOOT_Y = 486,
    ROW_TOP = 221, ROW_HEIGHT = 43, ROWS = 5, SPLIT = 520,
    GRID_X = 536, GRID_Y = 216, GRID_H = 38,
    LEGACY_TAB = BTP_PERIOD_COUNT, TAB_COUNT = LEGACY_TAB + 1,
    PREV_X = 604, NEXT_X = 704, TODAY_X = 804, PERIOD_BUTTON_W = 96
};

static const char *const tab_labels[TAB_COUNT] = {"All", "Day", "Week", "Month", "Year", "Legacy"};
static const char *const months[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};
static const char *const weekdays[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
static const struct {
    btp_activity_rank rank;
    const char *label;
} ranks[] = {
    {BTP_ACTIVITY_BY_PLAYTIME, "Playtime"}, {BTP_ACTIVITY_BY_LAUNCHES, "Launches"},
    {BTP_ACTIVITY_BY_AVERAGE, "Average"}, {BTP_ACTIVITY_BY_FIRST_PLAYED, "First played"},
    {BTP_ACTIVITY_BY_LAST_PLAYED, "Last played"}, {BTP_ACTIVITY_BY_TITLE_ID, "Title ID"}
};

typedef struct {
    btp_journal_view journal;
    btp_legacy_view lifetime;
    btp_period period;
    btp_period_kind kind;
    uint32_t day;
    size_t selected, rank, cell;
    bool detail, calendar_focus, legacy, legacy_by_id;
} viewer;

static vita2d_pgf *font;

static void text(int x, int y, unsigned color, float scale, const char *format, ...)
    __attribute__((format(printf, 5, 6)));

static void text(int x, int y, unsigned color, float scale, const char *format, ...)
{
    char line[160];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    vita2d_pgf_draw_text(font, x, y, color, scale, line);
}

static void display_id(char *out, const char *id)
{
    for (; *id; ++out, ++id) {
        unsigned char c = (unsigned char)*id;
        *out = c >= 32 && c < 127 ? c : '?';
    }
    *out = '\0';
}

static void duration_seconds(char out[32], uint64_t s)
{
    if (s < 3600)
        snprintf(out, 32, "%" PRIu64 "m %02" PRIu64 "s", s / 60, s % 60);
    else
        snprintf(out, 32, "%" PRIu64 "h %02" PRIu64 "m", s / 3600, s / 60 % 60);
}

static void duration(char out[32], uint64_t us)
{
    if (us && us < US_PER_SEC) strcpy(out, "<1s");
    else duration_seconds(out, us / US_PER_SEC);
}

static void timestamp(char out[32], uint64_t us)
{
    if (us / BTP_CALENDAR_DAY_US > BTP_CALENDAR_LAST_DAY) {
        snprintf(out, 32, "Out of range");
        return;
    }
    btp_date date = btp_calendar_date(btp_calendar_day(us));
    unsigned minutes = (unsigned)(us / US_PER_SEC / 60 % (24 * 60));
    snprintf(out, 32, "%04u-%02u-%02u %02u:%02u", date.year, date.month,
        date.day, minutes / 60, minutes % 60);
}

static bool today(uint32_t *day)
{
    SceDateTime date;
    SceUInt64 seconds;
    if (sceRtcGetCurrentClockUtc(&date) < 0 || sceRtcGetTime64_t(&date, &seconds) < 0 ||
        seconds > UINT64_C(253402300799))
        return false;
    *day = btp_calendar_day(seconds * US_PER_SEC);
    return true;
}

static void sort_titles(viewer *app)
{
    if (app->legacy) btp_legacy_sort(&app->lifetime, app->legacy_by_id);
    else btp_activity_stats_sort(&app->journal.stats, ranks[app->rank].rank);
    app->selected = 0;
}

static void reload_journal(viewer *app)
{
    app->period = btp_calendar_period(app->day, app->kind);
    FILE *journal = fopen(BTP_VIEW_JOURNAL_PATH, "rb");
    if (journal) {
        btp_view_read_period(&app->journal, journal, &app->period);
        fclose(journal);
    } else {
        int error = errno;
        btp_view_clear(&app->journal);
        app->journal.status = error == ENOENT ? BTP_VIEW_MISSING : BTP_VIEW_IO_ERROR;
    }
}

static void reload(viewer *app)
{
    if (app->legacy) {
        btp_view_clear(&app->journal);
        btp_legacy_read(&app->lifetime, BTP_VIEW_RECORDS_PATH);
    } else {
        btp_legacy_view_clear(&app->lifetime);
        reload_journal(app);
    }
    sort_titles(app);
    app->cell = 0;
    app->detail = false;
    app->calendar_focus = false;
}

static const char *status_text(btp_view_status status)
{
    switch (status) {
    case BTP_VIEW_READY: return NULL;
    case BTP_VIEW_MISSING: return "No session journal found.";
    case BTP_VIEW_IO_ERROR: return "Could not finish reading the session journal.";
    case BTP_VIEW_SHORT_TAIL: return "Incomplete final record. Showing earlier records only.";
    case BTP_VIEW_BAD_RECORD: return "Damaged record. Showing earlier records only.";
    case BTP_VIEW_NEW_VERSION: return "Unsupported journal version. Showing earlier records only.";
    case BTP_VIEW_STATS_ERROR: return "Could not finish calculating totals. Showing earlier records only.";
    }
    return NULL;
}

static void button(int x, int y, int width, const char *label, bool active)
{
    vita2d_draw_rectangle(x, y, width, BUTTON_H, active ? SELECTED : PANEL);
    text(x + 10, y + 25, active ? ACCENT : INK, 0.90f, "%s", label);
}

static size_t title_count(const viewer *app)
{
    return app->legacy ? app->lifetime.count : app->journal.stats.title_count;
}

static void draw_row(int y, int right, bool selected)
{
    vita2d_draw_rectangle(LEFT, y, right - LEFT, ROW_HEIGHT - 3, selected ? SELECTED : PANEL);
    if (selected) vita2d_draw_rectangle(LEFT, y, 4, ROW_HEIGHT - 3, ACCENT);
}

static void draw_legacy(const viewer *app)
{
    const btp_legacy_view *view = &app->lifetime;
    text(LEFT, 129, INK, 1.12f, "Legacy lifetime playtime (undated)");
    text(LEFT, 155, MUTED, 0.96f, "May include play already in the journal. Totals are shown separately.");
    if (view->status == BTP_LEGACY_MISSING)
        text(LEFT, 181, MUTED, 0.96f, "No legacy records folder found.");
    else if (view->status != BTP_LEGACY_READY)
        text(LEFT, 181, WARNING, 0.96f, "Could not finish reading legacy totals. Showing usable records only.");
    else if (view->skipped)
        text(LEFT, 181, WARNING, 0.96f, "Skipped %zu unreadable or malformed records.", view->skipped);

    if (!view->count) {
        text(LEFT, 246, INK, 1.0f, "No legacy totals to display.");
        return;
    }
    text(LEFT + 12, 211, MUTED, 0.9f, "TITLE ID");
    text(LEFT + 360, 211, ACCENT, 0.9f, "LIFETIME PLAYTIME");
    size_t first = app->selected / ROWS * ROWS;
    for (size_t i = first; i < view->count && i - first < ROWS; ++i) {
        int y = ROW_TOP + (int)(i - first) * ROW_HEIGHT;
        const btp_legacy_title *title = &view->titles[i];
        char time[32];
        duration_seconds(time, title->seconds);
        draw_row(y, RIGHT, i == app->selected);
        text(LEFT + 12, y + 26, INK, 0.89f, "%s", title->title_id);
        text(LEFT + 360, y + 26, INK, 0.95f, "%s", time);
    }
    text(LEFT, 466, MUTED, 0.90f, "Title %zu of %zu   |   Up/Down to select",
        app->selected + 1, view->count);
}

static void draw_summary(const viewer *app)
{
    const btp_activity_totals *totals = &app->journal.stats.totals;
    btp_date start = btp_calendar_date(btp_calendar_day(app->period.range.from_unix_us));
    btp_date end = btp_calendar_date(btp_calendar_day(app->period.range.to_unix_us - 1));
    if (app->kind == BTP_PERIOD_ALL)
        text(LEFT, 129, INK, 1.12f, "All recorded play");
    else if (app->kind == BTP_PERIOD_YEAR)
        text(LEFT, 129, INK, 1.12f, "%u UTC", start.year);
    else if (app->kind == BTP_PERIOD_MONTH)
        text(LEFT, 129, INK, 1.12f, "%s %u UTC", months[start.month - 1], start.year);
    else if (app->kind == BTP_PERIOD_WEEK)
        text(LEFT, 129, INK, 1.12f, "%04u-%02u-%02u to %04u-%02u-%02u UTC",
            start.year, start.month, start.day, end.year, end.month, end.day);
    else
        text(LEFT, 129, INK, 1.12f, "%04u-%02u-%02u UTC", start.year, start.month, start.day);

    char time[32];
    duration(time, totals->playtime_us);
    text(LEFT, 155, MUTED, 0.96f, "%s played   |   %" PRIu64 " launches   |   %" PRIu64 " intervals",
        time, totals->launches, app->journal.records);
    const char *status = status_text(app->journal.status);
    if (status) text(LEFT, 181, WARNING, 0.96f, "%s", status);
}

static void rank_value(char out[32], const btp_activity_totals *totals, btp_activity_rank rank)
{
    uint64_t average;
    switch (rank) {
    case BTP_ACTIVITY_BY_LAUNCHES: snprintf(out, 32, "%" PRIu64, totals->launches); break;
    case BTP_ACTIVITY_BY_AVERAGE:
        if (btp_activity_average(totals, &average)) duration(out, average);
        else strcpy(out, "N/A");
        break;
    case BTP_ACTIVITY_BY_FIRST_PLAYED: timestamp(out, totals->first_played_unix_us); break;
    case BTP_ACTIVITY_BY_LAST_PLAYED: timestamp(out, totals->last_played_unix_us); break;
    default: duration(out, totals->playtime_us); break;
    }
}

static void draw_list(const viewer *app)
{
    const btp_activity_stats *stats = &app->journal.stats;
    if (!stats->title_count) {
        text(LEFT, 246, INK, 1.0f, "No completed play in this view.");
        if (app->kind == BTP_PERIOD_ALL && app->journal.status == BTP_VIEW_READY)
            text(LEFT, 274, MUTED, 0.90f, "Close or suspend a tracked game, then reload.");
        return;
    }
    btp_activity_rank rank = ranks[app->rank].rank;
    int right = app->period.bucket_count ? SPLIT : RIGHT;
    bool show_launches = !app->period.bucket_count && rank != BTP_ACTIVITY_BY_LAUNCHES;
    text(LEFT + 12, 211, MUTED, 0.9f, "TITLE ID");
    text(LEFT + 286, 211, ACCENT, 0.9f, "%s",
        rank == BTP_ACTIVITY_BY_TITLE_ID ? "Playtime" : ranks[app->rank].label);
    if (show_launches) text(726, 211, MUTED, 0.9f, "Launches");
    size_t first = app->selected / ROWS * ROWS;
    for (size_t row = 0; row < ROWS && first + row < stats->title_count; ++row) {
        size_t i = first + row;
        int y = ROW_TOP + (int)row * ROW_HEIGHT;
        const btp_activity_title *title = &stats->titles[i];
        char id[BTP_TITLE_ID_CAPACITY], value[32];
        display_id(id, title->title_id);
        rank_value(value, &title->totals, rank);
        bool selected = i == app->selected && !app->calendar_focus;
        draw_row(y, right, selected);
        text(LEFT + 12, y + 26, INK, 0.89f, "%s", id);
        text(LEFT + 286, y + 26, INK, 0.95f, "%s", value);
        if (show_launches) text(726, y + 26, INK, 0.95f, "%" PRIu64, title->totals.launches);
    }
    if (!app->calendar_focus)
        text(LEFT, 466, MUTED, 0.90f, "Title %zu of %zu   |   Up/Down to select, X to open",
            app->selected + 1, stats->title_count);
}

static int grid_columns(const viewer *app)
{
    return app->kind == BTP_PERIOD_YEAR ? 3 : 7;
}

static int grid_offset(const viewer *app)
{
    return app->kind == BTP_PERIOD_YEAR ? 0 :
        (int)btp_calendar_weekday(btp_calendar_day(app->period.range.from_unix_us));
}

static void draw_calendar(const viewer *app)
{
    int columns = grid_columns(app), width = (RIGHT - GRID_X) / columns;
    int offset = grid_offset(app);
    uint64_t peak = 0;
    for (size_t i = 0; i < app->period.bucket_count; ++i)
        if (app->journal.buckets[i].playtime_us > peak) peak = app->journal.buckets[i].playtime_us;

    if (columns == 7) {
        for (int col = 0; col < columns; ++col)
            text(GRID_X + col * width + 6, 208, MUTED, 0.83f, "%s", weekdays[col]);
    } else {
        text(GRID_X, 208, MUTED, 0.90f, "PLAYTIME BY MONTH");
    }
    for (size_t i = 0; i < app->period.bucket_count; ++i) {
        int slot = (int)i + offset;
        int x = GRID_X + slot % columns * width;
        int y = GRID_Y + slot / columns * GRID_H;
        bool active = app->journal.buckets[i].has_play;
        bool focused = app->calendar_focus && i == app->cell;
        uint32_t day = btp_calendar_day(app->period.buckets[i]);
        btp_date date = btp_calendar_date(day);
        vita2d_draw_rectangle(x, y, width - 3, GRID_H - 3, focused ? SELECTED : PANEL);
        if (focused) vita2d_draw_rectangle(x, y, width - 3, 2, INK);
        if (active) {
            float fraction = peak ? (float)app->journal.buckets[i].playtime_us / (float)peak : 0;
            vita2d_draw_rectangle(x + 4, y + GRID_H - 9, 3 + fraction * (width - 14), 3, ACCENT);
        }
        unsigned color = active || focused ? INK : MUTED;
        if (app->kind == BTP_PERIOD_YEAR)
            text(x + 8, y + 22, color, 0.90f, "%s", months[date.month - 1]);
        else
            text(x + 8, y + 22, color, 0.90f, "%u", date.day);
    }
    if (app->calendar_focus) {
        char time[32];
        duration(time, app->journal.buckets[app->cell].playtime_us);
        text(GRID_X, 466, MUTED, 0.9f, "%s played   |   D-pad to move, X to open", time);
    } else {
        text(GRID_X, 466, MUTED, 0.9f, "Tap a date or press Select to browse");
    }
}

static void draw_detail(const viewer *app)
{
    const btp_activity_title *title = &app->journal.stats.titles[app->selected];
    const btp_activity_totals *totals = &title->totals;
    const btp_view_history *history = btp_view_title_history(&app->journal, title->title_id);
    char id[BTP_TITLE_ID_CAPACITY], time[32], average[32], first[32], last[32];
    display_id(id, title->title_id);
    duration(time, totals->playtime_us);
    rank_value(average, totals, BTP_ACTIVITY_BY_AVERAGE);
    timestamp(first, totals->first_played_unix_us);
    timestamp(last, totals->last_played_unix_us);

    vita2d_draw_rectangle(LEFT, 194, RIGHT - LEFT, 114, PANEL);
    text(50, 223, ACCENT, 1.15f, "%s", id);
    text(50, 248, INK, 1.0f, "Playtime   %s", time);
    text(50, 271, INK, 1.0f, "Launches   %" PRIu64, totals->launches);
    text(50, 294, INK, 1.0f, "Average per launch   %s", average);
    text(480, 248, INK, 1.0f, "First played   %s UTC", first);
    text(480, 271, INK, 1.0f, "Last played   %s UTC", last);
    if (!history) return;
    text(480, 294, INK, 1.0f, "Overlapping intervals   %" PRIu64, history->intervals);
    text(LEFT, 332, MUTED, 0.90f, "RECENT INTERVALS IN THIS PERIOD (UTC)");
    for (size_t i = 0; i < BTP_VIEW_RECENT && i < history->intervals; ++i) {
        const btp_play_interval *interval = &history->recent[i];
        timestamp(first, interval->start_unix_us);
        duration(time, interval->duration_us);
        int y = 338 + (int)i * 34;
        vita2d_draw_rectangle(LEFT, y, RIGHT - LEFT, 31, PANEL);
        text(50, y + 22, INK, 0.95f, "%s", first);
        text(480, y + 22, INK, 0.95f, "%s", time);
        text(730, y + 22, MUTED, 0.95f, "%s", interval->started_by_launch ? "Launch" : "No launch");
    }
}

static int active_tab(const viewer *app)
{
    return app->legacy ? LEGACY_TAB : (int)app->kind;
}

static bool uses_period_navigation(const viewer *app)
{
    return !app->legacy && app->kind != BTP_PERIOD_ALL;
}

static void draw(const viewer *app)
{
    vita2d_start_drawing();
    vita2d_clear_screen();
    vita2d_draw_rectangle(0, 0, WIDTH, 5, ACCENT);
    text(LEFT, 43, INK, 1.5f, "BetterTrackPlug Activity Log");
    if (!app->detail && !app->calendar_focus)
        text(590, 43, MUTED, 0.90f, "Left/Right or tap to change view");
    for (int i = 0; i < TAB_COUNT; ++i)
        button(LEFT + i * TAB_STEP, TAB_Y, TAB_STEP - 5, tab_labels[i], i == active_tab(app));
    if (!app->detail && uses_period_navigation(app)) {
        button(PREV_X, TAB_Y, PERIOD_BUTTON_W, "L  Prev", false);
        button(NEXT_X, TAB_Y, PERIOD_BUTTON_W, "R  Next", false);
        button(TODAY_X, TAB_Y, RIGHT - TODAY_X, "O  Today", false);
    }
    if (!app->legacy) draw_summary(app);
    if (app->detail) {
        draw_detail(app);
        button(LEFT, FOOT_Y, 130, "O  Back", false);
    } else {
        if (app->legacy) draw_legacy(app);
        else {
            draw_list(app);
            if (app->period.bucket_count) draw_calendar(app);
        }
        char label[64];
        const char *sort_label = app->legacy ? (app->legacy_by_id ? "Title ID" : "Playtime") :
            ranks[app->rank].label;
        snprintf(label, sizeof(label), "Square  Sort: %s", sort_label);
        button(LEFT, FOOT_Y, 254, label, false);
        if (title_count(app) > ROWS) {
            button(300, FOOT_Y, 106, uses_period_navigation(app) ? "Page <" : "L  Page", false);
            button(416, FOOT_Y, 106, uses_period_navigation(app) ? "Page >" : "R  Page", false);
        }
    }
    button(750, FOOT_Y, 174, "Triangle  Reload", false);
    vita2d_end_drawing();
    vita2d_swap_buffers();
}

static void select_tab(viewer *app, int tab)
{
    if (active_tab(app) != tab) {
        app->legacy = tab == LEGACY_TAB;
        if (!app->legacy) app->kind = (btp_period_kind)tab;
        reload(app);
    }
}

static void page_titles(viewer *app, bool next)
{
    app->calendar_focus = false;
    size_t first = app->selected / ROWS * ROWS;
    if (next && first + ROWS < title_count(app)) app->selected = first + ROWS;
    else if (!next && first >= ROWS) app->selected = first - ROWS;
}

static void move_period(viewer *app, bool next)
{
    uint32_t day = btp_calendar_move(app->day, app->kind, next ? 1 : -1);
    if (app->day != day) {
        app->day = day;
        reload(app);
    }
}

static void open_cell(viewer *app, size_t cell)
{
    app->day = btp_calendar_day(app->period.buckets[cell]);
    select_tab(app, app->kind == BTP_PERIOD_YEAR ? BTP_PERIOD_MONTH : BTP_PERIOD_DAY);
}

static void press(viewer *app, unsigned key)
{
    if (key & SCE_CTRL_TRIANGLE) {
        reload(app);
    } else if (app->detail) {
        if (key & SCE_CTRL_CIRCLE) app->detail = false;
    } else if (key & SCE_CTRL_CIRCLE) {
        if (uses_period_navigation(app) && today(&app->day)) reload(app);
    } else if (key & SCE_CTRL_SQUARE) {
        if (app->legacy) app->legacy_by_id = !app->legacy_by_id;
        else app->rank = (app->rank + 1) % (sizeof(ranks) / sizeof(*ranks));
        app->calendar_focus = false;
        sort_titles(app);
    } else if (key & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER)) {
        bool next = (key & SCE_CTRL_LTRIGGER) == 0;
        if (uses_period_navigation(app)) move_period(app, next);
        else page_titles(app, next);
    } else if ((key & SCE_CTRL_SELECT) && !app->legacy && app->period.bucket_count) {
        app->calendar_focus = !app->calendar_focus;
    } else if (app->calendar_focus) {
        int cell = (int)app->cell;
        if (key & SCE_CTRL_LEFT) --cell;
        else if (key & SCE_CTRL_RIGHT) ++cell;
        else if (key & SCE_CTRL_UP) cell -= grid_columns(app);
        else if (key & SCE_CTRL_DOWN) cell += grid_columns(app);
        else if (key & SCE_CTRL_CROSS) {
            open_cell(app, app->cell);
            return;
        }
        if (cell >= 0 && (size_t)cell < app->period.bucket_count) app->cell = (size_t)cell;
    } else if (key & SCE_CTRL_LEFT) {
        select_tab(app, (active_tab(app) + TAB_COUNT - 1) % TAB_COUNT);
    } else if (key & SCE_CTRL_RIGHT) {
        select_tab(app, (active_tab(app) + 1) % TAB_COUNT);
    } else if ((key & SCE_CTRL_UP) && app->selected > 0) {
        --app->selected;
    } else if ((key & SCE_CTRL_DOWN) && app->selected + 1 < title_count(app)) {
        ++app->selected;
    } else if ((key & SCE_CTRL_CROSS) && !app->legacy && title_count(app)) {
        app->detail = true;
    }
}

static void tap(viewer *app, int x, int y)
{
    if (y >= FOOT_Y && y < FOOT_Y + BUTTON_H) {
        if (x >= 750 && x < RIGHT) press(app, SCE_CTRL_TRIANGLE);
        else if (app->detail && x >= LEFT && x < LEFT + 130) press(app, SCE_CTRL_CIRCLE);
        else if (!app->detail && x >= LEFT && x < LEFT + 254) press(app, SCE_CTRL_SQUARE);
        else if (!app->detail && title_count(app) > ROWS) {
            if (x >= 300 && x < 406) page_titles(app, false);
            else if (x >= 416 && x < 522) page_titles(app, true);
        }
    } else if (y >= TAB_Y && y < TAB_Y + BUTTON_H && x >= LEFT && x < RIGHT) {
        int tab = (x - LEFT) / TAB_STEP;
        if (tab < TAB_COUNT && (x - LEFT) % TAB_STEP < TAB_STEP - 5) {
            if (app->detail) app->detail = false;
            select_tab(app, tab);
        } else if (!app->detail && uses_period_navigation(app)) {
            if (x >= PREV_X && x < PREV_X + PERIOD_BUTTON_W) move_period(app, false);
            else if (x >= NEXT_X && x < NEXT_X + PERIOD_BUTTON_W) move_period(app, true);
            else if (x >= TODAY_X) press(app, SCE_CTRL_CIRCLE);
        }
    } else if (!app->detail) {
        size_t buckets = app->legacy ? 0 : app->period.bucket_count;
        int list_right = buckets ? SPLIT : RIGHT;
        if (x >= LEFT && x < list_right && y >= ROW_TOP && y < ROW_TOP + ROWS * ROW_HEIGHT &&
            (y - ROW_TOP) % ROW_HEIGHT < ROW_HEIGHT - 3) {
            size_t i = app->selected / ROWS * ROWS + (size_t)(y - ROW_TOP) / ROW_HEIGHT;
            if (i < title_count(app)) {
                app->selected = i;
                app->calendar_focus = false;
                app->detail = !app->legacy;
            }
        } else if (buckets && x >= GRID_X && x < RIGHT &&
            y >= GRID_Y && y < GRID_Y + 6 * GRID_H) {
            int columns = grid_columns(app), width = (RIGHT - GRID_X) / columns;
            int col = (x - GRID_X) / width, row = (y - GRID_Y) / GRID_H;
            int cell = row * columns + col - grid_offset(app);
            if (col < columns && (x - GRID_X) % width < width - 3 && (y - GRID_Y) % GRID_H < GRID_H - 3 &&
                cell >= 0 && (size_t)cell < app->period.bucket_count)
                open_cell(app, (size_t)cell);
        }
    }
}

int main(void)
{
    if (vita2d_init() < 0) return 1;
    font = vita2d_load_default_pgf();
    if (!font) {
        vita2d_fini();
        return 1;
    }
    vita2d_set_clear_color(COLOR(16, 26, 38));
    vita2d_set_vblank_wait(1);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    SceTouchPanelInfo panel;
    bool touch_enabled = sceTouchGetPanelInfo(SCE_TOUCH_PORT_FRONT, &panel) >= 0 &&
        panel.maxDispX > panel.minDispX && panel.maxDispY > panel.minDispY;

    viewer app = {0};
    if (today(&app.day)) app.kind = BTP_PERIOD_MONTH;
    reload(&app);
    unsigned previous = 0;
    bool touched = false;
    for (;;) {
        SceCtrlData pad;
        if (sceCtrlPeekBufferPositive(0, &pad, 1) > 0) {
            unsigned pressed = pad.buttons & ~previous;
            if (pressed & SCE_CTRL_START) break;
            press(&app, pressed);
            previous = pad.buttons;
        }
        SceTouchData touch;
        if (touch_enabled && sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) > 0) {
            if (touch.reportNum && !touched && touch.report[0].x >= panel.minDispX &&
                touch.report[0].x <= panel.maxDispX && touch.report[0].y >= panel.minDispY &&
                touch.report[0].y <= panel.maxDispY) {
                int x = (touch.report[0].x - panel.minDispX) * WIDTH / (panel.maxDispX - panel.minDispX + 1);
                int y = (touch.report[0].y - panel.minDispY) * HEIGHT / (panel.maxDispY - panel.minDispY + 1);
                tap(&app, x, y);
            }
            touched = touch.reportNum != 0;
        }
        draw(&app);
    }
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_STOP);
    btp_view_clear(&app.journal);
    btp_legacy_view_clear(&app.lifetime);
    vita2d_wait_rendering_done();
    vita2d_free_pgf(font);
    vita2d_fini();
    sceKernelExitProcess(0);
    return 0;
}
