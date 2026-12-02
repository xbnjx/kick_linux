/* Kick Vita — REST API client implementation */
#include "kick/kick_api.h"
#include "kick/kick_auth.h"
#include "store.h"
#include "net/http.h"
#include "log.h"
#include "ui/strings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include <psp2/kernel/threadmgr.h>

static void parse_responsive_url(json_t *j_banner, char *out, size_t cap) {
    if (!j_banner || !out || !cap) return;
    out[0] = '\0';
    if (json_is_string(j_banner)) {
        const char *s = json_string_value(j_banner);
        if (s && *s) {
            snprintf(out, cap, "%s", s);
            return;
        }
    }
    if (json_is_object(j_banner)) {
        json_t *j_url = json_object_get(j_banner, "url");
        if (json_is_string(j_url)) {
            const char *s = json_string_value(j_url);
            if (s && *s) {
                snprintf(out, cap, "%s", s);
                return;
            }
        }
        json_t *j_src = json_object_get(j_banner, "src");
        if (json_is_string(j_src)) {
            const char *s = json_string_value(j_src);
            if (s && *s) {
                snprintf(out, cap, "%s", s);
                return;
            }
        }
        json_t *j_resp = json_object_get(j_banner, "responsive");
        if (json_is_string(j_resp)) {
            const char *raw = json_string_value(j_resp);
            const char *space = strchr(raw, ' ');
            if (space) {
                size_t len = (size_t)(space - raw);
                if (len >= cap) len = cap - 1;
                memcpy(out, raw, len);
                out[len] = '\0';
            } else {
                snprintf(out, cap, "%s", raw);
            }
            return;
        }
        json_t *j_srcset = json_object_get(j_banner, "srcset");
        if (json_is_string(j_srcset)) {
            const char *raw = json_string_value(j_srcset);
            const char *space = strchr(raw, ' ');
            if (space) {
                size_t len = (size_t)(space - raw);
                if (len >= cap) len = cap - 1;
                memcpy(out, raw, len);
                out[len] = '\0';
            } else {
                snprintf(out, cap, "%s", raw);
            }
            return;
        }
    }
}

static void parse_stream_json(json_t *item, KickStream *st) {
    if (!item || !st) return;
    memset(st, 0, sizeof *st);

    json_t *j_id = json_object_get(item, "id");
    if (json_is_integer(j_id)) st->id = (uint64_t)json_integer_value(j_id);

    json_t *j_title = json_object_get(item, "session_title");
    if (json_is_string(j_title))
        snprintf(st->session_title, sizeof st->session_title, "%s", json_string_value(j_title));

    json_t *j_live = json_object_get(item, "is_live");
    if (json_is_boolean(j_live)) st->is_live = json_is_true(j_live);

    json_t *j_viewers = json_object_get(item, "viewer_count");
    if (json_is_integer(j_viewers)) st->viewer_count = (uint32_t)json_integer_value(j_viewers);

    parse_responsive_url(json_object_get(item, "thumbnail"), st->thumbnail_url, sizeof st->thumbnail_url);

    json_t *j_pb_item = json_object_get(item, "playback_url");
    if (json_is_string(j_pb_item))
        snprintf(st->playback_url, sizeof st->playback_url, "%s", json_string_value(j_pb_item));

    json_t *j_chan = json_object_get(item, "channel");
    if (json_is_object(j_chan)) {
        json_t *j_slug = json_object_get(j_chan, "slug");
        if (json_is_string(j_slug))
            snprintf(st->channel_slug, sizeof st->channel_slug, "%s", json_string_value(j_slug));

        if (!st->playback_url[0]) {
            json_t *j_pb = json_object_get(j_chan, "playback_url");
            if (json_is_string(j_pb))
                snprintf(st->playback_url, sizeof st->playback_url, "%s", json_string_value(j_pb));
        }

        json_t *j_user = json_object_get(j_chan, "user");
        if (json_is_object(j_user)) {
            json_t *j_u_name = json_object_get(j_user, "username");
            if (json_is_string(j_u_name))
                snprintf(st->username, sizeof st->username, "%s", json_string_value(j_u_name));
            json_t *j_pic = json_object_get(j_user, "profile_pic");
            if (json_is_string(j_pic))
                snprintf(st->profile_pic, sizeof st->profile_pic, "%s", json_string_value(j_pic));
        }

        json_t *j_cr = json_object_get(j_chan, "chatroom");
        if (json_is_object(j_cr)) {
            json_t *c_id = json_object_get(j_cr, "id");
            if (json_is_integer(c_id)) st->chatroom_id = (uint64_t)json_integer_value(c_id);
        }
    }

    json_t *j_cr2 = json_object_get(item, "chatroom");
    if (json_is_object(j_cr2)) {
        json_t *c_id = json_object_get(j_cr2, "id");
        if (json_is_integer(c_id)) st->chatroom_id = (uint64_t)json_integer_value(c_id);
    }

    if (!st->username[0] && st->channel_slug[0]) {
        snprintf(st->username, sizeof st->username, "%s", st->channel_slug);
    }

    json_t *j_cats = json_object_get(item, "categories");
    if (json_is_array(j_cats) && json_array_size(j_cats) > 0) {
        json_t *cat = json_array_get(j_cats, 0);
        if (json_is_object(cat)) {
            json_t *c_name = json_object_get(cat, "name");
            if (json_is_string(c_name))
                snprintf(st->category_name, sizeof st->category_name, "%s", json_string_value(c_name));
            json_t *c_slug = json_object_get(cat, "slug");
            if (json_is_string(c_slug))
                snprintf(st->category_slug, sizeof st->category_slug, "%s", json_string_value(c_slug));
        }
    }
}

