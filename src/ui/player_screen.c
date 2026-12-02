/* Kick Vita — Fullscreen video player implementation */
#include "ui/player_screen.h"
#include "app.h"
#include "log.h"
#include "store.h"
#include "media/vita_decoder.h"
#include "ui/player_quality_switch.h"
#include "ui/touch.h"
#include "ui/ui.h"
#include "ui/strings.h"
#include "kick/kick_api.h"
#include "kick/kick_auth.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <psp2/ctrl.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/kernel/processmgr.h>

#ifdef __linux__
extern int kick_linux_poll_mouse_moved(void);
extern void kick_linux_set_fullscreen(int fs);
extern int kick_linux_is_fullscreen(void);
#endif

#define HUD_TIMEOUT_US (4000ULL * 1000ULL)

typedef struct {
    const KickStream *stream;
    int quality;
    int volume;
    int start_paused;
    uint64_t start_position_ms;
    volatile int *cancel;
    PlayerSource *source;
    VtDecoderPlayer **player;
    int result;
} OpenTask;

static int open_task_fn(void *arg) {
    OpenTask *t = arg;
    t->result = open_source_blocking(t->stream, t->quality, t->volume,
                                     t->start_paused, t->start_position_ms,
                                     t->cancel, t->source, t->player);
    return t->result;
}

static void format_time_ms(uint64_t ms, char *out, size_t cap) {
    unsigned total_s = (unsigned)(ms / 1000);
    unsigned h = total_s / 3600;
    unsigned m = (total_s % 3600) / 60;
    unsigned s = total_s % 60;
    if (h > 0) {
        snprintf(out, cap, "%02u:%02u:%02u", h, m, s);
    } else {
        snprintf(out, cap, "%02u:%02u", m, s);
    }
}

