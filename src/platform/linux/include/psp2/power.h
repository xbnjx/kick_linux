#ifndef _PSP2_POWER_H_
#define _PSP2_POWER_H_

static inline int scePowerSetArmClockFrequency(int freq) { (void)freq; return 0; }
static inline int scePowerSetBusClockFrequency(int freq) { (void)freq; return 0; }
static inline int scePowerSetGpuClockFrequency(int freq) { (void)freq; return 0; }
static inline int scePowerSetGpuXbarClockFrequency(int freq) { (void)freq; return 0; }
static inline int scePowerGetBatteryLifePercent(void) { return 100; }
static inline int scePowerIsBatteryCharging(void) { return 0; }

#endif
