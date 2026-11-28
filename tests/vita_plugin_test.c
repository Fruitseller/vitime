#define _POSIX_C_SOURCE 200809L
#include "vita_stubs.h"
#include "session_journal.h"

#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define JOURNAL "sessions.bin"
#define EPOCH UINT64_C(62135596800000000)
#define START UINT64_C(1735689600000000)

int module_start(SceSize args, void *argp);
int module_stop(SceSize args, void *argp);
static int (*hook)(int, int, int, int, int *, int);
static int (*poller)(SceSize, void *);
static jmp_buf poll_return;
static const char *psp_title;
static const char *psp_id;
static int64_t mono;
static uint64_t wall = START;
static bool rtc_failure;
static unsigned int write_limit, journal_budget;

static void event(int pid, int code, int64_t time)
{
    mono = time;
    assert(hook(pid, code, 0, 0, NULL, 0) == 42);
}

static void expect_record(int fd, const char *id, uint64_t start, uint64_t duration, bool launch)
{
    uint8_t bytes[BTP_JOURNAL_RECORD_SIZE];
    btp_play_interval interval;
    assert(read(fd, bytes, sizeof(bytes)) == (ssize_t)sizeof(bytes));
    assert(btp_journal_decode(bytes, sizeof(bytes), &interval) == BTP_JOURNAL_OK);
    assert(strcmp(interval.title_id, id) == 0);
    assert(interval.start_unix_us == start);
    assert(interval.duration_us == duration);
    assert(interval.started_by_launch == launch);
}

static void native_lifecycle(void)
{
    uint64_t saved = UINT64_C(0x1234567800000007);
    int fd = open("Records/PCSA00001.bin", O_WRONLY | O_CREAT, 0600);
    assert(fd >= 0 && write(fd, &saved, sizeof(saved)) == sizeof(saved));
    assert(close(fd) == 0);
    event(1, 1, 100);
    event(1, 1, 200); /* Duplicate launch. */
    event(2, 3, 300); /* Same title, wrong PID. */
    event(4, 1, 400); /* System title. */
    assert(access(JOURNAL, F_OK) < 0);
    wall -= 10000; /* Wall clock changes must not affect elapsed playtime. */
    event(1, 4, 2000100);
    event(1, 4, 3000100);
    event(1, 5, 8000100);
    event(1, 3, 9000100);
    event(1, 3, 10000100);
    fd = open(JOURNAL, O_RDONLY);
    assert(fd >= 0);
    expect_record(fd, "PCSA00001", START, 2000000, true);
    expect_record(fd, "PCSA00001", START - 10000, 1000000, false);
    char byte;
    assert(read(fd, &byte, 1) == 0 && close(fd) == 0);
    fd = open("Records/PCSA00001.bin", O_RDONLY);
    assert(fd >= 0 && read(fd, &saved, sizeof(saved)) == sizeof(saved));
    assert(saved == UINT64_C(0x123456780000000a) && close(fd) == 0);
}

static void poll_at(int64_t time, const char *title, const char *id)
{
    mono = time;
    psp_title = title;
    psp_id = id;
    if (setjmp(poll_return) == 0) {
        poller(0, NULL);
        assert(!"poller returned before its delay");
    }
}

static void adrenaline_lifecycle(void)
{
    event(3, 1, 11000000);
    poll_at(12000000, "XMB", "");
    poll_at(13000000, "First game", "ULUS00001");
    poll_at(14000000, NULL, NULL); /* A failed snapshot is not an exit. */
    event(3, 4, 15000000);
    poll_at(16000000, "Second game", "ULUS00002"); /* Suspended. */
    event(3, 5, 17000000);
    poll_at(18000000, "First game", "ULUS00001");
    poll_at(19000000, "Second game", "ULUS00002");
    poll_at(21000000, "XMB", "");
    poll_at(22000000, "Second game", "ULUS00002");
    event(3, 3, 23000000);

    int fd = open(JOURNAL, O_RDONLY);
    assert(fd >= 0 && lseek(fd, 2 * BTP_JOURNAL_RECORD_SIZE, SEEK_SET) >= 0);
    expect_record(fd, "ULUS00001", wall, 2000000, true);
    expect_record(fd, "ULUS00001", wall, 1000000, false);
    expect_record(fd, "ULUS00002", wall, 2000000, true);
    expect_record(fd, "ULUS00002", wall, 1000000, true);
    char byte;
    assert(read(fd, &byte, 1) == 0 && close(fd) == 0);
    assert(unlink("Records/ULUS00001.bin") == 0);
    assert(unlink("Records/ULUS00002.bin") == 0);
    assert(unlink("Assets/ULUS00001/title.txt") == 0 && rmdir("Assets/ULUS00001") == 0);
    assert(unlink("Assets/ULUS00002/title.txt") == 0 && rmdir("Assets/ULUS00002") == 0);
}

static off_t journal_size(void)
{
    struct stat info;
    assert(stat(JOURNAL, &info) == 0);
    return info.st_size;
}

static void missing_start_time_keeps_lifetime_total(void)
{
    off_t size = journal_size();
    rtc_failure = true;
    event(1, 1, 24000000);
    rtc_failure = false;
    event(1, 3, 25000000);
    assert(journal_size() == size);
    uint64_t total;
    int fd = open("Records/PCSA00001.bin", O_RDONLY);
    assert(fd >= 0 && read(fd, &total, sizeof(total)) == sizeof(total));
    assert(total == UINT64_C(0x123456780000000b) && close(fd) == 0);
}