void player_screen_run(const KickStream *stream) {
    if (!stream) return;

    if (!stream->is_live && stream->duration_ms > KICK_VOD_MAX_DURATION_MS) {
        vt_ui_toast(kick_tr("No se puede reproducir este VOD porque supera el límite del reproductor",
                            "Cannot play this VOD because it exceeds the player limit",
                            "Não é possível reproduzir este VOD porque excede o limite do reprodutor"),
                    kick_tr("El límite máximo de reproducción es 47h:59m:59s",
                            "Maximum playback limit is 47h:59m:59s",
                            "O limite máximo de reprodução é 47h:59m:59s"), 180);
        return;
    }

    /* Add to history */
    kick_store_history_add(stream);

    volatile int cancel = 0;
    PlayerSource sources[2] = {0};
    int current_source_idx = 0;
    VtDecoderPlayer *player = NULL;

    int current_quality = kick_store_get_quality();
    if (current_quality <= 0 || (current_quality != 1080 && current_quality != 720 && current_quality != 480 && current_quality != 360 && current_quality != 240 && current_quality != 144)) {
        current_quality = 360;
    }

    int volume = 100;

    OpenTask task = {
        .stream = stream,
        .quality = current_quality,
        .volume = volume,
        .start_paused = 0,
        .start_position_ms = 0,
        .cancel = &cancel,
        .source = &sources[current_source_idx],
        .player = &player,
        .result = -1
    };

    vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
    if (cancel || !player || task.result < 0) {
        if (!cancel) {
            if (!vt_decoder_available()) {
                vt_ui_toast(kick_tr("Faltan librerías o plugins de VLC", "Missing VLC libraries or plugins", "Faltam bibliotecas ou plugins do VLC"),
                            kick_tr("Instala vlc-plugin-base y vlc-plugin-video-output", "Install vlc-plugin-base and vlc-plugin-video-output", "Instale vlc-plugin-base e vlc-plugin-video-output"), 150);
            } else {
                vt_ui_toast("No se pudo reproducir el contenido", stream->username, 90);
            }
        }
        player_source_term(&sources[current_source_idx]);
        return;
    }

    VtDecoderPlayerStatus initial_status = {0};
    vt_decoder_get_status(player, &initial_status);
    if (!stream->is_live && initial_status.duration_ms > KICK_VOD_MAX_DURATION_MS) {
        vt_decoder_destroy(player);
        player = NULL;
        player_source_term(&sources[current_source_idx]);
        vt_ui_toast(kick_tr("No se puede reproducir este VOD porque supera el límite del reproductor",
                            "Cannot play this VOD because it exceeds the player limit",
                            "Não é possível reproduzir este VOD porque excede o limite do reprodutor"),
                    kick_tr("El límite máximo de reproducción es 47h:59m:59s",
                            "Maximum playback limit is 47h:59m:59s",
                            "O limite máximo de reprodução é 47h:59m:59s"), 180);
        return;
    }

    int hud_visible = 1;
    uint64_t last_hud_active_us = sceKernelGetProcessTimeWide();
    SceCtrlData old_pad = {0};
    int paused = 0;
    int is_following = kick_auth_is_logged_in() ? kick_api_is_channel_followed(stream->channel_slug) : 0;

    /* Check if viewing own channel/stream */
    const KickAuthUser *me = kick_auth_get_user();
    int is_me = 0;
    if (me && me->username[0]) {
        if (strcasecmp(me->username, stream->channel_slug) == 0 ||
            strcasecmp(me->username, stream->username) == 0) {
            is_me = 1;
        }
    }

    /* Scrubber state for 1:1 finger tracking */
    int is_scrubbing = 0;
    int was_playing_before_scrub = 0;
    int scrub_just_finished = 0;
    uint64_t scrub_preview_ms = 0;

    int quality_menu_open = 0;
    static const int q_values[] = { 1080, 720, 480, 360, 240, 144 };
    #define QUALITY_OPTION_COUNT 6
    int quality_sel = 1;
    for (int i = 0; i < QUALITY_OPTION_COUNT; i++) {
        if (q_values[i] == current_quality) { quality_sel = i; break; }
    }

    while (1) {
        /* Prevent sleep during playback */
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);

        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        UiTouchEvent ev;
        unsigned int ev_flags = ui_touch_poll(&ev);

        unsigned int pressed = pad.buttons & ~old_pad.buttons;
        old_pad = pad;

        uint64_t now_us = sceKernelGetProcessTimeWide();

#ifdef __linux__
        if (kick_linux_poll_mouse_moved()) {
            hud_visible = 1;
            last_hud_active_us = now_us;
        }
#endif

        /* Shared top-bar button layout (used by both hit-testing and drawing) */
        const char *exit_txt = kick_tr("Salir", "Exit", "Sair");
        int etw = vt_ui_text_width(0.85f, exit_txt);
        float cir_sz = 18.0f;
        float cir_w = vt_ui_btn_icon_width(VT_BTN_CIRCLE, cir_sz);
        int gap_x = (cir_w > 0.0f) ? 6 : 0;
        int xbw = (int)cir_w + gap_x + etw + 24;
        int xbx = VT_SCREEN_W - 14 - xbw;
        int xby = 12, xbh = 36;

        int fsbw = 44, fsbh = 36;
        int fsbx = xbx - 10 - fsbw;
        int fsby = 12;

        int qbw = 92, qbh = 36;
        int qbx = fsbx - 10 - qbw;
        int qby = 12;

        int fbw = 145, fbh = 36;
        int fbx = qbx - 10 - fbw;
        int fby = 12;

        int cbtn_w = 90, cbtn_h = 84;
        int cp_x = VT_SCREEN_W / 2 - cbtn_w - 24;
        int cr_x = VT_SCREEN_W / 2 + 24;
        int cbtn_y = (VT_SCREEN_H - cbtn_h) / 2;

        int track_x = 200;
        int track_w = VT_SCREEN_W - 25 - track_x;
        if (track_w < 100) track_w = 100;

        VtDecoderPlayerStatus status = {0};
        if (player) {
            vt_decoder_get_status(player, &status);
            if (!stream->is_live && stream->duration_ms > 0 && status.duration_ms < stream->duration_ms) {
                status.duration_ms = stream->duration_ms;
            }
            if (!stream->is_live && status.duration_ms > KICK_VOD_MAX_DURATION_MS) {
                vt_decoder_destroy(player);
                player = NULL;
                player_source_term(&sources[current_source_idx]);
                vt_ui_toast(kick_tr("No se puede reproducir este VOD porque supera el límite del reproductor",
                                    "Cannot play this VOD because it exceeds the player limit",
                                    "Não é possível reproduzir este VOD porque excede o limite do reprodutor"),
                            kick_tr("El límite máximo de reproducción es 47h:59m:59s",
                                    "Maximum playback limit is 47h:59m:59s",
                                    "O limite máximo de reprodução é 47h:59m:59s"), 180);
                return;
            }
        }

        /* 1. Touch Events Handling */
        if (quality_menu_open) {
            if (ev_flags & UI_TOUCH_EVENT_TAP) {
                last_hud_active_us = now_us;
                int mw = 440, mh = 332;
                int mx = (VT_SCREEN_W - mw) / 2;
                int my = (VT_SCREEN_H - mh) / 2;
                if (ev.x >= mx && ev.x <= mx + mw && ev.y >= my + 55 && ev.y <= my + 55 + QUALITY_OPTION_COUNT * 44) {
                    int clicked_sel = (ev.y - (my + 55)) / 44;
                    if (clicked_sel >= 0 && clicked_sel < QUALITY_OPTION_COUNT) {
                        quality_sel = clicked_sel;
                        pressed |= SCE_CTRL_CROSS;
                    }
                } else if (ev.x < mx || ev.x > mx + mw || ev.y < my || ev.y > my + mh) {
                    quality_menu_open = 0;
                }
            }
        } else {
            if (ev_flags & UI_TOUCH_EVENT_DOWN) {
                /* Seekbar drag start (for VOD) */
                if (!quality_menu_open && hud_visible && !stream->is_live && status.duration_ms > 0 &&
                    ev.y >= VT_SCREEN_H - 56 && ev.y <= VT_SCREEN_H &&
                    ev.x >= track_x - 15 && ev.x <= track_x + track_w + 15) {
                    is_scrubbing = 1;
                    was_playing_before_scrub = !paused;
                    if (was_playing_before_scrub) {
                        vt_decoder_set_paused(player, 1);
                    }
                    int rel_x = ev.x - track_x;
                    if (rel_x < 0) rel_x = 0;
                    if (rel_x > track_w) rel_x = track_w;
                    scrub_preview_ms = (uint64_t)rel_x * status.duration_ms / (uint64_t)track_w;
                    hud_visible = 1;
                    last_hud_active_us = now_us;
                }
            }
            else if (is_scrubbing && (ev_flags & (UI_TOUCH_EVENT_MOVE | UI_TOUCH_EVENT_HOLD))) {
                if (status.duration_ms > 0) {
                    int rel_x = ev.x - track_x;
                    if (rel_x < 0) rel_x = 0;
                    if (rel_x > track_w) rel_x = track_w;
                    scrub_preview_ms = (uint64_t)rel_x * status.duration_ms / (uint64_t)track_w;
                    hud_visible = 1;
                    last_hud_active_us = now_us;
                }
            }
            else if (is_scrubbing && (ev_flags & UI_TOUCH_EVENT_UP)) {
                if (status.duration_ms > 0) {
                    int rel_x = ev.x - track_x;
                    if (rel_x < 0) rel_x = 0;
                    if (rel_x > track_w) rel_x = track_w;
                    scrub_preview_ms = (uint64_t)rel_x * status.duration_ms / (uint64_t)track_w;
                    if (was_playing_before_scrub) {
                        vt_decoder_set_paused(player, 0);
                    }
                    vt_decoder_seek(player, scrub_preview_ms);
                } else if (was_playing_before_scrub) {
                    vt_decoder_set_paused(player, 0);
                }
                is_scrubbing = 0;
                scrub_just_finished = 1;
                hud_visible = 1;
                last_hud_active_us = now_us;
            }

            if (ev_flags & UI_TOUCH_EVENT_TAP) {
                if (scrub_just_finished) {
                    scrub_just_finished = 0;
                } else {
                    last_hud_active_us = now_us;

                    if (hud_visible) {
                        /* Exit button */
                        if (ev.x >= xbx && ev.x <= xbx + xbw && ev.y >= xby && ev.y <= xby + xbh) {
                            break;
                        }
#ifdef __linux__
                        /* Fullscreen button */
                        else if (ev.x >= fsbx && ev.x <= fsbx + fsbw && ev.y >= fsby && ev.y <= fsby + fsbh) {
                            kick_linux_set_fullscreen(!kick_linux_is_fullscreen());
                        }
#endif
                        /* Follow / Unfollow button - only if not own channel */
                        else if (!is_me && ev.x >= fbx && ev.x <= fbx + fbw && ev.y >= fby && ev.y <= fby + fbh) {
                            if (!kick_auth_is_logged_in()) {
                                vt_ui_toast(kick_tr("Inicia sesión para seguir", "Sign in to follow", "Inicie sessão para seguir"), stream->username, 60);
                            } else if (!is_following) {
                                kick_api_follow_channel_async(stream->channel_slug);
                                is_following = 1;
                                vt_ui_toast(kick_tr("Siguiendo a", "Following", "Seguindo"), stream->username, 45);

                                /* Reconnect stream to refresh session state (only for live streams) */
                                if (stream->is_live) {
                                    if (player) {
                                        vt_decoder_destroy(player);
                                        player = NULL;
                                    }
                                    player_source_term(&sources[current_source_idx]);
                                    task.quality = current_quality;
                                    task.start_position_ms = 0;
                                    task.start_paused = 0;
                                    task.result = -1;
                                    vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
                                    if (cancel || !player || task.result < 0) {
                                        player_source_term(&sources[current_source_idx]);
                                        return;
                                    }
                                    last_hud_active_us = sceKernelGetProcessTimeWide();
                                }
                            } else {
                                kick_api_unfollow_channel_async(stream->channel_slug);
                                is_following = 0;
                                vt_ui_toast(kick_tr("Dejaste de seguir a", "Unfollowed", "Deixou de seguir"), stream->username, 45);

                                /* Reconnect stream to refresh session state (only for live streams) */
                                if (stream->is_live) {
                                    if (player) {
                                        vt_decoder_destroy(player);
                                        player = NULL;
                                    }
                                    player_source_term(&sources[current_source_idx]);
                                    task.quality = current_quality;
                                    task.start_position_ms = 0;
                                    task.start_paused = 0;
                                    task.result = -1;
                                    vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
                                    if (cancel || !player || task.result < 0) {
                                        player_source_term(&sources[current_source_idx]);
                                        return;
                                    }
                                    last_hud_active_us = sceKernelGetProcessTimeWide();
                                }
                            }
                        }
                        /* Quality button */
                        else if (ev.x >= qbx && ev.x <= qbx + qbw && ev.y >= qby && ev.y <= qby + qbh) {
                            quality_menu_open = 1;
                            for (int i = 0; i < QUALITY_OPTION_COUNT; i++) {
                                if (q_values[i] == current_quality) { quality_sel = i; break; }
                            }
                            hud_visible = 1;
                        }
                        /* Center touch controls: Play/Pause (START) and Reload (SELECT) */
                        else if (ev.x >= cp_x && ev.x <= cp_x + cbtn_w && ev.y >= cbtn_y && ev.y <= cbtn_y + cbtn_h) {
                            paused = !paused;
                            vt_decoder_set_paused(player, paused);
                        }
                        else if (ev.x >= cr_x && ev.x <= cr_x + cbtn_w && ev.y >= cbtn_y && ev.y <= cbtn_y + cbtn_h) {
                            uint64_t resume_pos = 0;
                            if (!stream->is_live) {
                                resume_pos = is_scrubbing ? scrub_preview_ms : status.position_ms;
                            }
                            if (player) {
                                vt_decoder_destroy(player);
                                player = NULL;
                            }
                            player_source_term(&sources[current_source_idx]);
                            task.quality = current_quality;
                            task.start_position_ms = resume_pos;
                            task.start_paused = paused;
                            task.result = -1;
                            vt_ui_run_task(kick_tr("Recargando señal...", "Reloading stream...", "Recarregando sinal..."), open_task_fn, &task, &cancel);
                            if (cancel || !player || task.result < 0) {
                                if (!cancel) vt_ui_toast(kick_tr("Error al recargar stream", "Error reloading stream", "Erro ao recarregar stream"), stream->username, 60);
                                player_source_term(&sources[current_source_idx]);
                                return;
                            }
                            last_hud_active_us = sceKernelGetProcessTimeWide();
                            vt_ui_toast(kick_tr("Señal recargada", "Stream reloaded", "Sinal recarregado"), stream->username, 40);
                        }
                        else {
                            hud_visible = !hud_visible;
                        }
                    } else {
                        hud_visible = 1;
                    }
                }
            }
        }

        /* 2. Physical Buttons Handling */
        if (quality_menu_open) {
            if (pressed & SCE_CTRL_UP) {
                quality_sel = (quality_sel > 0) ? quality_sel - 1 : QUALITY_OPTION_COUNT - 1;
                last_hud_active_us = now_us;
            } else if (pressed & SCE_CTRL_DOWN) {
                quality_sel = (quality_sel < QUALITY_OPTION_COUNT - 1) ? quality_sel + 1 : 0;
                last_hud_active_us = now_us;
            } else if (pressed & (SCE_CTRL_CIRCLE | SCE_CTRL_TRIANGLE)) {
                quality_menu_open = 0;
                last_hud_active_us = now_us;
            } else if (pressed & SCE_CTRL_CROSS) {
                int target_q = (quality_sel >= 0 && quality_sel < QUALITY_OPTION_COUNT) ? q_values[quality_sel] : 360;
                quality_menu_open = 0;
                if (target_q != current_quality) {
                    current_quality = target_q;
                    kick_store_set_quality(current_quality);

                    uint64_t current_pos_ms = 0;
                    if (player) {
                        VtDecoderPlayerStatus cur_st = {0};
                        vt_decoder_get_status(player, &cur_st);
                        current_pos_ms = cur_st.position_ms;
                        vt_decoder_destroy(player);
                        player = NULL;
                    }
                    player_source_term(&sources[current_source_idx]);

                    task.quality = current_quality;
                    task.volume = volume;
                    task.start_paused = paused;
                    task.start_position_ms = stream->is_live ? 0 : current_pos_ms;
                    task.result = -1;

                    char qmsg[64];
                    if (stream->is_live) {
                        if (current_quality == 1080) snprintf(qmsg, sizeof qmsg, "Reconectando en 1080p...");
                        else if (current_quality == 720) snprintf(qmsg, sizeof qmsg, "Reconectando en 720p...");
                        else snprintf(qmsg, sizeof qmsg, "Reconectando en %dp...", current_quality);
                    } else {
                        if (current_quality == 1080) snprintf(qmsg, sizeof qmsg, kick_tr("Cambiando a 1080p...", "Switching to 1080p...", "Mudando para 1080p..."));
                        else if (current_quality == 720) snprintf(qmsg, sizeof qmsg, kick_tr("Cambiando a 720p...", "Switching to 720p...", "Mudando para 720p..."));
                        else snprintf(qmsg, sizeof qmsg, kick_tr("Cambiando a %dp...", "Switching to %dp...", "Mudando para %dp..."), current_quality);
                    }

                    vt_ui_run_task(qmsg, open_task_fn, &task, &cancel);
                    if (cancel || !player || task.result < 0) {
                        if (!cancel) vt_ui_toast(kick_tr("Error al cambiar resolución", "Error changing resolution", "Erro ao mudar resolução"), stream->username, 60);
                        player_source_term(&sources[current_source_idx]);
                        return;
                    }
                    last_hud_active_us = sceKernelGetProcessTimeWide();
                }
            }
        } else {
            if (pressed & SCE_CTRL_CIRCLE) {
                break;
            }

            if (!is_me && (pressed & SCE_CTRL_SQUARE)) {
                hud_visible = 1;
                last_hud_active_us = now_us;
                if (!kick_auth_is_logged_in()) {
                    vt_ui_toast(kick_tr("Inicia sesión para seguir", "Sign in to follow", "Inicie sessão para seguir"), stream->username, 60);
                } else if (!is_following) {
                    kick_api_follow_channel_async(stream->channel_slug);
                    is_following = 1;
                    vt_ui_toast(kick_tr("Siguiendo a", "Following", "Seguindo"), stream->username, 45);

                    /* Reconnect stream to refresh session state (only for live streams) */
                    if (stream->is_live) {
                        if (player) {
                            vt_decoder_destroy(player);
                            player = NULL;
                        }
                        player_source_term(&sources[current_source_idx]);
                        task.quality = current_quality;
                        task.start_position_ms = 0;
                        task.start_paused = 0;
                        task.result = -1;
                        vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
                        if (cancel || !player || task.result < 0) {
                            player_source_term(&sources[current_source_idx]);
                            return;
                        }
                        last_hud_active_us = sceKernelGetProcessTimeWide();
                    }
                } else {
                    kick_api_unfollow_channel_async(stream->channel_slug);
                    is_following = 0;
                    vt_ui_toast(kick_tr("Dejaste de seguir a", "Unfollowed", "Deixou de seguir"), stream->username, 45);

                    /* Reconnect stream to refresh session state (only for live streams) */
                    if (stream->is_live) {
                        if (player) {
                            vt_decoder_destroy(player);
                            player = NULL;
                        }
                        player_source_term(&sources[current_source_idx]);
                        task.quality = current_quality;
                        task.start_position_ms = 0;
                        task.start_paused = 0;
                        task.result = -1;
                        vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
                        if (cancel || !player || task.result < 0) {
                            player_source_term(&sources[current_source_idx]);
                            return;
                        }
                        last_hud_active_us = sceKernelGetProcessTimeWide();
                    }
                }
            }

            if (pressed & (SCE_CTRL_CROSS | SCE_CTRL_START)) {
                paused = !paused;
                vt_decoder_set_paused(player, paused);
                hud_visible = 1;
                last_hud_active_us = now_us;
            }

            if (!stream->is_live && status.duration_ms > 0) {
                if (pressed & SCE_CTRL_LEFT) {
                    uint64_t new_pos = (status.position_ms > 10000) ? (status.position_ms - 10000) : 0;
                    vt_decoder_seek(player, new_pos);
                    hud_visible = 1;
                    last_hud_active_us = now_us;
                } else if (pressed & SCE_CTRL_RIGHT) {
                    uint64_t new_pos = status.position_ms + 10000;
                    if (new_pos > status.duration_ms) new_pos = status.duration_ms;
                    vt_decoder_seek(player, new_pos);
                    hud_visible = 1;
                    last_hud_active_us = now_us;
                }
            }

            if (pressed & SCE_CTRL_SELECT) {
                uint64_t resume_pos = 0;
                if (!stream->is_live) {
                    resume_pos = is_scrubbing ? scrub_preview_ms : status.position_ms;
                }
                if (player) {
                    vt_decoder_destroy(player);
                    player = NULL;
                }
                player_source_term(&sources[current_source_idx]);
                task.quality = current_quality;
                task.start_position_ms = resume_pos;
                task.start_paused = paused;
                task.result = -1;
                vt_ui_run_task(kick_tr("Recargando señal...", "Reloading stream...", "Recarregando sinal..."), open_task_fn, &task, &cancel);
                if (cancel || !player || task.result < 0) {
                    if (!cancel) vt_ui_toast(kick_tr("Error al recargar stream", "Error reloading stream", "Erro ao recarregar stream"), stream->username, 60);
                    player_source_term(&sources[current_source_idx]);
                    return;
                }
                last_hud_active_us = sceKernelGetProcessTimeWide();
                vt_ui_toast(kick_tr("Señal recargada", "Stream reloaded", "Sinal recarregado"), stream->username, 40);
                hud_visible = 1;
            }

            if (pressed & SCE_CTRL_TRIANGLE) {
                quality_menu_open = 1;
                for (int i = 0; i < QUALITY_OPTION_COUNT; i++) {
                    if (q_values[i] == current_quality) { quality_sel = i; break; }
                }
                hud_visible = 1;
                last_hud_active_us = now_us;
            }
        }

        /* Auto-hide HUD after inactivity */
        if (!quality_menu_open && hud_visible && !paused && !is_scrubbing && (now_us - last_hud_active_us > HUD_TIMEOUT_US)) {
            hud_visible = 0;
        }

        /* 3. Present Video Frame */
        vita2d_start_drawing();
        vita2d_clear_screen();

        if (player) {
            vt_decoder_present(player, 1);
        }

        /* 4. Render Overlay */
        if (quality_menu_open) {
            int mw = 440, mh = 332;
            int mx = (VT_SCREEN_W - mw) / 2;
            int my = (VT_SCREEN_H - mh) / 2;

            vt_ui_rect(0, 0, VT_SCREEN_W, VT_SCREEN_H, RGBA8(0, 0, 0, 180));
            vt_ui_rect(mx, my, mw, mh, VT_COLOR_SURFACE);
            vt_ui_rect(mx, my, 4, mh, VT_COLOR_ACCENT);
            vt_ui_text(mx + 25, my + 20, VT_COLOR_ACCENT, 1.0f,
                       kick_tr("Seleccionar Calidad", "Select Quality", "Selecionar Qualidade"));

            static const char *labels[] = { "1080p", "720p", "480p", "360p", "240p", "144p" };
            for (int i = 0; i < QUALITY_OPTION_COUNT; i++) {
                int row_y = my + 55 + i * 44;
                if (i == quality_sel) {
                    vt_ui_rect(mx + 15, row_y, mw - 30, 38, VT_COLOR_FOCUS);
                    vt_ui_rect(mx + 15, row_y, 3, 38, VT_COLOR_ACCENT);
                }
                unsigned int col = (i == quality_sel) ? VT_COLOR_TEXT : VT_COLOR_MUTED;
                vt_ui_text(mx + 30, row_y + 9, col, 0.90f, labels[i]);
            }
        } else if (hud_visible) {
            /* Top bar */
            vt_ui_rect(0, 0, VT_SCREEN_W, 60, RGBA8(10, 12, 16, 230));
            vt_ui_rect(0, 59, VT_SCREEN_W, 1, VT_COLOR_BORDER);

            /* LIVE badge or VOD badge */
            if (stream->is_live) {
                vt_ui_rect(16, 17, 50, 26, VT_COLOR_DANGER);
                vt_ui_text(24, 20, VT_COLOR_TEXT, 0.80f, "LIVE");
            } else {
                vt_ui_rect(16, 17, 50, 26, VT_COLOR_SURFACE);
                vt_ui_rect(16, 17, 3, 26, VT_COLOR_ACCENT);
                vt_ui_text(23, 20, VT_COLOR_ACCENT, 0.80f, "VOD");
            }

            /* Exit Button (at top right) */
            vt_ui_rect(xbx, xby, xbw, xbh, VT_COLOR_SURFACE);
            int x_start = xbx + (xbw - ((int)cir_w + gap_x + etw)) / 2;
            if (cir_w > 0.0f) vt_ui_draw_btn_icon(VT_BTN_CIRCLE, (float)x_start, (float)(xby + 9), cir_sz);
            vt_ui_text(x_start + (int)cir_w + gap_x, xby + 9, VT_COLOR_TEXT, 0.85f, exit_txt);

#ifdef __linux__
            /* Fullscreen Toggle Button */
            int is_fs = kick_linux_is_fullscreen();
            vt_ui_rect(fsbx, fsby, fsbw, fsbh, is_fs ? VT_COLOR_FOCUS : VT_COLOR_SURFACE);
            if (is_fs) vt_ui_rect(fsbx, fsby, 3, fsbh, VT_COLOR_ACCENT);
            /* Draw centered [ ] fullscreen icon */
            int fx = fsbx + (fsbw - 16) / 2;
            int fy = fsby + (fsbh - 12) / 2;
            unsigned int fcol = is_fs ? VT_COLOR_ACCENT : VT_COLOR_TEXT;
            vt_ui_rect(fx, fy, 5, 2, fcol); vt_ui_rect(fx, fy, 2, 4, fcol);
            vt_ui_rect(fx + 11, fy, 5, 2, fcol); vt_ui_rect(fx + 14, fy, 2, 4, fcol);
            vt_ui_rect(fx, fy + 10, 5, 2, fcol); vt_ui_rect(fx, fy + 8, 2, 4, fcol);
            vt_ui_rect(fx + 11, fy + 10, 5, 2, fcol); vt_ui_rect(fx + 14, fy + 8, 2, 4, fcol);
#endif

            /* Quality Selector Button (strictly to the left of Fullscreen button) */
            vt_ui_rect(qbx, qby, qbw, qbh, VT_COLOR_SURFACE);
            char qbtn[32];
            if (current_quality == 1080) snprintf(qbtn, sizeof qbtn, "1080p");
            else if (current_quality == 720) snprintf(qbtn, sizeof qbtn, "720p");
            else snprintf(qbtn, sizeof qbtn, "%dp", current_quality);
            int qtw = vt_ui_text_width(0.82f, qbtn);
            float tri_sz = 18.0f;
            float tri_w = vt_ui_btn_icon_width(VT_BTN_TRIANGLE, tri_sz);
            int gap_q = (tri_w > 0.0f) ? 6 : 0;
            int tot_q = (int)tri_w + gap_q + qtw;
            int sx_q = qbx + (qbw - tot_q) / 2;
            if (tri_w > 0.0f) vt_ui_draw_btn_icon(VT_BTN_TRIANGLE, (float)sx_q, (float)(qby + 9), tri_sz);
            vt_ui_text(sx_q + (int)tri_w + gap_q, qby + 9, VT_COLOR_TEXT, 0.82f, qbtn);

            /* Follow Button (hidden if viewing own stream, strictly to the left of Quality) */
            if (!is_me) {
                float sq_sz = 18.0f;
                float sq_w = vt_ui_btn_icon_width(VT_BTN_SQUARE, sq_sz);
                int gap_f = (sq_w > 0.0f) ? 6 : 0;
                if (is_following) {
                    vt_ui_rect(fbx, fby, fbw, fbh, VT_COLOR_SURFACE);
                    vt_ui_rect(fbx, fby, 3, fbh, VT_COLOR_ACCENT);
                    const char *fol_txt = kick_tr("Siguiendo", "Following", "Seguindo");
                    int ftw = vt_ui_text_width(0.82f, fol_txt);
                    int tot = (int)sq_w + gap_f + ftw;
                    int sx = fbx + (fbw - tot) / 2;
                    if (sq_w > 0.0f) vt_ui_draw_btn_icon(VT_BTN_SQUARE, (float)sx, (float)(fby + 9), sq_sz);
                    vt_ui_text(sx + (int)sq_w + gap_f, fby + 9, VT_COLOR_ACCENT, 0.82f, fol_txt);
                } else {
                    vt_ui_rect(fbx, fby, fbw, fbh, VT_COLOR_ACCENT);
                    const char *fol_txt = kick_tr("Seguir", "Follow", "Seguir");
                    int ftw = vt_ui_text_width(0.85f, fol_txt);
                    int tot = (int)sq_w + gap_f + ftw;
                    int sx = fbx + (fbw - tot) / 2;
                    if (sq_w > 0.0f) vt_ui_draw_btn_icon(VT_BTN_SQUARE, (float)sx, (float)(fby + 9), sq_sz);
                    vt_ui_text(sx + (int)sq_w + gap_f, fby + 9, RGBA8(0, 0, 0, 255), 0.85f, fol_txt);
                }
            }

            /* Stream title & channel (clipped cleanly to avoid overlapping buttons) */
            int avail_title_w = (is_me ? qbx : fbx) - 76 - 12;
            if (avail_title_w < 180) avail_title_w = 180;
            const char *title = stream->session_title[0] ? stream->session_title : stream->username;
            vt_ui_text_clipped(76, 10, VT_COLOR_TEXT, 0.95f, avail_title_w, title);

            char subline[128];
            char qname[32];
            if (current_quality == 1080) snprintf(qname, sizeof qname, "1080p");
            else if (current_quality == 720) snprintf(qname, sizeof qname, "720p");
            else snprintf(qname, sizeof qname, "%dp", current_quality);
            snprintf(subline, sizeof subline, "%s  •  %s", stream->username, qname);
            vt_ui_text_clipped(76, 34, VT_COLOR_ACCENT, 0.78f, avail_title_w, subline);

            /* Center on-screen touch buttons: Play/Pause (START) and Reload (SELECT) */
            int btn_w = cbtn_w, btn_h = cbtn_h;
            int p_x = cp_x;
            int r_x = cr_x;
            int btn_y = cbtn_y;

            /* --- Play/Pause Button (START) --- */
            vt_ui_rect(p_x, btn_y, btn_w, btn_h, RGBA8(10, 14, 20, 220));
            vt_ui_rect(p_x, btn_y, btn_w, 2, RGBA8(60, 70, 85, 255));
            vt_ui_rect(p_x, btn_y + btn_h - 2, btn_w, 2, RGBA8(60, 70, 85, 255));
            vt_ui_rect(p_x, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
            vt_ui_rect(p_x + btn_w - 2, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
            vt_ui_rect(p_x + 2, btn_y + btn_h - 4, btn_w - 4, 3, paused ? VT_COLOR_DANGER : VT_COLOR_ACCENT);

            if (paused) {
                /* Centered geometric Play triangle */
                int cx = p_x + btn_w / 2;
                int cy = btn_y + btn_h / 2 - 2;
                for (int dx = 0; dx < 18; dx++) {
                    int h = 18 - dx;
                    vt_ui_rect(cx - 7 + dx, cy - h / 2, 1, h, VT_COLOR_TEXT);
                }
            } else {
                /* Centered geometric Pause bars */
                int cx = p_x + btn_w / 2;
                int cy = btn_y + btn_h / 2 - 2;
                vt_ui_rect(cx - 9, cy - 11, 6, 22, VT_COLOR_TEXT);
                vt_ui_rect(cx + 3, cy - 11, 6, 22, VT_COLOR_TEXT);
            }
            float st_h = 18.0f;
            float st_w = vt_ui_btn_icon_width(VT_BTN_START, st_h);
            if (st_w > 0.0f) vt_ui_draw_btn_icon(VT_BTN_START, (float)(p_x + (btn_w - (int)st_w) / 2), (float)(btn_y + 52), st_h);

            /* --- Reload Button (SELECT) --- */
            vt_ui_rect(r_x, btn_y, btn_w, btn_h, RGBA8(10, 14, 20, 220));
            vt_ui_rect(r_x, btn_y, btn_w, 2, RGBA8(60, 70, 85, 255));
            vt_ui_rect(r_x, btn_y + btn_h - 2, btn_w, 2, RGBA8(60, 70, 85, 255));
            vt_ui_rect(r_x, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
            vt_ui_rect(r_x + btn_w - 2, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
            vt_ui_rect(r_x + 2, btn_y + btn_h - 4, btn_w - 4, 3, VT_COLOR_ACCENT);

            /* Centered geometric Reload ring + arrow */
            {
                int rcx = r_x + btn_w / 2;
                int rcy = btn_y + btn_h / 2 - 2;
                vita2d_draw_fill_circle((float)rcx, (float)rcy, 12.0f, VT_COLOR_ACCENT);
                vita2d_draw_fill_circle((float)rcx, (float)rcy, 8.0f, RGBA8(10, 14, 20, 255));
                vt_ui_rect(rcx + 2, rcy - 13, 12, 10, RGBA8(10, 14, 20, 255));
                vt_ui_rect(rcx + 4, rcy - 9, 8, 3, VT_COLOR_ACCENT);
                vt_ui_rect(rcx + 9, rcy - 12, 3, 8, VT_COLOR_ACCENT);
            }

            float sel_h = 18.0f;
            float sel_w = vt_ui_btn_icon_width(VT_BTN_SELECT, sel_h);
            if (sel_w > 0.0f) vt_ui_draw_btn_icon(VT_BTN_SELECT, (float)(r_x + (btn_w - (int)sel_w) / 2), (float)(btn_y + 52), sel_h);

            /* Bottom Bar / Seekbar for VOD */
            if (!stream->is_live && status.duration_ms > 0) {
                int bbar_h = 56;
                int bbar_y = VT_SCREEN_H - bbar_h;
                vt_ui_rect(0, bbar_y, VT_SCREEN_W, bbar_h, RGBA8(10, 12, 16, 230));

                /* Time display */
                uint64_t cur_pos = is_scrubbing ? scrub_preview_ms : status.position_ms;
                char pos_str[32], dur_str[32], tline[128];
                format_time_ms(cur_pos, pos_str, sizeof pos_str);
                format_time_ms(status.duration_ms, dur_str, sizeof dur_str);
                snprintf(tline, sizeof tline, "%s / %s", pos_str, dur_str);
                int time_x = 20;
                vt_ui_text(time_x, bbar_y + 19, VT_COLOR_TEXT, 0.78f, tline);

                /* Seekbar Track */
                int track_y = bbar_y + 24;
                int track_h = 8;
                vt_ui_rect(track_x, track_y, track_w, track_h, RGBA8(50, 55, 65, 255));

                /* Played fill */
                int fill_w = (int)((uint64_t)track_w * cur_pos / status.duration_ms);
                if (fill_w > track_w) fill_w = track_w;
                if (fill_w < 0) fill_w = 0;
                vt_ui_rect(track_x, track_y, fill_w, track_h, VT_COLOR_ACCENT);

                /* Scrubber Knob (Circle or Rounded Box) */
                int knob_sz = 18;
                int knob_center_x = track_x + fill_w;
                int knob_x = knob_center_x - knob_sz / 2;
                int knob_y = track_y + (track_h - knob_sz) / 2;
                vt_ui_rect(knob_x, knob_y, knob_sz, knob_sz, RGBA8(255, 255, 255, 255));
                vt_ui_rect(knob_x + 3, knob_y + 3, knob_sz - 6, knob_sz - 6, VT_COLOR_ACCENT);

                /* Floating time preview tooltip above knob while scrubbing */
                if (is_scrubbing) {
                    int tip_w = 86, tip_h = 24;
                    int tip_x = knob_center_x - tip_w / 2;
                    if (tip_x < 10) tip_x = 10;
                    if (tip_x > VT_SCREEN_W - tip_w - 10) tip_x = VT_SCREEN_W - tip_w - 10;
                    int tip_y = track_y - 34;
                    vt_ui_rect(tip_x, tip_y, tip_w, tip_h, RGBA8(10, 12, 16, 245));
                    vt_ui_rect(tip_x, tip_y, 2, tip_h, VT_COLOR_ACCENT);
                    int tw = vt_ui_text_width(0.80f, pos_str);
                    vt_ui_text(tip_x + (tip_w - tw) / 2, tip_y + 4, VT_COLOR_ACCENT, 0.80f, pos_str);
                }
            }
        }

        vita2d_end_drawing();
        vita2d_wait_rendering_done();
        vita2d_swap_buffers();

        if (player) {
            vt_decoder_render_complete(player);
        }
    }

    /* Cleanup */
#ifdef __linux__
    kick_linux_set_fullscreen(0);
#endif
    if (player) {
        vt_decoder_destroy(player);
        player = NULL;
    }
    player_source_term(&sources[0]);
    player_source_term(&sources[1]);
}