int kick_api_get_featured(const char *lang, int page, volatile int *cancel,
                          KickStreamList *out) {
    if (!out) return -1;
    memset(out, 0, sizeof *out);
    out->current_page = page > 0 ? page : 1;

    char url[256];
    const char *l = (lang && *lang) ? lang : "es";
    snprintf(url, sizeof url, "https://kick.com/stream/featured-livestreams/%s?page=%d", l, out->current_page);

    const char *headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        NULL
    };

    http_buf_t buf = {0};
    long status = 0;
    int ret = http_get(url, headers, cancel, &buf, &status);
    if (ret < 0 || status != 200 || !buf.data) {
        http_buf_free(&buf);
        return -1;
    }

    json_error_t jerr;
    json_t *root = json_loads(buf.data, 0, &jerr);
    http_buf_free(&buf);
    if (!root) return -1;

    json_t *data_arr = json_object_get(root, "data");
    if (json_is_array(data_arr)) {
        size_t sz = json_array_size(data_arr);
        for (size_t i = 0; i < sz && out->count < KICK_PAGE_SIZE_MAX; i++) {
            json_t *item = json_array_get(data_arr, i);
            parse_stream_json(item, &out->items[out->count]);
            out->count++;
        }
    }

    json_t *next_page = json_object_get(root, "next_page_url");
    out->has_next_page = (next_page && !json_is_null(next_page));

    json_decref(root);
    return 0;
}



int kick_api_get_categories(volatile int *cancel, KickCategoryList *out) {
    if (!out) return -1;
    memset(out, 0, sizeof *out);

    const char *headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        NULL
    };

    http_buf_t buf = {0};
    long status = 0;
    int ret = http_get("https://kick.com/api/v1/subcategories", headers, cancel, &buf, &status);
    if (ret < 0 || status != 200 || !buf.data) {
        http_buf_free(&buf);
        return -1;
    }

    json_error_t jerr;
    json_t *root = json_loads(buf.data, 0, &jerr);
    http_buf_free(&buf);
    if (!root) return -1;

    json_t *arr = json_object_get(root, "data");
    if (!json_is_array(arr) && json_is_array(root)) arr = root;

    if (json_is_array(arr)) {
        size_t sz = json_array_size(arr);
        for (size_t i = 0; i < sz && out->count < KICK_PAGE_SIZE_MAX; i++) {
            json_t *cat = json_array_get(arr, i);
            KickCategory *kc = &out->items[out->count];
            json_t *j_id = json_object_get(cat, "id");
            if (json_is_integer(j_id)) kc->id = (uint64_t)json_integer_value(j_id);
            json_t *j_name = json_object_get(cat, "name");
            if (json_is_string(j_name)) snprintf(kc->name, sizeof kc->name, "%s", json_string_value(j_name));
            json_t *j_slug = json_object_get(cat, "slug");
            if (json_is_string(j_slug)) snprintf(kc->slug, sizeof kc->slug, "%s", json_string_value(j_slug));
            json_t *j_viewers = json_object_get(cat, "viewers");
            if (json_is_integer(j_viewers)) kc->viewers = (uint32_t)json_integer_value(j_viewers);
            parse_responsive_url(json_object_get(cat, "banner"), kc->banner_url, sizeof kc->banner_url);
            out->count++;
        }
    }
    json_decref(root);
    return 0;
}



int kick_api_get_subcategory_streams(const char *slug, int page, volatile int *cancel,
                                     KickStreamList *out) {
    if (!slug || !*slug || !out) return -1;
    memset(out, 0, sizeof *out);
    out->current_page = page > 0 ? page : 1;

    char url[256];
    snprintf(url, sizeof url, "https://kick.com/stream/livestreams/es?subcategory=%s&page=%d", slug, out->current_page);

    const char *headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        NULL
    };

    http_buf_t buf = {0};
    long status = 0;
    int ret = http_get(url, headers, cancel, &buf, &status);
    if (ret < 0 || status != 200 || !buf.data) {
        http_buf_free(&buf);
        return -1;
    }

    json_error_t jerr;
    json_t *root = json_loads(buf.data, 0, &jerr);
    http_buf_free(&buf);
    if (!root) return -1;

    json_t *data_arr = json_object_get(root, "data");
    if (json_is_array(data_arr)) {
        size_t sz = json_array_size(data_arr);
        for (size_t i = 0; i < sz && out->count < KICK_PAGE_SIZE_MAX; i++) {
            json_t *item = json_array_get(data_arr, i);
            parse_stream_json(item, &out->items[out->count]);
            out->count++;
        }
    }

    json_t *next_page = json_object_get(root, "next_page_url");
    out->has_next_page = (next_page && !json_is_null(next_page));

    json_decref(root);
    return 0;
}



