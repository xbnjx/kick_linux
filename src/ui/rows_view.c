/* Kick Vita — Row rendering implementation */
#include "ui/rows_view.h"
#include "app.h"
#include "ui/thumbs.h"
#include "ui/strings.h"
#include "ui/ui.h"

#include <stdio.h>
#include <string.h>

#define ROW_H 96
#define THUMB_W 152
#define THUMB_H 85

static void format_viewers(uint32_t viewers, char *out, size_t cap) {
    const char *vword = kick_is_en() ? "viewers" : "espectadores";
    if (viewers >= 1000000) {
        snprintf(out, cap, "%.1fM %s", (double)viewers / 1000000.0, vword);
    } else if (viewers >= 1000) {
        snprintf(out, cap, "%.1fk %s", (double)viewers / 1000.0, vword);
    } else if (viewers > 0) {
        snprintf(out, cap, "%u %s", viewers, vword);
    } else {
        snprintf(out, cap, "%s", kick_tr("En vivo", "Live", "Ao vivo"));
    }
}

void draw_stream_row(const KickStream *stream, int y, int selected) {
    if (selected) {
        vt_ui_rect(8, y, VT_SCREEN_W - 16, ROW_H - 4, VT_COLOR_FOCUS);
        vt_ui_rect(8, y, 4, ROW_H - 4, VT_COLOR_ACCENT);
    } else {
        vt_ui_rect(8, y, VT_SCREEN_W - 16, ROW_H - 4, VT_COLOR_SURFACE);
    }

    const char *img_url = stream->thumbnail_url[0] ? stream->thumbnail_url : stream->profile_pic;
    uint64_t h = 14695981039346656037ULL;
    for (const unsigned char *p = (const unsigned char *)img_url; *p; p++) {
        h ^= *p;
        h *= 1099511628211ULL;
    }
    char key[128];
    snprintf(key, sizeof key, "th_%016llx", (unsigned long long)h);
    vita2d_texture *thumb = vt_thumbs_get(key, img_url);
    int tx = 24, ty = y + (ROW_H - 4 - THUMB_H) / 2;

    if (thumb && vita2d_texture_get_width(thumb) > 0 && vita2d_texture_get_height(thumb) > 0) {
        float sx = (float)THUMB_W / vita2d_texture_get_width(thumb);
        float sy = (float)THUMB_H / vita2d_texture_get_height(thumb);
        vita2d_draw_texture_scale(thumb, (float)tx, (float)ty, sx, sy);
    } else {
        vt_ui_rect(tx, ty, THUMB_W, THUMB_H, VT_COLOR_RAISED);
    }

    /* Live badge */
    if (stream->is_live) {
        vt_ui_rect(tx + 6, ty + 6, 38, 18, VT_COLOR_DANGER);
        vt_ui_text(tx + 10, ty + 5, VT_COLOR_TEXT, 0.70f, "LIVE");
    }

    int text_x = tx + THUMB_W + 16;
    int text_w = selected ? (VT_SCREEN_W - text_x - 56) : (VT_SCREEN_W - text_x - 24);

    if (selected) {
        float cw = vt_ui_btn_icon_width(VT_BTN_CROSS, 22.0f);
        vt_ui_draw_btn_icon(VT_BTN_CROSS, (float)(VT_SCREEN_W - 20 - (int)cw), (float)(y + (ROW_H - 4 - 22) / 2), 22.0f);
    }

    /* Stream Title */
    const char *title = stream->session_title[0] ? stream->session_title : stream->username;
    vt_ui_text_clipped(text_x, y + 8, VT_COLOR_TEXT, 1.0f, text_w, title);

    /* Streamer Name */
    vt_ui_text_clipped(text_x, y + 36, VT_COLOR_ACCENT, 0.85f, text_w, stream->username);

    /* Category & Viewers (Only show viewers for live streams) */
    char subtext[256];
    char vstr[64];
    if (stream->is_live) {
        format_viewers(stream->viewer_count, vstr, sizeof vstr);
        if (stream->category_name[0]) {
            snprintf(subtext, sizeof subtext, "%s • %s", stream->category_name, vstr);
        } else {
            snprintf(subtext, sizeof subtext, "%s", vstr);
        }
    } else {
        char dur_str[32] = {0};
        if (stream->duration_ms > KICK_VOD_MAX_DURATION_MS) {
            snprintf(dur_str, sizeof dur_str, "> 48h (Límite superado)");
        } else if (stream->duration_ms > 0) {
            unsigned total_s = (unsigned)(stream->duration_ms / 1000);
            unsigned h = total_s / 3600;
            unsigned m = (total_s % 3600) / 60;
            unsigned s = total_s % 60;
            if (h > 0) snprintf(dur_str, sizeof dur_str, "%02u:%02u:%02u", h, m, s);
            else snprintf(dur_str, sizeof dur_str, "%02u:%02u", m, s);
        }

        if (stream->category_name[0] && dur_str[0]) {
            snprintf(subtext, sizeof subtext, "%s • %s", stream->category_name, dur_str);
        } else if (dur_str[0]) {
            snprintf(subtext, sizeof subtext, "%s", dur_str);
        } else if (stream->category_name[0]) {
            snprintf(subtext, sizeof subtext, "%s", stream->category_name);
        } else {
            subtext[0] = '\0';
        }
    }
    if (subtext[0]) {
        vt_ui_text_clipped(text_x, y + 58, VT_COLOR_MUTED, 0.80f, text_w, subtext);
    }
}

void draw_category_row(const KickCategory *cat, int y, int selected) {
    if (selected) {
        vt_ui_rect(8, y, VT_SCREEN_W - 16, 68, VT_COLOR_FOCUS);
        vt_ui_rect(8, y, 4, 68, VT_COLOR_ACCENT);
    } else {
        vt_ui_rect(8, y, VT_SCREEN_W - 16, 68, VT_COLOR_SURFACE);
    }
    vt_ui_text_clipped(24, y + 10, VT_COLOR_TEXT, 1.0f, VT_SCREEN_W - 48, cat->name);

    char vstr[64];
    format_viewers(cat->viewers, vstr, sizeof vstr);
    vt_ui_text_clipped(24, y + 36, VT_COLOR_MUTED, 0.85f, VT_SCREEN_W - 48, vstr);
}

void draw_empty_home(int list_top_y, int logged_in) {
    int y = list_top_y + 80;
    vt_ui_text(VT_SCREEN_W / 2 - 130, y, VT_COLOR_TEXT, 1.1f,
               kick_is_en() ? "No live streams found" : "No se encontraron streams");
    vt_ui_text(VT_SCREEN_W / 2 - 160, y + 35, VT_COLOR_MUTED, 0.85f,
               kick_is_en() ? "Tap the screen to search or explore channels" : "Toca la pantalla para buscar o explorar canales");
}
