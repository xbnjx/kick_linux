#ifndef _PSP2_IO_STAT_H_
#define _PSP2_IO_STAT_H_

#include <psp2/types.h>

typedef struct SceIoStat {
    SceMode st_mode;
    unsigned int st_attr;
    SceOff st_size;
} SceIoStat;

int sceIoMkdir(const char *dir, SceMode mode);
int sceIoGetstat(const char *file, SceIoStat *stat);

#endif
