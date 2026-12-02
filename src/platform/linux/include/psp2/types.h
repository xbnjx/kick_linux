#ifndef _PSP2_TYPES_H_
#define _PSP2_TYPES_H_

#include <stdint.h>
#include <stddef.h>

typedef int16_t SceInt16;
typedef uint16_t SceUInt16;
typedef int32_t SceInt32;
typedef uint32_t SceUInt32;
typedef int64_t SceInt64;
typedef uint64_t SceUInt64;
typedef uint16_t SceWChar16;
typedef int32_t SceUID;
typedef uint32_t SceSize;
typedef int32_t SceSSize;
typedef uint32_t SceUInt;
typedef int32_t SceBool;
typedef int64_t SceOff;
typedef uint32_t SceMode;

#ifndef SCE_TRUE
#define SCE_TRUE 1
#define SCE_FALSE 0
#endif

#endif
