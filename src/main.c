#include <stdio.h>
#include <string.h>
#include <taihen.h>
#include <psp2/rtc.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/kernel/iofilemgr.h>

#include "session_journal.h"

#define SECOND 1000000
#define RTC_UNIX_EPOCH_US UINT64_C(62135596800000000)
#define ROOT "ux0:/data/TrackPlug"
#define JOURNAL_PATH ROOT "/sessions.bin"
#define NATIVE_SLOTS 8

/* The historical DolceSDK ships the driver stubs but no kernel RTC header. */
extern int ksceRtcGetCurrentTick(SceRtcTick *tick);
extern SceULong64 ksceRtcGetAccumulativeTime(void);

/* Processmgr notifications used by the original hook. */
enum { PROC_LAUNCH = 1, PROC_EXIT = 3, PROC_SUSPEND = 4, PROC_RESUME = 5 };

typedef struct {
    btp_session_history history;
    bool dated;
} tracked_title;

typedef struct {
    SceUID pid;
    tracked_title title;
} native_process;

static native_process native[NATIVE_SLOTS];
static tracked_title psp_game;
static SceUID adrenaline_pid;
static bool adrenaline_foreground;
static bool stopping;
static SceUID state_lock, poll_thread = -1, event_hook;
static tai_hook_ref_t event_handler_ref;

/* Layout shared by Adrenaline; the original plugin polls this snapshot. */
typedef struct {
    int savestate_mode;
    int num;
    unsigned int sp;
    unsigned int ra;
    int pops_mode;
    int draw_psp_screen_in_pops;
    char title[128];
    char titleid[12];
    char filename[256];
    int psp_cmd;
    int vita_cmd;
    int psp_response;
    int vita_response;
} SceAdrenaline;

static bool valid_title_id(const char *id, size_t capacity)
{
    for (size_t i = 0; i < capacity; ++i) {
        char c = id[i];
        if (!c) return i != 0;
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return false;
    }
    return false;
}

static bool valid_record_at(SceUID fd, SceOff offset)
{
    uint8_t bytes[BTP_JOURNAL_RECORD_SIZE];
    btp_play_interval interval;
    return ksceIoLseek(fd, offset, SCE_SEEK_SET) == offset &&
        ksceIoRead(fd, bytes, sizeof(bytes)) == sizeof(bytes) &&
        btp_journal_decode(bytes, sizeof(bytes), &interval) == BTP_JOURNAL_OK;
}

/* Serialized with the event state and the Adrenaline poller. Never truncate. */
static void append_interval(const btp_play_interval *interval)
{
    uint8_t bytes[BTP_JOURNAL_RECORD_SIZE];
    if (!btp_journal_encode(interval, bytes, sizeof(bytes))) return;

    SceUID fd = ksceIoOpen(JOURNAL_PATH, SCE_O_RDWR | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd < 0) return;
    SceOff end = ksceIoLseek(fd, 0, SCE_SEEK_END);
    /* Check record alignment and both ends without scanning history in the hook. */
    if (end >= 0 && end % BTP_JOURNAL_RECORD_SIZE == 0 &&
        (end == 0 || (valid_record_at(fd, 0) &&
         (end == BTP_JOURNAL_RECORD_SIZE || valid_record_at(fd, end - BTP_JOURNAL_RECORD_SIZE)))) &&
        ksceIoLseek(fd, end, SCE_SEEK_SET) == end) {
        size_t written = 0;
        while (written < sizeof(bytes)) {
            SceSSize count = ksceIoWrite(fd, bytes + written, sizeof(bytes) - written);
            if (count <= 0 || (size_t)count > sizeof(bytes) - written) break;
            written += (size_t)count;
        }
    }
    ksceIoClose(fd);
}

