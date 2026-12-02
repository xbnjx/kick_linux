#ifndef _PSP2_RTC_H_
#define _PSP2_RTC_H_

#include <psp2/types.h>

typedef struct SceDateTime {
    uint16_t year;
    uint16_t month;
    uint16_t day;
    uint16_t hour;
    uint16_t minute;
    uint16_t second;
    uint32_t microsecond;
} SceDateTime;

int sceRtcGetCurrentClockLocalTime(SceDateTime *time);

#endif
