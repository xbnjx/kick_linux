/* Kick Vita — Persistent local storage */
#ifndef KICK_STORE_H
#define KICK_STORE_H

#include "kick/kick_model.h"

#define KICK_HISTORY_MAX 30
#define KICK_SEARCHES_MAX 10

void kick_store_load(void);
unsigned kick_store_revision(void);

int kick_store_history_count(void);
const KickStream *kick_store_history_at(int index);
void kick_store_history_add(const KickStream *stream);

int kick_store_search_count(void);
const char *kick_store_search_at(int index);
void kick_store_search_add(const char *query);

void kick_store_clear_personal(void);

int kick_store_get_quality(void);
void kick_store_set_quality(int quality);

const char *kick_store_get_lang(void);
void kick_store_set_lang(const char *lang);

const char *kick_store_get_stream_lang(void);
void kick_store_set_stream_lang(const char *lang);

const char *kick_store_get_app_lang(void);
void kick_store_set_app_lang(const char *lang);

int kick_store_get_decode_mode(void);
void kick_store_set_decode_mode(int mode);

int kick_store_get_clips_enabled(void);
void kick_store_set_clips_enabled(int enabled);

#endif