static void add_lifetime_playtime(const btp_play_interval *interval)
{
    char path[128];
    snprintf(path, sizeof(path), ROOT "/Records/%s.bin", interval->title_id);
    SceUID fd = ksceIoOpen(path, SCE_O_RDWR | SCE_O_CREAT, 0666);
    if (fd < 0) return;
    uint64_t total = 0;
    SceSSize count = ksceIoRead(fd, &total, sizeof(total));
    /* The Lua app reads the low four bytes; keep writing the eight-byte file. */
    if ((count == 0 || count == 4 || count == sizeof(total)) &&
        ksceIoLseek(fd, 0, SCE_SEEK_SET) == 0) {
        uint64_t seconds = interval->duration_us / SECOND;
        total += seconds;
        ksceIoWrite(fd, &total, sizeof(total));
    }
    ksceIoClose(fd);
}

static void title_event(tracked_title *title, btp_session_event event,
    const char *id, uint64_t monotonic_us)
{
    btp_session_time time = { .monotonic_us = monotonic_us };
    btp_play_interval interval;
    bool dated = false;
    if (event == BTP_LAUNCH || event == BTP_RESUME) {
        SceRtcTick tick;
        if (ksceRtcGetCurrentTick(&tick) == 0 && tick.tick >= RTC_UNIX_EPOCH_US) {
            time.unix_us = tick.tick - RTC_UNIX_EPOCH_US;
            dated = true;
        }
    }

    switch (btp_session_apply(&title->history, event, id, time, &interval)) {
        case BTP_HISTORY_UPDATED:
            title->dated = dated;
            break;
        case BTP_HISTORY_INTERVAL:
            if (title->dated) append_interval(&interval);
            title->dated = false;
            add_lifetime_playtime(&interval);
            break;
        case BTP_HISTORY_INVALID:
            /* Drop an unrepresentable interval rather than keeping a stale title. */
            *title = (tracked_title){0};
            break;
        case BTP_HISTORY_IGNORED:
            break;
    }
}

static void save_psp_title(const char *id, const char *name)
{
    char path[128];
    snprintf(path, sizeof(path), ROOT "/Assets/%s", id);
    ksceIoMkdir(path, 6);
    snprintf(path, sizeof(path), ROOT "/Assets/%s/title.txt", id);
    SceUID fd = ksceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return;
    ksceIoWrite(fd, name, strlen(name));
    ksceIoClose(fd);
}

static void check_adrenaline(void)
{
    SceAdrenaline snapshot;
    if (ksceKernelMemcpyUserToKernelForPid(adrenaline_pid, &snapshot,
            (uintptr_t)0x73CDE000, sizeof(snapshot)) < 0) return;

    const char *current = psp_game.history.title_id;
    uint64_t now = ksceRtcGetAccumulativeTime();
    if (!snapshot.title[0] || !strncmp(snapshot.title, "XMB", 3)) {
        if (*current) title_event(&psp_game, BTP_EXIT, current, now);
        return;
    }
    if (!valid_title_id(snapshot.titleid, sizeof(snapshot.titleid))) return;

    if (strcmp(current, snapshot.titleid) == 0) {
        if (!psp_game.history.playing)
            title_event(&psp_game, BTP_RESUME, current, now);
    } else {
        if (*current) title_event(&psp_game, BTP_EXIT, current, now);
        title_event(&psp_game, BTP_LAUNCH, snapshot.titleid, now);
        snapshot.title[sizeof(snapshot.title) - 1] = '\0';
        save_psp_title(snapshot.titleid, snapshot.title);
    }
}

static int adrenaline_checker(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    for (;;) {
        if (ksceKernelLockMutex(state_lock, 1, NULL) == 0) {
            bool stop = stopping;
            if (!stop && adrenaline_foreground) check_adrenaline();
            ksceKernelUnlockMutex(state_lock, 1);
            if (stop) return 0;
        }
        ksceKernelDelayThread(SECOND);
    }
}