int kick_api_get_channel(const char *channel_slug, volatile int *cancel,
                         KickChannel *out) {
    if (!channel_slug || !*channel_slug || !out) return -1;
    memset(out, 0, sizeof *out);

    char url[256];
    snprintf(url, sizeof url, "https://kick.com/api/v1/channels/%s", channel_slug);

    const char *headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        NULL
    };

    http_buf_t buf = {0};
    long status = 0;
    int ret = http_get(url, headers, cancel, &buf, &status);
    if (ret < 0 || status != 200 || !buf.data) {
        http_buf_free(&buf);
        /* Fallback to v2 */
        snprintf(url, sizeof url, "https://kick.com/api/v2/channels/%s", channel_slug);
        ret = http_get(url, headers, cancel, &buf, &status);
    }
    if (ret < 0 || status != 200 || !buf.data) {
        http_buf_free(&buf);
        return -1;
    }

    json_error_t jerr;
    json_t *root = json_loads(buf.data, 0, &jerr);
    http_buf_free(&buf);
    if (!root) return -1;

    json_t *j_id = json_object_get(root, "id");
    if (json_is_integer(j_id)) out->id = (uint64_t)json_integer_value(j_id);

    json_t *j_cr = json_object_get(root, "chatroom");
    if (json_is_object(j_cr)) {
        json_t *c_id = json_object_get(j_cr, "id");
        if (json_is_integer(c_id)) {
            out->chatroom_id = (uint64_t)json_integer_value(c_id);
            out->livestream.chatroom_id = out->chatroom_id;
        }
    }

    json_t *j_slug = json_object_get(root, "slug");
    if (json_is_string(j_slug)) snprintf(out->slug, sizeof out->slug, "%s", json_string_value(j_slug));

    json_t *j_ls = json_object_get(root, "livestream");

    json_t *j_pb = json_object_get(root, "playback_url");
    if (!j_pb && j_ls) j_pb = json_object_get(j_ls, "playback_url");
    if (json_is_string(j_pb))
        snprintf(out->livestream.playback_url, sizeof out->livestream.playback_url, "%s", json_string_value(j_pb));

    json_t *j_user = json_object_get(root, "user");
    if (json_is_object(j_user)) {
        json_t *u_name = json_object_get(j_user, "username");
        if (json_is_string(u_name)) snprintf(out->username, sizeof out->username, "%s", json_string_value(u_name));
        json_t *u_pic = json_object_get(j_user, "profile_pic");
        if (json_is_string(u_pic)) snprintf(out->profile_pic, sizeof out->profile_pic, "%s", json_string_value(u_pic));
        json_t *u_bio = json_object_get(j_user, "bio");
        if (json_is_string(u_bio)) snprintf(out->bio, sizeof out->bio, "%s", json_string_value(u_bio));
    }

    if (json_is_object(j_ls)) {
        out->is_live = 1;
        out->livestream.is_live = 1;
        json_t *ls_id = json_object_get(j_ls, "id");
        if (json_is_integer(ls_id)) out->livestream.id = (uint64_t)json_integer_value(ls_id);
        json_t *ls_title = json_object_get(j_ls, "session_title");
        if (json_is_string(ls_title))
            snprintf(out->livestream.session_title, sizeof out->livestream.session_title, "%s", json_string_value(ls_title));
        json_t *ls_view = json_object_get(j_ls, "viewer_count");
        if (json_is_integer(ls_view))
            out->livestream.viewer_count = (uint32_t)json_integer_value(ls_view);
        parse_responsive_url(json_object_get(j_ls, "thumbnail"), out->livestream.thumbnail_url, sizeof out->livestream.thumbnail_url);
        json_t *j_cats = json_object_get(j_ls, "categories");
        if (json_is_array(j_cats) && json_array_size(j_cats) > 0) {
            json_t *c0 = json_array_get(j_cats, 0);
            if (json_is_object(c0)) {
                json_t *cname = json_object_get(c0, "name");
                if (json_is_string(cname))
                    snprintf(out->livestream.category_name, sizeof out->livestream.category_name, "%s", json_string_value(cname));
            }
        }
    } else {
        out->is_live = 0;
        out->livestream.is_live = 0;
    }

    snprintf(out->livestream.channel_slug, sizeof out->livestream.channel_slug, "%s", out->slug);
    snprintf(out->livestream.username, sizeof out->livestream.username, "%s", out->username);
    snprintf(out->livestream.profile_pic, sizeof out->livestream.profile_pic, "%s", out->profile_pic);

    json_decref(root);
    return 0;
}



#define KICK_FOLLOWED_SLUGS_MAX 256
static char s_followed_slugs[KICK_FOLLOWED_SLUGS_MAX][64];
static int s_followed_slugs_count = 0;
static int s_followed_synced = 0;

