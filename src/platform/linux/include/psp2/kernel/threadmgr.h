#ifndef _PSP2_KERNEL_THREADMGR_H_
#define _PSP2_KERNEL_THREADMGR_H_

#include <psp2/types.h>
#include <pthread.h>

typedef int (*SceKernelThreadEntry)(SceSize args, void *argp);

typedef struct SceKernelLwMutexWork {
    pthread_mutex_t mtx;
    int initialized;
} SceKernelLwMutexWork;

SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry,
                             int initPriority, int stackSize,
                             SceUInt attr, int cpuAffinityMask,
                             const void *option);
int sceKernelStartThread(SceUID thid, SceSize arglen, void *argp);
int sceKernelWaitThreadEnd(SceUID thid, int *stat, SceUInt *timeout);
int sceKernelDeleteThread(SceUID thid);
int sceKernelExitDeleteThread(int status);
int sceKernelDelayThread(SceUInt delay);
SceUID sceKernelGetThreadId(void);
int sceKernelChangeThreadPriority(SceUID thid, int priority);

int sceKernelCreateLwMutex(SceKernelLwMutexWork *work, const char *name,
                           unsigned int attr, int initCount, const void *opt);
int sceKernelDeleteLwMutex(SceKernelLwMutexWork *work);
int sceKernelLockLwMutex(SceKernelLwMutexWork *work, int lockCount, unsigned int *timeout);
int sceKernelUnlockLwMutex(SceKernelLwMutexWork *work, int unlockCount);

#endif
