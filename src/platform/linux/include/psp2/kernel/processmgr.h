#ifndef _PSP2_KERNEL_PROCESSMGR_H_
#define _PSP2_KERNEL_PROCESSMGR_H_

#include <psp2/types.h>

#define SCE_KERNEL_POWER_TICK_DEFAULT 0

void sceKernelExitProcess(int res);
uint64_t sceKernelGetProcessTimeWide(void);
uint32_t sceKernelGetProcessTimeLow(void);
int sceKernelPowerTick(int type);

#endif