static void short_writes_and_torn_tail(void)
{
    off_t size = journal_size();
    write_limit = 7;
    journal_budget = BTP_JOURNAL_RECORD_SIZE;
    event(1, 1, 26000000);
    event(1, 3, 27000000);
    int fd = open(JOURNAL, O_RDONLY);
    assert(fd >= 0 && lseek(fd, size, SEEK_SET) == size);
    expect_record(fd, "PCSA00001", wall, 1000000, true);
    assert(close(fd) == 0);

    journal_budget = 7;
    event(1, 1, 28000000);
    event(1, 3, 29000000);
    size += BTP_JOURNAL_RECORD_SIZE + 7;
    assert(journal_size() == size);
    write_limit = 0;
    event(1, 1, 30000000);
    event(1, 3, 31000000);
    assert(journal_size() == size); /* Never append beyond a torn record. */
}

int main(void)
{
    char dir[] = "./build/vita-plugin-test.XXXXXX";
    int cwd = open(".", O_RDONLY);
    assert(cwd >= 0 && mkdtemp(dir) && chdir(dir) == 0);
    assert(module_start(0, NULL) == SCE_KERNEL_START_SUCCESS && hook);
    native_lifecycle();
    adrenaline_lifecycle();
    missing_start_time_keeps_lifetime_total();
    short_writes_and_torn_tail();
    assert(module_stop(0, NULL) == SCE_KERNEL_STOP_SUCCESS);
    assert(unlink(JOURNAL) == 0);
    assert(unlink("Records/PCSA00001.bin") == 0);
    assert(rmdir("Records") == 0 && rmdir("Assets") == 0);
    assert(fchdir(cwd) == 0 && close(cwd) == 0 && rmdir(dir) == 0);
    puts("Vita plugin integration tests passed");
    return 0;
}

int ksceKernelGetProcessTitleId(SceUID pid, char *title, SceSize len)
{
    const char *id = pid == 3 ? "PSPEMUCFW" : pid == 4 ? "NPXS10000" : "PCSA00001";
    snprintf(title, len, "%s", id);
    return 0;
}

int ksceKernelMemcpyUserToKernelForPid(SceUID pid, void *dst, uintptr_t src, SceSize len)
{
    assert(pid == 3 && src == 0x73CDE000 && len >= 164);
    if (!psp_title) return -1;
    memset(dst, 0, len);
    snprintf((char *)dst + 24, 128, "%s", psp_title);
    snprintf((char *)dst + 152, 12, "%s", psp_id);
    return 0;
}

SceULong64 ksceRtcGetAccumulativeTime(void) { return (uint64_t)mono; }
int ksceRtcGetCurrentTick(SceRtcTick *tick)
{
    if (rtc_failure) return -1;
    tick->tick = wall + EPOCH;
    return 0;
}

int ksceKernelDelayThread(unsigned int delay) { assert(delay == 1000000); longjmp(poll_return, 1); }

SceUID ksceKernelCreateThread(const char *name, int (*entry)(SceSize, void *),
    int priority, int stack, int attr, int affinity, void *opt)
{
    (void)name; (void)priority; (void)stack; (void)attr; (void)affinity; (void)opt;
    poller = entry;
    return 2;
}
int ksceKernelStartThread(SceUID id, SceSize args, void *argp)
{ assert(id == 2 && poller && args == 0 && !argp); return 0; }
int ksceKernelWaitThreadEnd(SceUID id, int *status, unsigned int *timeout)
{ assert(id == 2 && !status && !timeout); return poller(0, NULL); }
int ksceKernelDeleteThread(SceUID id) { assert(id == 2); return 0; }

SceUID ksceKernelCreateMutex(const char *name, unsigned int attr, int initial, void *opt)
{ assert(name && !attr && !initial && !opt); return 3; }
int ksceKernelLockMutex(SceUID id, int count, unsigned int *timeout)
{ assert(id == 3 && count == 1 && !timeout); return 0; }
int ksceKernelUnlockMutex(SceUID id, int count) { assert(id == 3 && count == 1); return 0; }
int ksceKernelDeleteMutex(SceUID id) { assert(id == 3); return 0; }

SceUID taiHookFunctionImportForKernel(SceUID pid, tai_hook_ref_t *ref,
    const char *module, unsigned int lib, unsigned int nid,
    int (*callback)(int, int, int, int, int *, int))
{
    assert(pid == KERNEL_PID && ref && strcmp(module, "SceProcessmgr") == 0);
    assert(lib == TAI_ANY_LIBRARY && nid == 0x414CC813);
    hook = callback;
    return 1;
}
int taiHookReleaseForKernel(SceUID id, tai_hook_ref_t ref)
{ assert(id == 1); (void)ref; hook = NULL; return 0; }

static const char *local_path(const char *path)
{
    const char prefix[] = "ux0:/data/TrackPlug";
    assert(strncmp(path, prefix, sizeof(prefix) - 1) == 0);
    path += sizeof(prefix) - 1;
    if (!*path) return ".";
    assert(*path == '/');
    return path + 1;
}

int ksceIoMkdir(const char *path, int mode) { (void)mode; return mkdir(local_path(path), 0700); }
static int journal_fd = -1;
int ksceIoOpen(const char *path, int flags, int mode)
{
    const char *local = local_path(path);
    int fd = open(local, flags, (mode_t)mode);
    journal_fd = strcmp(local, JOURNAL) == 0 ? fd : -1;
    return fd;
}
ssize_t ksceIoWrite(int fd, const void *buffer, size_t size)
{
    if (fd == journal_fd && write_limit) {
        if (!journal_budget) return -1;
        if (size > write_limit) size = write_limit;
        if (size > journal_budget) size = journal_budget;
        journal_budget -= (unsigned int)size;
    }
    return write(fd, buffer, size);
}
