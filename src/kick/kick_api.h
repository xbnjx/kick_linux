/* Kick Vita — REST API client */
#ifndef KICK_API_H
#define KICK_API_H

#include "kick/kick_model.h"

/* Get featured live streams. If lang is NULL or empty, defaults to "es" or "en". */
int kick_api_get_featured(const char *lang, int page, volatile int *cancel,
                          KickStreamList *out);

/* Get top subcategories / games. */
int kick_api_get_categories(volatile int *cancel, KickCategoryList *out);

/* Get livestreams for a specific subcategory / game. */
int kick_api_get_subcategory_streams(const char *slug, int page, volatile int *cancel,
                                     KickStreamList *out);

/* Get channel info and its live playback_url (.m3u8). */
int kick_api_get_channel(const char *channel_slug, volatile int *cancel,
                         KickChannel *out);

/* Get recent VOD videos of a channel. */
int kick_api_get_channel_videos(const char *channel_slug, volatile int *cancel,
                                KickStreamList *out);

/* Resolve a single VOD's recording_url (.m3u8) by channel_id and video UUID. */
int kick_api_get_video_playback_url(uint64_t channel_id, const char *video_uuid,
                                    volatile int *cancel,
                                    char *out_url, size_t out_cap);

/* Get recent clips of a channel. */
int kick_api_get_channel_clips(const char *channel_slug, volatile int *cancel,
                               KickStreamList *out);

/* Follow/Unfollow channel on Kick servers (for authenticated session) */
int kick_api_follow_channel(const char *channel_slug);
int kick_api_follow_channel_async(const char *channel_slug);
int kick_api_unfollow_channel(const char *channel_slug);
int kick_api_unfollow_channel_async(const char *channel_slug);
int kick_api_is_channel_followed(const char *channel_slug);
int kick_api_sync_followed(volatile int *cancel);
void kick_api_sync_followed_async(void);

/* Get followed live streams for the authenticated user. */
int kick_api_get_followed(volatile int *cancel, KickStreamList *out);

/* Search for a channel / streamer by slug or query. */
int kick_api_search(const char *query, volatile int *cancel,
                    KickStreamList *out);

#endif