int kick_api_get_followed(volatile int *cancel, KickStreamList *out) {
    if (out) memset(out, 0, sizeof *out);

    const char *token = kick_auth_get_token();
    if (!token) return -1;

    char auth_header[1200];
    snprintf(auth_header, sizeof auth_header, "Authorization: Bearer %s", token);
    const char *headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        auth_header,
        NULL
    };

    KickStream *live_items = out ? calloc(KICK_PAGE_SIZE_MAX, sizeof(KickStream)) : NULL;
    KickStream *offline_items = out ? calloc(KICK_PAGE_SIZE_MAX, sizeof(KickStream)) : NULL;
    int live_count = 0;
    int offline_count = 0;
    s_followed_slugs_count = 0;

    /* 1. First fetch followed live streams: /api/v1/user/livestreams */
    http_buf_t buf_live = {0};
    long status_live = 0;
    int ret_live = http_get("https://kick.com/api/v1/user/livestreams", headers, cancel, &buf_live, &status_live);
    if (ret_live == 0 && status_live == 200 && buf_live.data) {
        json_error_t jerr;
        json_t *root_live = json_loads(buf_live.data, 0, &jerr);
        if (root_live) {
            json_t *arr = json_object_get(root_live, "data");
            if (!arr && json_is_array(root_live)) arr = root_live;
            if (json_is_array(arr)) {
                size_t sz = json_array_size(arr);
                for (size_t i = 0; i < sz && live_count < KICK_PAGE_SIZE_MAX; i++) {
                    if (cancel && *cancel) break;
                    json_t *item = json_array_get(arr, i);
                    if (!json_is_object(item)) continue;
                    if (live_items) {
                        KickStream *st = &live_items[live_count];
                        parse_stream_json(item, st);
                        if (st->channel_slug[0]) {
                            live_count++;
                            int exists = 0;
                            for (int k = 0; k < s_followed_slugs_count; k++) {
                                if (strcasecmp(s_followed_slugs[k], st->channel_slug) == 0) { exists = 1; break; }
                            }
                            if (!exists && s_followed_slugs_count < KICK_FOLLOWED_SLUGS_MAX) {
                                snprintf(s_followed_slugs[s_followed_slugs_count++], 64, "%s", st->channel_slug);
                            }
                        }
                    }
                }
            }
            json_decref(root_live);
        }
    }
    http_buf_free(&buf_live);

    if (cancel && *cancel) {
        if (live_items) free(live_items);
        if (offline_items) free(offline_items);
        return 0;
    }

    /* 2. Then fetch followed channels: /api/v2/channels/followed */
    http_buf_t buf = {0};
    long status = 0;
    int ret = http_get("https://kick.com/api/v2/channels/followed", headers, cancel, &buf, &status);
    if (ret == 0 && status == 200 && buf.data) {
        json_error_t jerr;
        json_t *root = json_loads(buf.data, 0, &jerr);
        if (root) {
            json_t *arr = json_object_get(root, "channels");
            if (!arr) arr = json_object_get(root, "data");
            if (!arr && json_is_array(root)) arr = root;

            if (json_is_array(arr)) {
                size_t sz = json_array_size(arr);
                for (size_t i = 0; i < sz; i++) {
                    if (cancel && *cancel) break;
                    json_t *chan = json_array_get(arr, i);
                    if (!json_is_object(chan)) continue;

                    /* Slug */
                    json_t *j_slug = json_object_get(chan, "channel_slug");
                    if (!j_slug) j_slug = json_object_get(chan, "channelSlug");
                    if (!j_slug) j_slug = json_object_get(chan, "slug");
                    const char *slug_str = json_is_string(j_slug) ? json_string_value(j_slug) : NULL;

                    /* Username */
                    json_t *j_uname = json_object_get(chan, "user_username");
                    if (!j_uname) j_uname = json_object_get(chan, "userUsername");
                    if (!j_uname) j_uname = json_object_get(chan, "username");
                    const char *user_name_str = json_is_string(j_uname) ? json_string_value(j_uname) : NULL;

                    /* User Object */
                    const char *pic_str = NULL;
                    json_t *j_user = json_object_get(chan, "user");
                    if (json_is_object(j_user)) {
                        if (!user_name_str) {
                            json_t *u_name = json_object_get(j_user, "username");
                            if (json_is_string(u_name)) user_name_str = json_string_value(u_name);
                        }
                        json_t *u_pic = json_object_get(j_user, "profile_pic");
                        if (!u_pic) u_pic = json_object_get(j_user, "profilePicture");
                        if (json_is_string(u_pic)) pic_str = json_string_value(u_pic);
                    }
                    if (!pic_str) {
                        json_t *u_pic2 = json_object_get(chan, "profile_pic");
                        if (!u_pic2) u_pic2 = json_object_get(chan, "profilePicture");
                        if (json_is_string(u_pic2)) pic_str = json_string_value(u_pic2);
                    }

                    if (slug_str) {
                        int exists = 0;
                        for (int k = 0; k < s_followed_slugs_count; k++) {
                            if (strcasecmp(s_followed_slugs[k], slug_str) == 0) { exists = 1; break; }
                        }
                        if (!exists && s_followed_slugs_count < KICK_FOLLOWED_SLUGS_MAX) {
                            snprintf(s_followed_slugs[s_followed_slugs_count++], 64, "%s", slug_str);
                        }
                    }

                    if (!out || !live_items || !offline_items || !slug_str) continue;

                    /* Check if already present in live_items from /api/v1/user/livestreams */
                    int already_live = 0;
                    for (int l = 0; l < live_count; l++) {
                        if (strcasecmp(live_items[l].channel_slug, slug_str) == 0) {
                            already_live = 1;
                            break;
                        }
                    }
                    if (already_live) continue;

                    /* Check if this channel is live */
                    json_t *j_ls = json_object_get(chan, "livestream");
                    int is_live = 0;
                    json_t *j_islive = json_object_get(chan, "is_live");
                    if (!j_islive) j_islive = json_object_get(chan, "isLive");
                    if (json_is_boolean(j_islive)) is_live = json_is_true(j_islive);
                    if (json_is_object(j_ls)) is_live = 1;

                    /* Title */
                    json_t *j_title = json_object_get(chan, "session_title");
                    if (!j_title) j_title = json_object_get(chan, "sessionTitle");
                    const char *title_str = json_is_string(j_title) ? json_string_value(j_title) : NULL;

                    /* Category */
                    json_t *j_cat = json_object_get(chan, "category_name");
                    if (!j_cat) j_cat = json_object_get(chan, "categoryName");
                    const char *cat_str = json_is_string(j_cat) ? json_string_value(j_cat) : NULL;

                    /* Viewer count */
                    json_t *j_vc = json_object_get(chan, "viewer_count");
                    if (!j_vc) j_vc = json_object_get(chan, "viewerCount");
                    uint32_t viewers = 0;
                    if (json_is_integer(j_vc)) viewers = (uint32_t)json_integer_value(j_vc);

                    if (is_live && live_count < KICK_PAGE_SIZE_MAX) {
                        KickStream *st = &live_items[live_count++];
                        memset(st, 0, sizeof *st);
                        if (json_is_object(j_ls)) {
                            parse_stream_json(j_ls, st);
                        } else {
                            st->is_live = 1;
                            snprintf(st->session_title, sizeof st->session_title, "%s",
                                     title_str ? title_str : kick_tr("Transmisión en vivo", "Live stream", "Transmissão ao vivo"));
                        }
                        if (slug_str) snprintf(st->channel_slug, sizeof st->channel_slug, "%s", slug_str);
                        if (user_name_str) snprintf(st->username, sizeof st->username, "%s", user_name_str);
                        else if (slug_str) snprintf(st->username, sizeof st->username, "%s", slug_str);
                        if (cat_str && !st->category_name[0]) snprintf(st->category_name, sizeof st->category_name, "%s", cat_str);
                        if (viewers > 0 && st->viewer_count == 0) st->viewer_count = viewers;
                        if (pic_str && !st->profile_pic[0]) snprintf(st->profile_pic, sizeof st->profile_pic, "%s", pic_str);
                        if (pic_str && !st->thumbnail_url[0]) snprintf(st->thumbnail_url, sizeof st->thumbnail_url, "%s", pic_str);
                    } else if (!is_live && offline_count < KICK_PAGE_SIZE_MAX) {
                        KickStream *st = &offline_items[offline_count++];
                        memset(st, 0, sizeof *st);
                        st->is_live = 0;
                        snprintf(st->session_title, sizeof st->session_title, "%s",
                                 title_str ? title_str : kick_tr("Canal fuera de línea", "Channel offline", "Canal offline"));
                        if (slug_str) snprintf(st->channel_slug, sizeof st->channel_slug, "%s", slug_str);
                        if (user_name_str) snprintf(st->username, sizeof st->username, "%s", user_name_str);
                        else if (slug_str) snprintf(st->username, sizeof st->username, "%s", slug_str);
                        if (cat_str) snprintf(st->category_name, sizeof st->category_name, "%s", cat_str);
                        if (pic_str) {
                            snprintf(st->profile_pic, sizeof st->profile_pic, "%s", pic_str);
                            snprintf(st->thumbnail_url, sizeof st->thumbnail_url, "%s", pic_str);
                        }
                        unsigned int h = 5381;
                        for (const char *p = st->channel_slug; *p; p++) h = ((h << 5) + h) + (unsigned char)(*p);
                        st->id = h;
                    }
                }
            }
            json_decref(root);
        }
    }
    http_buf_free(&buf);

    if (out && live_items && offline_items) {
        out->count = 0;
        /* Put live channels first */
        for (int j = 0; j < live_count && out->count < KICK_PAGE_SIZE_MAX; j++) {
            out->items[out->count++] = live_items[j];
        }
        /* Then put offline channels */
        for (int k = 0; k < offline_count && out->count < KICK_PAGE_SIZE_MAX; k++) {
            out->items[out->count++] = offline_items[k];
        }
    }

    if (live_items) free(live_items);
    if (offline_items) free(offline_items);

    s_followed_synced = 1;
    return 0;
}