static void process_event(SceUID pid, btp_session_event event)
{
    if (pid == adrenaline_pid) {
        if (event == BTP_RESUME) {
            adrenaline_foreground = true;
        } else if (event == BTP_SUSPEND || event == BTP_EXIT) {
            adrenaline_foreground = false;
            if (psp_game.history.title_id[0])
                title_event(&psp_game, event, psp_game.history.title_id, ksceRtcGetAccumulativeTime());
            if (event == BTP_EXIT) adrenaline_pid = 0;
        }
        return;
    }

    native_process *free_slot = NULL;
    for (size_t i = 0; i < NATIVE_SLOTS; ++i) {
        if (native[i].pid == pid) {
            title_event(&native[i].title, event, native[i].title.history.title_id,
                ksceRtcGetAccumulativeTime());
            if (!native[i].title.history.title_id[0]) native[i].pid = 0;
            return;
        }
        if (!native[i].pid && !free_slot) free_slot = &native[i];
    }
    if (event != BTP_LAUNCH) return;

    char id[BTP_TITLE_ID_CAPACITY] = {0};
    if (ksceKernelGetProcessTitleId(pid, id, sizeof(id)) < 0 ||
        !valid_title_id(id, sizeof(id)) || !strncmp(id, "main", 4) ||
        !strncmp(id, "NPXS", 4)) return;
    if (strcmp(id, "PSPEMUCFW") == 0) {
        if (!adrenaline_pid) {
            adrenaline_pid = pid;
            adrenaline_foreground = true;
        }
    } else if (free_slot) {
        free_slot->pid = pid;
        free_slot->title = (tracked_title){0};
        title_event(&free_slot->title, event, id, ksceRtcGetAccumulativeTime());
    }
}

static int event_handler(int pid, int ev, int a3, int a4, int *a5, int a6)
{
    btp_session_event event;
    switch (ev) {
        case PROC_LAUNCH: event = BTP_LAUNCH; break;
        case PROC_RESUME: event = BTP_RESUME; break;
        case PROC_SUSPEND: event = BTP_SUSPEND; break;
        case PROC_EXIT: event = BTP_EXIT; break;
        default: goto forward;
    }
    if (pid > 0 && ksceKernelLockMutex(state_lock, 1, NULL) == 0) {
        if (!stopping) process_event(pid, event);
        ksceKernelUnlockMutex(state_lock, 1);
    }
forward:
    return TAI_CONTINUE(int, event_handler_ref, pid, ev, a3, a4, a5, a6);
}

int module_start(SceSize args, void *argp);

int _start(SceSize args, void *argp) __attribute__((weak, alias("module_start")));
int module_start(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    ksceIoMkdir(ROOT, 6);
    ksceIoMkdir(ROOT "/Assets", 6);
    ksceIoMkdir(ROOT "/Records", 6);
    state_lock = ksceKernelCreateMutex("BetterTrackPlugState", 0, 0, NULL);
    if (state_lock < 0) return SCE_KERNEL_START_FAILED;

    event_hook = taiHookFunctionImportForKernel(KERNEL_PID, &event_handler_ref,
        "SceProcessmgr", TAI_ANY_LIBRARY, 0x414CC813, event_handler);
    if (event_hook < 0) {
        ksceKernelDeleteMutex(state_lock);
        return SCE_KERNEL_START_FAILED;
    }
    poll_thread = ksceKernelCreateThread("AdrenalineChecker", adrenaline_checker,
        0x10000100, 0x1000, 0, 0, NULL);
    if (poll_thread >= 0 && ksceKernelStartThread(poll_thread, 0, NULL) < 0) {
        ksceKernelDeleteThread(poll_thread);
        poll_thread = -1;
    }

    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    if (event_hook >= 0 && taiHookReleaseForKernel(event_hook, event_handler_ref) < 0)
        return SCE_KERNEL_STOP_FAIL;
    event_hook = -1;
    if (ksceKernelLockMutex(state_lock, 1, NULL) < 0) return SCE_KERNEL_STOP_FAIL;
    stopping = true;
    ksceKernelUnlockMutex(state_lock, 1);
    if (poll_thread >= 0) {
        if (ksceKernelWaitThreadEnd(poll_thread, NULL, NULL) < 0) return SCE_KERNEL_STOP_FAIL;
        ksceKernelDeleteThread(poll_thread);
        poll_thread = -1;
    }
    ksceKernelDeleteMutex(state_lock);
    return SCE_KERNEL_STOP_SUCCESS;
}
