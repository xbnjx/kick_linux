#ifndef _PSP2_SYSMODULE_H_
#define _PSP2_SYSMODULE_H_

#define SCE_SYSMODULE_IME 0x0001
#define SCE_SYSMODULE_NET 0x0002
#define SCE_SYSMODULE_HTTP 0x0003
#define SCE_SYSMODULE_SSL 0x0004

static inline int sceSysmoduleLoadModule(int id) { (void)id; return 0; }
static inline int sceSysmoduleUnloadModule(int id) { (void)id; return 0; }

#endif