static volatile int s_sync_thread_running = 0;

static int sync_followed_thread(SceSize args, void *argp) {
    sceKernelChangeThreadPriority(0, 185);
    volatile int cancel = 0;
    kick_api_get_followed(&cancel, NULL);
    s_sync_thread_running = 0;
    return sceKernelExitDeleteThread(0);
}

void kick_api_sync_followed_async(void) {
    if (!kick_auth_is_logged_in()) return;
    if (s_sync_thread_running) return;
    s_sync_thread_running = 1;
    SceUID thid = sceKernelCreateThread("kick_sync_fol", sync_followed_thread,
                                        185, 0x10000, 0, 0, NULL);
    if (thid >= 0) {
        sceKernelStartThread(thid, 0, NULL);
    } else {
        s_sync_thread_running = 0;
    }
}

int kick_api_sync_followed(volatile int *cancel) {
    return kick_api_get_followed(cancel, NULL);
}

int kick_api_is_channel_followed(const char *channel_slug) {
    if (!channel_slug || !*channel_slug) return 0;
    if (!kick_auth_is_logged_in()) return 0;

    for (int i = 0; i < s_followed_slugs_count; i++) {
        if (strcasecmp(s_followed_slugs[i], channel_slug) == 0) return 1;
    }

    if (!s_followed_synced) {
        kick_api_sync_followed_async();
    }
    return 0;
}

static json_t *kick_api_get_json(const char *url, volatile int *cancel) {
    const char *headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        NULL
    };
    http_buf_t buf = {0};
    long status = 0;
    int ret = http_get(url, headers, cancel, &buf, &status);
    if (ret < 0 || status != 200 || !buf.data) {
        http_buf_free(&buf);
        return NULL;
    }
    json_error_t jerr;
    json_t *root = json_loads(buf.data, 0, &jerr);
    http_buf_free(&buf);
    return root;
}

int kick_api_get_video_playback_url(uint64_t channel_id, const char *video_uuid,
                                    volatile int *cancel,
                                    char *out_url, size_t out_cap) {
    if (channel_id == 0 || !video_uuid || !*video_uuid || !out_url || out_cap == 0) return -1;
    out_url[0] = '\0';

    char url[256];
    snprintf(url, sizeof url, "https://web.kick.com/api/v1/channels/%llu/videos/%s",
             (unsigned long long)channel_id, video_uuid);

    json_t *root = kick_api_get_json(url, cancel);
    if (!root) return -1;

    json_t *data = json_object_get(root, "data");
    if (json_is_object(data)) {
        json_t *j_rec = json_object_get(data, "recording_url");
        if (json_is_string(j_rec)) {
            const char *rec = json_string_value(j_rec);
            if (rec && *rec) {
                snprintf(out_url, out_cap, "%s", rec);
            }
        }
    }

    json_decref(root);
    return out_url[0] ? 0 : -1;
}

