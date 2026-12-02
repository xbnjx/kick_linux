/* Kick Vita — Compact Data models for streams, channels, and categories. */
#ifndef KICK_MODEL_H
#define KICK_MODEL_H

#include <stdint.h>
#include <stddef.h>

#define KICK_TITLE_MAX 128
#define KICK_SLUG_MAX 48
#define KICK_NAME_MAX 48
#define KICK_URL_MAX 2048
#define KICK_THUMB_MAX 1024
#define KICK_PAGE_SIZE_MAX 30
#define KICK_VOD_MAX_DURATION_MS 172799000ULL /* 47h:59m:59s */

typedef struct KickStream {
    uint64_t id;
    uint64_t chatroom_id;
    uint64_t channel_id;
    char video_uuid[64];
    char session_title[KICK_TITLE_MAX];
    char channel_slug[KICK_SLUG_MAX];
    char username[KICK_NAME_MAX];
    char category_name[KICK_NAME_MAX];
    char category_slug[KICK_SLUG_MAX];
    char thumbnail_url[KICK_THUMB_MAX];
    char profile_pic[KICK_THUMB_MAX];
    char playback_url[KICK_URL_MAX];
    uint32_t viewer_count;
    int is_live;
    uint64_t duration_ms;
} KickStream;

typedef struct KickStreamList {
    KickStream items[KICK_PAGE_SIZE_MAX];
    int count;
    int current_page;
    int has_next_page;
} KickStreamList;

typedef struct KickCategory {
    uint64_t id;
    char name[KICK_NAME_MAX];
    char slug[KICK_SLUG_MAX];
    char banner_url[KICK_THUMB_MAX];
    uint32_t viewers;
} KickCategory;

typedef struct KickCategoryList {
    KickCategory items[KICK_PAGE_SIZE_MAX];
    int count;
} KickCategoryList;

typedef struct KickChannel {
    uint64_t id;
    uint64_t chatroom_id;
    char slug[KICK_SLUG_MAX];
    char username[KICK_NAME_MAX];
    char profile_pic[KICK_THUMB_MAX];
    char bio[256];
    int is_live;
    KickStream livestream;
} KickChannel;

#endif
