#include "journal_view.h"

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

enum { WIDTH = 960, HEIGHT = 544, ROW_TOP = 169, ROW_HEIGHT = 43, ROWS = 6 };

typedef struct {
    btp_journal_view journal;
    size_t selected;
    bool by_launches;
    bool detail;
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

static void duration(char out[32], uint64_t us)
{
    uint64_t s = us / US_PER_SEC;
    if (us && !s)
        snprintf(out, 32, "<1s");
    else if (s < 3600)
        snprintf(out, 32, "%" PRIu64 "m %02" PRIu64 "s", s / 60, s % 60);
    else
        snprintf(out, 32, "%" PRIu64 "h %02" PRIu64 "m", s / 3600, s / 60 % 60);
}

static void timestamp(char out[32], uint64_t us)
{
    SceDateTime date;
    uint64_t seconds = us / US_PER_SEC;
    if (seconds > UINT64_C(253402300799) || sceRtcSetTime64_t(&date, seconds) < 0) {
        snprintf(out, 32, "Out of range");
        return;
    }
    snprintf(out, 32, "%04d-%02d-%02d %02d:%02d", date.year, date.month,
        date.day, date.hour, date.minute);
}

static void reload(viewer *app)
{
    FILE *journal = fopen(BTP_VIEW_JOURNAL_PATH, "rb");
    if (journal) {
        btp_view_read(&app->journal, journal);
        fclose(journal);
        btp_view_sort(&app->journal, app->by_launches);
    } else {
        int error = errno;
        btp_view_clear(&app->journal);
        app->journal.status = error == ENOENT ? BTP_VIEW_MISSING : BTP_VIEW_IO_ERROR;
    }
    app->selected = 0;
    app->detail = false;
}

static const char *status_text(btp_view_status status)
{
    switch (status) {
    case BTP_VIEW_READY: return NULL;
    case BTP_VIEW_MISSING: return "No session journal found.";
    case BTP_VIEW_IO_ERROR: return "Could not read the session journal.";
    case BTP_VIEW_SHORT_TAIL: return "Incomplete final record. Showing earlier records only.";
    case BTP_VIEW_BAD_RECORD: return "Damaged record. Showing earlier records only.";
    case BTP_VIEW_NEW_VERSION: return "Unsupported journal version. Showing earlier records only.";
    case BTP_VIEW_NO_MEMORY: return "Not enough memory. Showing earlier records only.";
    }
    return NULL;
}

static void button(int x, int y, int width, const char *label)
{
    vita2d_draw_rectangle(x, y, width, 40, PANEL);
    text(x + 12, y + 26, INK, 0.95f, "%s", label);
}

static void draw_list(const viewer *app)
{
    const btp_journal_view *journal = &app->journal;
    if (!journal->count) {
        text(36, 211, INK, 1.3f, "No completed play intervals to display.");
        if (journal->status == BTP_VIEW_READY || journal->status == BTP_VIEW_MISSING)
            text(36, 247, MUTED, 1.0f, "Run a tracked game, then close or suspend it and reload.");
        text(36, 280, MUTED, 1.0f, "%s", BTP_VIEW_JOURNAL_PATH);
        return;
    }

    text(50, 153, MUTED, 0.9f, "TITLE ID");
    text(565, 153, app->by_launches ? MUTED : ACCENT, 0.9f, "PLAYTIME");
    text(802, 153, app->by_launches ? ACCENT : MUTED, 0.9f, "LAUNCHES");
    size_t first = app->selected / ROWS * ROWS;
    for (size_t row = 0; row < ROWS && first + row < journal->count; ++row) {
        size_t i = first + row;
        int y = ROW_TOP + (int)row * ROW_HEIGHT;
        const btp_view_title *title = &journal->titles[i];
        char id[BTP_TITLE_ID_CAPACITY], time[32];
        display_id(id, title->title_id);
        duration(time, title->playtime_us);
        vita2d_draw_rectangle(36, y, 888, ROW_HEIGHT - 3, i == app->selected ? SELECTED : PANEL);
        if (i == app->selected)
            vita2d_draw_rectangle(36, y, 4, ROW_HEIGHT - 3, ACCENT);
        text(50, y + 27, INK, 1.08f, "%s", id);
        text(565, y + 27, INK, 1.08f, "%s", time);
        text(802, y + 27, INK, 1.08f, "%" PRIu64, title->launches);
    }
    text(36, 460, MUTED, 0.9f, "Title %zu of %zu   |   X or tap a row for details",
        app->selected + 1, journal->count);
}

static void draw_detail(const btp_view_title *title)
{
    char id[BTP_TITLE_ID_CAPACITY], time[32], average[32], first[32], last[32];
    display_id(id, title->title_id);
    duration(time, title->playtime_us);
    if (title->launches)
        duration(average, title->playtime_us / title->launches);
    else
        strcpy(average, "N/A");
    timestamp(first, title->first_us);
    timestamp(last, title->last_us);

    vita2d_draw_rectangle(36, 135, 888, 140, PANEL);
    text(50, 168, ACCENT, 1.24f, "%s", id);
    text(50, 200, INK, 1.05f, "Playtime   %s", time);
    text(50, 227, INK, 1.05f, "Launches   %" PRIu64, title->launches);
    text(50, 254, INK, 1.05f, "Average per launch   %s", average);
    text(480, 200, INK, 1.05f, "First played   %s UTC", first);
    text(480, 227, INK, 1.05f, "Last played   %s UTC", last);
    text(480, 254, INK, 1.05f, "Completed intervals   %" PRIu64, title->intervals);

    text(36, 306, MUTED, 0.95f, "LAST RECORDED INTERVALS (UTC)");
    for (size_t i = 0; i < BTP_VIEW_RECENT && i < title->intervals; ++i) {
        const btp_play_interval *interval = &title->recent[i];
        timestamp(first, interval->start_unix_us);
        duration(time, interval->duration_us);
        int y = 313 + (int)i * 36;
        vita2d_draw_rectangle(36, y, 888, 33, PANEL);
        text(50, y + 23, INK, 1.0f, "%s", first);
        text(480, y + 23, INK, 1.0f, "%s", time);
        text(730, y + 23, MUTED, 1.0f, "%s", interval->started_by_launch ? "Launch" : "Resume");
    }
}

static void draw(const viewer *app)
{
    vita2d_start_drawing();
    vita2d_clear_screen();
    vita2d_draw_rectangle(0, 0, WIDTH, 5, ACCENT);
    text(36, 52, INK, 1.7f, "BetterTrackPlug Viewer");
    text(36, 83, MUTED, 1.0f, "All recorded play  |  %" PRIu64 " completed intervals", app->journal.records);
    const char *status = status_text(app->journal.status);
    if (status)
        text(36, 114, WARNING, 1.0f, "%s", status);

    if (app->detail) {
        draw_detail(&app->journal.titles[app->selected]);
        button(36, 484, 130, "O  Back");
    } else {
        draw_list(app);
        button(36, 484, 105, "L  Prev");
        button(153, 484, 105, "R  Next");
        button(271, 484, 260, app->by_launches ? "Square  Sort: Launches" : "Square  Sort: Playtime");
    }
    button(750, 484, 174, "Triangle  Reload");
    vita2d_end_drawing();
    vita2d_swap_buffers();
}

static void turn_page(viewer *app, bool next)
{
    size_t first = app->selected / ROWS * ROWS;
    if (next && first + ROWS < app->journal.count)
        app->selected = first + ROWS;
    else if (!next && first >= ROWS)
        app->selected = first - ROWS;
}

static void press(viewer *app, unsigned key)
{
    if (key & SCE_CTRL_TRIANGLE) {
        reload(app);
        return;
    }
    if (app->detail) {
        if (key & SCE_CTRL_CIRCLE)
            app->detail = false;
        return;
    }
    if (key & SCE_CTRL_SQUARE) {
        app->by_launches = !app->by_launches;
        btp_view_sort(&app->journal, app->by_launches);
        app->selected = 0;
    } else if ((key & SCE_CTRL_UP) && app->selected > 0) {
        --app->selected;
    } else if ((key & SCE_CTRL_DOWN) && app->selected + 1 < app->journal.count) {
        ++app->selected;
    } else if (key & SCE_CTRL_LTRIGGER) {
        turn_page(app, false);
    } else if (key & SCE_CTRL_RTRIGGER) {
        turn_page(app, true);
    } else if ((key & SCE_CTRL_CROSS) && app->journal.count) {
        app->detail = true;
    }
}

static void tap(viewer *app, int x, int y)
{
    if (y >= 484 && y < 524) {
        if (x >= 750 && x < 924)
            press(app, SCE_CTRL_TRIANGLE);
        else if (app->detail && x >= 36 && x < 166)
            press(app, SCE_CTRL_CIRCLE);
        else if (!app->detail && x >= 36 && x < 141)
            press(app, SCE_CTRL_LTRIGGER);
        else if (!app->detail && x >= 153 && x < 258)
            press(app, SCE_CTRL_RTRIGGER);
        else if (!app->detail && x >= 271 && x < 531)
            press(app, SCE_CTRL_SQUARE);
    } else if (!app->detail && x >= 36 && x < 924 && y >= ROW_TOP && y < ROW_TOP + ROWS * ROW_HEIGHT) {
        size_t i = app->selected / ROWS * ROWS + (size_t)(y - ROW_TOP) / ROW_HEIGHT;
        if (i < app->journal.count) {
            app->selected = i;
            app->detail = true;
        }
    }
}

int main(void)
{
    if (vita2d_init() < 0)
        return 1;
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
    reload(&app);
    unsigned previous = 0;
    bool touched = false;
    for (;;) {
        SceCtrlData pad;
        if (sceCtrlPeekBufferPositive(0, &pad, 1) > 0) {
            unsigned pressed = pad.buttons & ~previous;
            if (pressed & SCE_CTRL_START)
                break;
            press(&app, pressed);
            previous = pad.buttons;
        }
        SceTouchData touch;
        if (touch_enabled && sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) > 0) {
            if (touch.reportNum && !touched) {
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
    vita2d_wait_rendering_done();
    vita2d_free_pgf(font);
    vita2d_fini();
    sceKernelExitProcess(0);
    return 0;
}