int kick_api_get_channel_videos(const char *channel_slug, volatile int *cancel,
                                KickStreamList *out) {
    if (!channel_slug || !*channel_slug || !out) return -1;
    memset(out, 0, sizeof *out);

    /* Prefer web.kick.com/api/v1/channels/{id}/videos which returns per-video thumbnails and UUIDs */
    KickChannel ch = {0};
    if (kick_api_get_channel(channel_slug, cancel, &ch) == 0 && ch.id > 0) {
        char url[256];
        snprintf(url, sizeof url, "https://web.kick.com/api/v1/channels/%llu/videos",
                 (unsigned long long)ch.id);
        json_t *root = kick_api_get_json(url, cancel);
        if (root) {
            json_t *data = json_object_get(root, "data");
            if (json_is_array(data)) {
                size_t count = json_array_size(data);
                for (size_t i = 0; i < count && out->count < KICK_PAGE_SIZE_MAX; i++) {
                    if (cancel && *cancel) break;
                    json_t *item = json_array_get(data, i);
                    if (!json_is_object(item)) continue;

                    json_t *j_live = json_object_get(item, "is_live");
                    if (json_is_true(j_live)) continue;

                    KickStream *st = &out->items[out->count];
                    memset(st, 0, sizeof *st);
                    st->channel_id = ch.id;

                    json_t *j_id = json_object_get(item, "id");
                    if (json_is_string(j_id)) {
                        snprintf(st->video_uuid, sizeof st->video_uuid, "%s", json_string_value(j_id));
                    }

                    json_t *j_title = json_object_get(item, "title");
                    if (json_is_string(j_title)) {
                        snprintf(st->session_title, sizeof st->session_title, "%s", json_string_value(j_title));
                    } else {
                        snprintf(st->session_title, sizeof st->session_title, "Video");
                    }

                    snprintf(st->channel_slug, sizeof st->channel_slug, "%s", channel_slug);
                    snprintf(st->username, sizeof st->username, "%s", ch.username[0] ? ch.username : channel_slug);

                    json_t *j_rec = json_object_get(item, "recording_url");
                    if (json_is_string(j_rec) && json_string_value(j_rec)[0]) {
                        snprintf(st->playback_url, sizeof st->playback_url, "%s", json_string_value(j_rec));
                    }

                    json_t *j_th = json_object_get(item, "thumbnail");
                    if (json_is_object(j_th)) {
                        json_t *j_src = json_object_get(j_th, "src");
                        if (json_is_string(j_src)) {
                            snprintf(st->thumbnail_url, sizeof st->thumbnail_url, "%s", json_string_value(j_src));
                        }
                    }

                    json_t *j_views = json_object_get(item, "viewer_count");
                    if (json_is_integer(j_views))
                        st->viewer_count = (uint32_t)json_integer_value(j_views);

                    json_t *j_dur = json_object_get(item, "duration");
                    if (json_is_integer(j_dur)) {
                        st->duration_ms = (uint64_t)json_integer_value(j_dur) * 1000ULL;
                    } else if (json_is_real(j_dur)) {
                        st->duration_ms = (uint64_t)(json_real_value(j_dur) * 1000.0);
                    }

                    st->is_live = 0;
                    out->count++;
                }
                json_decref(root);
                if (out->count > 0) return 0;
            } else {
                json_decref(root);
            }
        }
    }

    char url[256];
    snprintf(url, sizeof url, "https://kick.com/api/v2/channels/%s/videos", channel_slug);

    json_t *root = kick_api_get_json(url, cancel);
    if (!root) return -1;

    if (!json_is_array(root)) {
        json_decref(root);
        return -1;
    }

    size_t count = json_array_size(root);
    for (size_t i = 0; i < count && out->count < KICK_PAGE_SIZE_MAX; i++) {
        if (cancel && *cancel) break;
        json_t *item = json_array_get(root, i);
        if (!json_is_object(item)) continue;

        json_t *j_live = json_object_get(item, "is_live");
        if (json_is_true(j_live)) continue;

        KickStream *st = &out->items[out->count];
        memset(st, 0, sizeof *st);
        st->channel_id = ch.id;

        json_t *j_id = json_object_get(item, "id");
        if (json_is_integer(j_id)) {
            st->id = (uint64_t)json_integer_value(j_id);
        }

        json_t *j_title = json_object_get(item, "session_title");
        if (json_is_string(j_title)) {
            snprintf(st->session_title, sizeof st->session_title, "%s", json_string_value(j_title));
        } else {
            snprintf(st->session_title, sizeof st->session_title, "Video %llu", (unsigned long long)st->id);
        }

        snprintf(st->channel_slug, sizeof st->channel_slug, "%s", channel_slug);
        snprintf(st->username, sizeof st->username, "%s", channel_slug);

        json_t *j_src = json_object_get(item, "source");
        if (json_is_string(j_src)) {
            snprintf(st->playback_url, sizeof st->playback_url, "%s", json_string_value(j_src));
        }

        parse_responsive_url(json_object_get(item, "thumbnail"), st->thumbnail_url, sizeof st->thumbnail_url);

        json_t *j_views = json_object_get(item, "views");
        if (!j_views) j_views = json_object_get(item, "viewer_count");
        if (json_is_integer(j_views))
            st->viewer_count = (uint32_t)json_integer_value(j_views);

        json_t *j_dur = json_object_get(item, "duration");
        if (json_is_integer(j_dur)) {
            st->duration_ms = (uint64_t)json_integer_value(j_dur);
        } else if (json_is_real(j_dur)) {
            st->duration_ms = (uint64_t)json_real_value(j_dur);
        }

        st->is_live = 0;
        out->count++;
    }

    json_decref(root);
    return 0;
}



