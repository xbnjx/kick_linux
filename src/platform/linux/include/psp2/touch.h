#ifndef _PSP2_TOUCH_H_
#define _PSP2_TOUCH_H_

#include <psp2/types.h>

#define SCE_TOUCH_PORT_FRONT 0
#define SCE_TOUCH_PORT_BACK  1
#define SCE_TOUCH_SAMPLING_STATE_STOP  0
#define SCE_TOUCH_SAMPLING_STATE_START 1
#define SCE_TOUCH_MAX_REPORT 8
#define SCE_TOUCH_REPORT_INFO_HIDE_UPPER_LAYER 0x0001

typedef uint32_t SceTouchSamplingState;

typedef struct SceTouchPanelInfo {
    SceInt16 minAaX;
    SceInt16 minAaY;
    SceInt16 maxAaX;
    SceInt16 maxAaY;
    SceInt16 minDispX;
    SceInt16 minDispY;
    SceInt16 maxDispX;
    SceInt16 maxDispY;
    uint8_t minForce;
    uint8_t maxForce;
    uint8_t reserved[30];
} SceTouchPanelInfo;

typedef struct SceTouchReport {
    uint8_t id;
    uint8_t force;
    int16_t x;
    int16_t y;
    uint8_t reserved[8];
    uint16_t info;
} SceTouchReport;

typedef struct SceTouchData {
    uint64_t timeStamp;
    uint32_t status;
    uint32_t reportNum;
    SceTouchReport report[SCE_TOUCH_MAX_REPORT];
} SceTouchData;

int sceTouchSetSamplingState(uint32_t port, uint32_t state);
int sceTouchGetSamplingState(uint32_t port, SceTouchSamplingState *pState);
int sceTouchGetPanelInfo(uint32_t port, SceTouchPanelInfo *pPanelInfo);
int sceTouchPeek(uint32_t port, SceTouchData *pData, uint32_t nBufs);
int sceTouchRead(uint32_t port, SceTouchData *pData, uint32_t nBufs);

#endif
