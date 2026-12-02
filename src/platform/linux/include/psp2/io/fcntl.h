#ifndef _PSP2_IO_FCNTL_H_
#define _PSP2_IO_FCNTL_H_

#include <psp2/types.h>
#include <fcntl.h>
#include <unistd.h>

#define SCE_O_RDONLY O_RDONLY
#define SCE_O_WRONLY O_WRONLY
#define SCE_O_RDWR   O_RDWR
#define SCE_O_CREAT  O_CREAT
#define SCE_O_TRUNC  O_TRUNC
#define SCE_O_APPEND O_APPEND

#define SCE_SEEK_SET SEEK_SET
#define SCE_SEEK_CUR SEEK_CUR
#define SCE_SEEK_END SEEK_END

SceUID sceIoOpen(const char *file, int flags, SceMode mode);
int sceIoClose(SceUID fd);
int sceIoRead(SceUID fd, void *data, SceSize size);
int sceIoWrite(SceUID fd, const void *data, SceSize size);
SceOff sceIoLseek(SceUID fd, SceOff offset, int whence);
int sceIoRemove(const char *file);
int sceIoRename(const char *oldname, const char *newname);

#endif