int kick_api_search(const char *query, volatile int *cancel,
                    KickStreamList *out) {
    if (!query || !*query || !out) return -1;
    memset(out, 0, sizeof *out);

    /* 1. Search channels via searched_word */
    char url[512];
    char *q_esc = http_escape(query);
    snprintf(url, sizeof url, "https://kick.com/api/search?searched_word=%s", q_esc ? q_esc : query);
    free(q_esc);

    json_t *root = kick_api_get_json(url, cancel);
    if (root) {
        json_t *j_channels = json_object_get(root, "channels");
        if (json_is_array(j_channels)) {
            size_t n = json_array_size(j_channels);
            for (size_t i = 0; i < n && out->count < KICK_PAGE_SIZE_MAX - 1; i++) {
                json_t *chan = json_array_get(j_channels, i);
                if (!json_is_object(chan)) continue;

                KickStream *st = &out->items[out->count];
                memset(st, 0, sizeof *st);

                json_t *j_slug = json_object_get(chan, "slug");
                const char *slug_val = json_is_string(j_slug) ? json_string_value(j_slug) : "";
                if (slug_val[0])
                    snprintf(st->channel_slug, sizeof st->channel_slug, "%s", slug_val);

                json_t *j_is_live = json_object_get(chan, "isLive");
                st->is_live = (j_is_live && json_is_true(j_is_live));

                const char *u_val = NULL;
                json_t *j_user = json_object_get(chan, "user");
                if (json_is_object(j_user)) {
                    json_t *u_name = json_object_get(j_user, "username");
                    if (json_is_string(u_name)) {
                        u_val = json_string_value(u_name);
                        snprintf(st->username, sizeof st->username, "%s", u_val);
                    }
                    json_t *u_pic = json_object_get(j_user, "profilePic");
                    if (json_is_string(u_pic)) {
                        snprintf(st->profile_pic, sizeof st->profile_pic, "%s", json_string_value(u_pic));
                        snprintf(st->thumbnail_url, sizeof st->thumbnail_url, "%s", json_string_value(u_pic));
                    }
                }
                if (!st->username[0] && slug_val[0]) snprintf(st->username, sizeof st->username, "%s", slug_val);

                json_t *j_pb = json_object_get(chan, "playback_url");
                if (json_is_string(j_pb))
                    snprintf(st->playback_url, sizeof st->playback_url, "%s", json_string_value(j_pb));

                json_t *j_foll = json_object_get(chan, "followers_count");
                if (json_is_integer(j_foll)) st->viewer_count = (uint32_t)json_integer_value(j_foll);

                snprintf(st->session_title, sizeof st->session_title, "%s", u_val ? u_val : (slug_val[0] ? slug_val : "Channel"));

                /* For live channels, fetch actual live viewer count, title and category */
                if (st->is_live && st->channel_slug[0]) {
                    KickChannel live_ch = {0};
                    if (kick_api_get_channel(st->channel_slug, cancel, &live_ch) == 0 && live_ch.livestream.is_live) {
                        st->viewer_count = live_ch.livestream.viewer_count;
                        if (live_ch.livestream.session_title[0])
                            snprintf(st->session_title, sizeof st->session_title, "%s", live_ch.livestream.session_title);
                        if (live_ch.livestream.category_name[0])
                            snprintf(st->category_name, sizeof st->category_name, "%s", live_ch.livestream.category_name);
                        if (live_ch.livestream.thumbnail_url[0])
                            snprintf(st->thumbnail_url, sizeof st->thumbnail_url, "%s", live_ch.livestream.thumbnail_url);
                        if (live_ch.livestream.playback_url[0])
                            snprintf(st->playback_url, sizeof st->playback_url, "%s", live_ch.livestream.playback_url);
                    }
                } else if (!st->is_live) {
                    st->viewer_count = 0;
                }

                out->count++;
            }
        }
        json_decref(root);
    }

    /* 2. Direct channel fallback if no results from search endpoint */
    if (out->count == 0) {
        KickChannel chan = {0};
        if (kick_api_get_channel(query, cancel, &chan) == 0) {
            KickStream *st = &out->items[out->count];
            memcpy(st, &chan.livestream, sizeof(KickStream));
            snprintf(st->channel_slug, sizeof st->channel_slug, "%s", chan.slug);
            snprintf(st->username, sizeof st->username, "%s", chan.username);
            snprintf(st->profile_pic, sizeof st->profile_pic, "%s", chan.profile_pic);
            if (!st->session_title[0]) {
                snprintf(st->session_title, sizeof st->session_title, "%s", chan.username);
            }
            out->count++;
        }
    }

    return 0;
}

int kick_api_follow_channel(const char *channel_slug) {
    if (!channel_slug || !*channel_slug) return -1;
    if (!kick_auth_is_logged_in()) return -1;
    const char *token = kick_auth_get_token();
    if (!token) return -1;

    char auth_header[1200];
    snprintf(auth_header, sizeof auth_header, "Authorization: Bearer %s", token);
    const char *headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        auth_header,
        NULL
    };
    char url[256];
    snprintf(url, sizeof url, "https://kick.com/api/v2/channels/%s/follow", channel_slug);
    http_buf_t buf = {0};
    long status = 0;
    volatile int cancel = 0;
    int ret = http_post(url, "application/json", "{}", 2, headers, &cancel, &buf, &status);
    http_buf_free(&buf);

    if (ret == 0 && (status == 200 || status == 201 || status == 204)) {
        /* Add to in-memory followed list */
        int exists = 0;
        for (int i = 0; i < s_followed_slugs_count; i++) {
            if (strcasecmp(s_followed_slugs[i], channel_slug) == 0) { exists = 1; break; }
        }
        if (!exists && s_followed_slugs_count < KICK_FOLLOWED_SLUGS_MAX) {
            snprintf(s_followed_slugs[s_followed_slugs_count++], 64, "%s", channel_slug);
        }
        s_followed_synced = 1;
        return 0;
    }
    return -1;
}

typedef struct {
    char slug[64];
} FollowAsyncArg;

static int follow_async_thread(SceSize args, void *argp) {
    sceKernelChangeThreadPriority(0, 185);
    FollowAsyncArg *arg = (FollowAsyncArg *)argp;
    if (arg && arg->slug[0]) {
        kick_api_follow_channel(arg->slug);
    }
    return sceKernelExitDeleteThread(0);
}

int kick_api_follow_channel_async(const char *channel_slug) {
    if (!channel_slug || !*channel_slug) return -1;
    if (!kick_auth_is_logged_in()) return -1;

    /* Optimistically mark followed in memory immediately */
    int exists = 0;
    for (int i = 0; i < s_followed_slugs_count; i++) {
        if (strcasecmp(s_followed_slugs[i], channel_slug) == 0) { exists = 1; break; }
    }
    if (!exists && s_followed_slugs_count < KICK_FOLLOWED_SLUGS_MAX) {
        snprintf(s_followed_slugs[s_followed_slugs_count++], 64, "%s", channel_slug);
    }
    s_followed_synced = 1;

    FollowAsyncArg arg = {0};
    snprintf(arg.slug, sizeof arg.slug, "%s", channel_slug);
    SceUID thid = sceKernelCreateThread("kick_fol_async", follow_async_thread,
                                        185, 0x10000, 0, 0, NULL);
    if (thid >= 0) {
        sceKernelStartThread(thid, sizeof(FollowAsyncArg), &arg);
        return 0;
    }
    return -1;
}

