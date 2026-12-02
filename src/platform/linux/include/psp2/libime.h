#ifndef _PSP2_LIBIME_H_
#define _PSP2_LIBIME_H_

#include <psp2/types.h>

#define SCE_IME_MAX_PREEDIT_LENGTH 30
#define SCE_IME_WORK_BUFFER_SIZE   (20 * 1024)
#define SCE_IME_TYPE_DEFAULT       0
#define SCE_IME_ENTER_LABEL_DEFAULT 0

enum {
    SCE_IME_EVENT_OPEN = 0,
    SCE_IME_EVENT_UPDATE_TEXT = 1,
    SCE_IME_EVENT_UPDATE_CARET = 2,
    SCE_IME_EVENT_PRESS_ENTER = 4,
    SCE_IME_EVENT_PRESS_CLOSE = 5
};

typedef struct SceImeRect {
    SceUInt32 x;
    SceUInt32 y;
    SceUInt32 width;
    SceUInt32 height;
} SceImeRect;

typedef struct SceImeEditText {
    SceUInt32 preeditIndex;
    SceUInt32 preeditLength;
    SceUInt32 caretIndex;
    SceWChar16 *str;
} SceImeEditText;

typedef union SceImeEventParam {
    SceImeRect rect;
    SceImeEditText text;
    SceUInt32 caretIndex;
} SceImeEventParam;

typedef struct SceImeEventData {
    SceUInt32 id;
    SceImeEventParam param;
} SceImeEventData;

typedef void (*SceImeEventHandler)(void *arg, const SceImeEventData *e);

typedef struct SceImeParam {
    SceUInt32 sdkVersion;
    SceUInt32 inputMethod;
    SceUInt64 supportedLanguages;
    SceBool languagesForced;
    SceUInt32 type;
    SceUInt32 option;
    void *work;
    void *arg;
    SceImeEventHandler handler;
    void *filter;
    SceWChar16 *initialText;
    SceWChar16 *inputTextBuffer;
    SceUInt32 maxTextLength;
    SceUInt32 enterLabel;
    unsigned char reserved[8];
} SceImeParam;

void sceImeParamInit(SceImeParam *param);
int sceImeOpen(const SceImeParam *param);
int sceImeUpdate(void);
int sceImeClose(void);

#endif
