#ifndef BTP_VITA_STUBS_H
#define BTP_VITA_STUBS_H

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>

#define SCE_O_RDONLY O_RDONLY
#define SCE_O_WRONLY O_WRONLY
#define SCE_O_RDWR O_RDWR
#define SCE_O_CREAT O_CREAT
#define SCE_O_APPEND O_APPEND
#define SCE_O_TRUNC O_TRUNC
#define SCE_SEEK_SET SEEK_SET
#define SCE_SEEK_END SEEK_END
#define KERNEL_PID 0
#define TAI_ANY_LIBRARY 0
#define SCE_KERNEL_START_SUCCESS 0
#define SCE_KERNEL_START_FAILED 1
#define SCE_KERNEL_STOP_SUCCESS 0
#define SCE_KERNEL_STOP_FAIL 1

typedef int SceUID;
typedef unsigned int SceSize;
typedef ssize_t SceSSize;
typedef off_t SceOff;

typedef int tai_hook_ref_t;
typedef uint64_t SceULong64;
typedef struct { uint64_t tick; } SceRtcTick;
SceULong64 ksceRtcGetAccumulativeTime(void);
int ksceRtcGetCurrentTick(SceRtcTick *tick);

#define TAI_CONTINUE(type, ref, pid, ev, a3, a4, a5, a6) \
    ((void)(ref), (void)(pid), (void)(ev), (void)(a3), (void)(a4), (void)(a5), (void)(a6), 42)

int ksceKernelGetProcessTitleId(SceUID pid, char *title, SceSize len);
int ksceKernelMemcpyUserToKernelForPid(SceUID pid, void *dst, uintptr_t src, SceSize len);

int ksceKernelDelayThread(unsigned int delay);

SceUID ksceKernelCreateThread(const char *name, int (*entry)(SceSize, void *),
    int priority, int stack, int attr, int affinity, void *opt);
int ksceKernelStartThread(SceUID id, SceSize args, void *argp);
int ksceKernelWaitThreadEnd(SceUID id, int *status, unsigned int *timeout);
int ksceKernelDeleteThread(SceUID id);
SceUID ksceKernelCreateMutex(const char *name, unsigned int attr, int initial, void *opt);
int ksceKernelLockMutex(SceUID id, int count, unsigned int *timeout);
int ksceKernelUnlockMutex(SceUID id, int count);
int ksceKernelDeleteMutex(SceUID id);
SceUID taiHookFunctionImportForKernel(SceUID pid, tai_hook_ref_t *ref,
    const char *module, unsigned int lib, unsigned int nid,
    int (*hook)(int, int, int, int, int *, int));
int taiHookReleaseForKernel(SceUID id, tai_hook_ref_t ref);
int ksceIoMkdir(const char *path, int mode);
int ksceIoOpen(const char *path, int flags, int mode);
ssize_t ksceIoWrite(int fd, const void *buffer, size_t size);
#define ksceIoRead read
#define ksceIoClose close
#define ksceIoLseek lseek
#endif