int kick_api_unfollow_channel(const char *channel_slug) {
    if (!channel_slug || !*channel_slug) return -1;
    if (!kick_auth_is_logged_in()) return -1;
    const char *token = kick_auth_get_token();
    if (!token) return -1;

    char auth_header[1200];
    snprintf(auth_header, sizeof auth_header, "Authorization: Bearer %s", token);
    const char *headers[] = {
        "Accept: application/json",
        "x-app-platform: Android",
        "x-app-version: 39.6.27",
        auth_header,
        NULL
    };
    char url[256];
    snprintf(url, sizeof url, "https://kick.com/api/v2/channels/%s/follow", channel_slug);
    http_buf_t buf = {0};
    long status = 0;
    volatile int cancel = 0;
    int ret = http_delete(url, headers, &cancel, &buf, &status);
    http_buf_free(&buf);

    if (ret == 0 && (status == 200 || status == 204)) {
        /* Remove from in-memory followed list */
        for (int i = 0; i < s_followed_slugs_count; i++) {
            if (strcasecmp(s_followed_slugs[i], channel_slug) == 0) {
                memmove(&s_followed_slugs[i], &s_followed_slugs[i + 1],
                        (s_followed_slugs_count - 1 - i) * sizeof(s_followed_slugs[0]));
                s_followed_slugs_count--;
                break;
            }
        }
        return 0;
    }
    return -1;
}

static int unfollow_async_thread(SceSize args, void *argp) {
    sceKernelChangeThreadPriority(0, 185);
    FollowAsyncArg *arg = (FollowAsyncArg *)argp;
    if (arg && arg->slug[0]) {
        kick_api_unfollow_channel(arg->slug);
    }
    return sceKernelExitDeleteThread(0);
}

int kick_api_unfollow_channel_async(const char *channel_slug) {
    if (!channel_slug || !*channel_slug) return -1;
    if (!kick_auth_is_logged_in()) return -1;

    /* Optimistically remove from in-memory followed list */
    for (int i = 0; i < s_followed_slugs_count; i++) {
        if (strcasecmp(s_followed_slugs[i], channel_slug) == 0) {
            memmove(&s_followed_slugs[i], &s_followed_slugs[i + 1],
                    (s_followed_slugs_count - 1 - i) * sizeof(s_followed_slugs[0]));
            s_followed_slugs_count--;
            break;
        }
    }

    FollowAsyncArg arg = {0};
    snprintf(arg.slug, sizeof arg.slug, "%s", channel_slug);
    SceUID thid = sceKernelCreateThread("kick_unf_async", unfollow_async_thread,
                                        185, 0x10000, 0, 0, NULL);
    if (thid >= 0) {
        sceKernelStartThread(thid, sizeof(FollowAsyncArg), &arg);
        return 0;
    }
    return -1;
}

int kick_api_get_channel_clips(const char *channel_slug, volatile int *cancel,
                               KickStreamList *out) {
    if (!channel_slug || !*channel_slug || !out) return -1;
    memset(out, 0, sizeof *out);

    char url[256];
    snprintf(url, sizeof url, "https://kick.com/api/v2/channels/%s/clips", channel_slug);

    json_t *root = kick_api_get_json(url, cancel);
    if (!root) return -1;

    json_t *clips = json_object_get(root, "clips");
    if (!json_is_array(clips)) {
        json_decref(root);
        return -1;
    }

    size_t count = json_array_size(clips);
    for (size_t i = 0; i < count && out->count < KICK_PAGE_SIZE_MAX; i++) {
        if (cancel && *cancel) break;
        json_t *item = json_array_get(clips, i);
        if (!json_is_object(item)) continue;

        KickStream *st = &out->items[out->count];
        memset(st, 0, sizeof *st);

        json_t *j_title = json_object_get(item, "title");
        if (json_is_string(j_title)) {
            snprintf(st->session_title, sizeof st->session_title, "%s", json_string_value(j_title));
        } else {
            snprintf(st->session_title, sizeof st->session_title, "Clip");
        }

        snprintf(st->channel_slug, sizeof st->channel_slug, "%s", channel_slug);
        snprintf(st->username, sizeof st->username, "%s", channel_slug);

        json_t *j_src = json_object_get(item, "clip_url");
        if (!json_is_string(j_src)) j_src = json_object_get(item, "video_url");
        if (json_is_string(j_src)) {
            snprintf(st->playback_url, sizeof st->playback_url, "%s", json_string_value(j_src));
        }

        json_t *j_th = json_object_get(item, "thumbnail_url");
        if (json_is_string(j_th)) {
            snprintf(st->thumbnail_url, sizeof st->thumbnail_url, "%s", json_string_value(j_th));
        }

        json_t *j_views = json_object_get(item, "views");
        if (!j_views) j_views = json_object_get(item, "view_count");
        if (json_is_integer(j_views)) st->viewer_count = (uint32_t)json_integer_value(j_views);

        json_t *j_dur = json_object_get(item, "duration");
        if (json_is_integer(j_dur)) {
            st->duration_ms = (uint64_t)json_integer_value(j_dur) * 1000ULL;
        } else if (json_is_real(j_dur)) {
            st->duration_ms = (uint64_t)(json_real_value(j_dur) * 1000.0);
        }

        st->is_live = 0;
        if (st->playback_url[0]) out->count++;
    }

    json_decref(root);
    return 0;
}
