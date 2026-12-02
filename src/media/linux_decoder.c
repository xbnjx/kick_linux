#define _GNU_SOURCE
#include "media/vita_decoder.h"
#include "store.h"
#include "log.h"

#include <SDL2/SDL.h>
#include <dlfcn.h>
#include <glob.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern SDL_Renderer *kick_linux_get_renderer(void);

/* ---- Minimal libvlc ABI types & function pointers ---- */
typedef struct libvlc_instance_t libvlc_instance_t;
typedef struct libvlc_media_t libvlc_media_t;
typedef struct libvlc_media_player_t libvlc_media_player_t;

typedef void *(*libvlc_video_lock_cb)(void *opaque, void **planes);
typedef void (*libvlc_video_unlock_cb)(void *opaque, void *picture, void *const *planes);
typedef void (*libvlc_video_display_cb)(void *opaque, void *picture);
typedef unsigned (*libvlc_video_format_cb)(void **opaque, char *chroma,
                                           unsigned *width, unsigned *height,
                                           unsigned *pitches, unsigned *lines);
typedef void (*libvlc_video_cleanup_cb)(void *opaque);

typedef struct {
    void *handle;
    libvlc_instance_t *(*new_inst)(int argc, const char *const *argv);
    void (*release_inst)(libvlc_instance_t *p_instance);
    libvlc_media_t *(*media_new_location)(libvlc_instance_t *p_instance, const char *psz_mrl);
    void (*media_release)(libvlc_media_t *p_md);
    libvlc_media_player_t *(*mp_new_from_media)(libvlc_media_t *p_md);
    void (*mp_release)(libvlc_media_player_t *p_mi);
    int (*mp_play)(libvlc_media_player_t *p_mi);
    void (*mp_stop)(libvlc_media_player_t *p_mi);
    void (*mp_set_pause)(libvlc_media_player_t *p_mi, int do_pause);
    int64_t (*mp_get_time)(libvlc_media_player_t *p_mi);
    int64_t (*mp_get_length)(libvlc_media_player_t *p_mi);
    void (*mp_set_time)(libvlc_media_player_t *p_mi, int64_t i_time);
    float (*mp_get_position)(libvlc_media_player_t *p_mi);
    void (*mp_set_position)(libvlc_media_player_t *p_mi, float f_pos);
    int (*mp_get_state)(libvlc_media_player_t *p_mi);
    int (*audio_set_volume)(libvlc_media_player_t *p_mi, int i_volume);
    void (*video_set_callbacks)(libvlc_media_player_t *mp,
                                libvlc_video_lock_cb lock,
                                libvlc_video_unlock_cb unlock,
                                libvlc_video_display_cb display,
                                void *opaque);
    void (*video_set_format_callbacks)(libvlc_media_player_t *mp,
                                       libvlc_video_format_cb setup,
                                       libvlc_video_cleanup_cb cleanup);
} VlcApi;

static VlcApi g_vlc;
static int g_vlc_loaded = 0;
static int g_vlc_usable_checked = 0;
static int g_vlc_usable = 0;

static int find_bundled_dir(const char *subpath, char *out, size_t out_sz) {
    if (!subpath || !out || out_sz == 0) return 0;
#if defined(__i386__)
    const char *arch = "x86";
#else
    const char *arch = "x86_64";
#endif
    char exe_path[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
    if (len > 0) {
        exe_path[len] = '\0';
        char *slash = strrchr(exe_path, '/');
        if (slash) *slash = '\0';
        snprintf(out, out_sz, "%s/%s", exe_path, subpath);
        if (access(out, R_OK | X_OK) == 0) return 1;
        snprintf(out, out_sz, "%s/../lib/%s", exe_path, subpath);
        if (access(out, R_OK | X_OK) == 0) return 1;
        snprintf(out, out_sz, "%s/../lib/kick-linux/%s", exe_path, subpath);
        if (access(out, R_OK | X_OK) == 0) return 1;
        snprintf(out, out_sz, "%s/../deps/%s/%s", exe_path, arch, subpath);
        if (access(out, R_OK | X_OK) == 0) return 1;
        snprintf(out, out_sz, "%s/deps/%s/%s", exe_path, arch, subpath);
        if (access(out, R_OK | X_OK) == 0) return 1;
    }
    snprintf(out, out_sz, "/usr/lib/kick-linux/%s", subpath);
    if (access(out, R_OK | X_OK) == 0) return 1;
    snprintf(out, out_sz, "deps/%s/%s", arch, subpath);
    if (access(out, R_OK | X_OK) == 0) return 1;
    return 0;
}

static void setup_bundled_env(void) {
    const char *env_plugins = getenv("VLC_PLUGIN_PATH");
    if (!env_plugins || !env_plugins[0]) {
        char pdir[PATH_MAX];
        if (find_bundled_dir("vlc/plugins", pdir, sizeof(pdir))) {
            setenv("VLC_PLUGIN_PATH", pdir, 0);
            vt_log("linux_decoder: using bundled VLC_PLUGIN_PATH=%s", pdir);
        }
    }
    const char *env_dri = getenv("LIBVA_DRIVERS_PATH");
    if (!env_dri || !env_dri[0]) {
        char ddir[PATH_MAX];
        if (find_bundled_dir("dri", ddir, sizeof(ddir))) {
            char combined[PATH_MAX + 256];
            snprintf(combined, sizeof(combined),
                     "/usr/lib/x86_64-linux-gnu/dri:/usr/lib/i386-linux-gnu/dri:/usr/lib/dri:/usr/lib64/dri:%s",
                     ddir);
            setenv("LIBVA_DRIVERS_PATH", combined, 0);
        }
    }
}

static int load_libvlc(void) {
    if (g_vlc_loaded) return g_vlc.handle ? 0 : -1;
    g_vlc_loaded = 1;
    setup_bundled_env();

    char lib_dir[PATH_MAX];
    if (find_bundled_dir("lib", lib_dir, sizeof(lib_dir))) {
        char core_path[PATH_MAX + 32];
        char vlc_path[PATH_MAX + 32];
        snprintf(core_path, sizeof(core_path), "%s/libvlccore.so.9", lib_dir);
        snprintf(vlc_path, sizeof(vlc_path), "%s/libvlc.so.5", lib_dir);
        if (access(core_path, R_OK) == 0) {
            dlopen(core_path, RTLD_LAZY | RTLD_GLOBAL);
        }
        if (access(vlc_path, R_OK) == 0) {
            g_vlc.handle = dlopen(vlc_path, RTLD_LAZY);
        }
    }

    static const char *const candidates[] = {
        "libvlc.so.5",
        "libvlc.so",
        "/usr/lib/x86_64-linux-gnu/libvlc.so.5",
        "/usr/lib/i386-linux-gnu/libvlc.so.5",
        "/usr/lib64/libvlc.so.5",
        "/usr/lib/libvlc.so.5"
    };
    for (size_t i = 0; !g_vlc.handle && i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        g_vlc.handle = dlopen(candidates[i], RTLD_LAZY);
        if (g_vlc.handle) break;
    }
    if (!g_vlc.handle) {
        vt_log("linux_decoder: dlopen(libvlc.so.5) failed: %s", dlerror());
        return -1;
    }
    g_vlc.new_inst = dlsym(g_vlc.handle, "libvlc_new");
    g_vlc.release_inst = dlsym(g_vlc.handle, "libvlc_release");
    g_vlc.media_new_location = dlsym(g_vlc.handle, "libvlc_media_new_location");
    g_vlc.media_release = dlsym(g_vlc.handle, "libvlc_media_release");
    g_vlc.mp_new_from_media = dlsym(g_vlc.handle, "libvlc_media_player_new_from_media");
    g_vlc.mp_release = dlsym(g_vlc.handle, "libvlc_media_player_release");
    g_vlc.mp_play = dlsym(g_vlc.handle, "libvlc_media_player_play");
    g_vlc.mp_stop = dlsym(g_vlc.handle, "libvlc_media_player_stop");
    g_vlc.mp_set_pause = dlsym(g_vlc.handle, "libvlc_media_player_set_pause");
    g_vlc.mp_get_time = dlsym(g_vlc.handle, "libvlc_media_player_get_time");
    g_vlc.mp_get_length = dlsym(g_vlc.handle, "libvlc_media_player_get_length");
    g_vlc.mp_set_time = dlsym(g_vlc.handle, "libvlc_media_player_set_time");
    g_vlc.mp_get_position = dlsym(g_vlc.handle, "libvlc_media_player_get_position");
    g_vlc.mp_set_position = dlsym(g_vlc.handle, "libvlc_media_player_set_position");
    g_vlc.mp_get_state = dlsym(g_vlc.handle, "libvlc_media_player_get_state");
    g_vlc.audio_set_volume = dlsym(g_vlc.handle, "libvlc_audio_set_volume");
    g_vlc.video_set_callbacks = dlsym(g_vlc.handle, "libvlc_video_set_callbacks");
    g_vlc.video_set_format_callbacks = dlsym(g_vlc.handle, "libvlc_video_set_format_callbacks");

    if (!g_vlc.new_inst || !g_vlc.media_new_location || !g_vlc.mp_new_from_media ||
        !g_vlc.mp_play || !g_vlc.video_set_callbacks || !g_vlc.video_set_format_callbacks) {
        vt_log("linux_decoder: missing required libvlc symbols");
        dlclose(g_vlc.handle);
        g_vlc.handle = NULL;
        return -1;
    }
    return 0;
}

static int check_libvlc_usable(void) {
    if (load_libvlc() < 0) return -1;
    if (g_vlc_usable_checked) return g_vlc_usable ? 0 : -1;
    g_vlc_usable_checked = 1;
    const char *probe_args[] = { "--quiet", "--no-plugins-cache" };
    libvlc_instance_t *inst = g_vlc.new_inst(2, probe_args);
    if (!inst) inst = g_vlc.new_inst(0, NULL);
    if (inst) {
        if (g_vlc.release_inst) g_vlc.release_inst(inst);
        g_vlc_usable = 1;
        return 0;
    }
    vt_log("linux_decoder: libvlc loaded but libvlc_new() failed (VLC_PLUGIN_PATH=%s)",
           getenv("VLC_PLUGIN_PATH") ? getenv("VLC_PLUGIN_PATH") : "<unset>");
    g_vlc_usable = 0;
    return -1;
}

/* ---- GPU & Hardware Decoder Detection ---- */
typedef struct {
    char label[64];
    char hw_arg[32];
} DecodeMode;

#define MAX_DECODE_MODES 6
static DecodeMode g_modes[MAX_DECODE_MODES];
static int g_mode_count = 0;

static int file_exists_in_dirs(const char *filename) {
    setup_bundled_env();
    char path[PATH_MAX + 128];
    const char *env_dri = getenv("LIBVA_DRIVERS_PATH");
    if (env_dri && env_dri[0]) {
        const char *p = env_dri;
        while (*p) {
            const char *colon = strchr(p, ':');
            size_t len = colon ? (size_t)(colon - p) : strlen(p);
            if (len > 0 && len < PATH_MAX) {
                snprintf(path, sizeof(path), "%.*s/%s", (int)len, p, filename);
                if (access(path, R_OK) == 0) return 1;
            }
            if (!colon) break;
            p = colon + 1;
        }
    }
    char bundled_dri[PATH_MAX];
    if (find_bundled_dir("dri", bundled_dri, sizeof(bundled_dri))) {
        snprintf(path, sizeof(path), "%s/%s", bundled_dri, filename);
        if (access(path, R_OK) == 0) return 1;
    }
    static const char *dirs[] = {
        "/usr/lib/x86_64-linux-gnu/dri",
        "/usr/lib/i386-linux-gnu/dri",
        "/usr/lib/dri",
        "/usr/lib64/dri",
        "/usr/lib/kick-linux/dri",
        "/usr/lib/x86_64-linux-gnu",
        "/usr/lib/i386-linux-gnu",
        "/usr/lib",
        "/usr/lib64"
    };
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
        snprintf(path, sizeof(path), "%s/%s", dirs[i], filename);
        if (access(path, R_OK) == 0) return 1;
    }
    return 0;
}

static void detect_modes(void) {
    if (g_mode_count > 0) return;

    int has_amd = 0, has_intel = 0, has_nvidia = 0;
    glob_t globbuf;
    if (glob("/sys/class/drm/card*/device/vendor", 0, NULL, &globbuf) == 0) {
        for (size_t i = 0; i < globbuf.gl_pathc; i++) {
            FILE *f = fopen(globbuf.gl_pathv[i], "r");
            if (f) {
                char buf[32] = {0};
                if (fgets(buf, sizeof(buf), f)) {
                    if (strstr(buf, "0x1002")) has_amd = 1;
                    else if (strstr(buf, "0x8086")) has_intel = 1;
                    else if (strstr(buf, "0x10de")) has_nvidia = 1;
                }
                fclose(f);
            }
        }
        globfree(&globbuf);
    }

    int dri_ok = 0;
    if (glob("/dev/dri/renderD*", 0, NULL, &globbuf) == 0) {
        for (size_t i = 0; i < globbuf.gl_pathc; i++) {
            if (access(globbuf.gl_pathv[i], R_OK) == 0) {
                dri_ok = 1;
                break;
            }
        }
        globfree(&globbuf);
    }

    int amd_va = (has_amd && dri_ok && file_exists_in_dirs("radeonsi_drv_video.so"));
    int intel_va = (has_intel && dri_ok &&
                    (file_exists_in_dirs("iHD_drv_video.so") || file_exists_in_dirs("i965_drv_video.so")));
    int nv_vdpau = (has_nvidia && file_exists_in_dirs("libvdpau_nvidia.so.1"));
    int any_hw = (amd_va || intel_va || nv_vdpau);

    const char *vendor_tag = amd_va ? "AMD" : (intel_va ? "Intel" : (nv_vdpau ? "NVIDIA" : "CPU"));
    if (any_hw) {
        snprintf(g_modes[g_mode_count].label, sizeof(g_modes[0].label),
                 "Auto (%s HW H.264 / H.265)", vendor_tag);
        snprintf(g_modes[g_mode_count].hw_arg, sizeof(g_modes[0].hw_arg), "--avcodec-hw=any");
    } else {
        snprintf(g_modes[g_mode_count].label, sizeof(g_modes[0].label),
                 "Auto (CPU Software)");
        snprintf(g_modes[g_mode_count].hw_arg, sizeof(g_modes[0].hw_arg), "--avcodec-hw=none");
    }
    g_mode_count++;

    if (amd_va && g_mode_count < MAX_DECODE_MODES) {
        snprintf(g_modes[g_mode_count].label, sizeof(g_modes[0].label), "VA-API AMD (H.264 / H.265)");
        snprintf(g_modes[g_mode_count].hw_arg, sizeof(g_modes[0].hw_arg), "--avcodec-hw=vaapi");
        g_mode_count++;
    }
    if (intel_va && g_mode_count < MAX_DECODE_MODES) {
        snprintf(g_modes[g_mode_count].label, sizeof(g_modes[0].label), "VA-API Intel (H.264 / H.265)");
        snprintf(g_modes[g_mode_count].hw_arg, sizeof(g_modes[0].hw_arg), "--avcodec-hw=vaapi");
        g_mode_count++;
    }
    if (nv_vdpau && g_mode_count < MAX_DECODE_MODES) {
        snprintf(g_modes[g_mode_count].label, sizeof(g_modes[0].label), "VDPAU NVIDIA (H.264 / H.265)");
        snprintf(g_modes[g_mode_count].hw_arg, sizeof(g_modes[0].hw_arg), "--avcodec-hw=vdpau");
        g_mode_count++;
    }

    snprintf(g_modes[g_mode_count].label, sizeof(g_modes[0].label), "CPU (Software)");
    snprintf(g_modes[g_mode_count].hw_arg, sizeof(g_modes[0].hw_arg), "--avcodec-hw=none");
    g_mode_count++;
}

int vt_decoder_mode_count(void) {
    detect_modes();
    return g_mode_count;
}

const char *vt_decoder_mode_label(int idx) {
    detect_modes();
    if (idx < 0 || idx >= g_mode_count) return g_modes[0].label;
    return g_modes[idx].label;
}

/* ---- Player Instance ---- */
struct VtDecoderPlayer {
    VtDecoderPlayerConfig cfg;
    VtDecoderStreamHandle stream;
    int has_stream;

    libvlc_instance_t *vlc_inst;
    libvlc_media_player_t *mp;

    pthread_mutex_t lock;
    uint8_t *frame_buf;
    unsigned int vid_w;
    unsigned int vid_h;
    unsigned int pitch;
    int frame_ready;

    SDL_Texture *sdl_tex;
    unsigned int tex_w;
    unsigned int tex_h;

    uint64_t seek_hold_until_ms;
    uint64_t seek_target_ms;

    VtDecoderPlayerStatus status;
};

static unsigned vlc_setup_cb(void **opaque, char *chroma,
                             unsigned *width, unsigned *height,
                             unsigned *pitches, unsigned *lines) {
    VtDecoderPlayer *p = (VtDecoderPlayer *)(*opaque);
    memcpy(chroma, "RV32", 4);
    unsigned w = (*width > 0) ? *width : 1280;
    unsigned h = (*height > 0) ? *height : 720;
    *width = w;
    *height = h;
    *pitches = w * 4;
    *lines = h;

    pthread_mutex_lock(&p->lock);
    free(p->frame_buf);
    p->vid_w = w;
    p->vid_h = h;
    p->pitch = w * 4;
    p->frame_buf = calloc(1, (size_t)p->pitch * h);
    p->status.width = w;
    p->status.height = h;
    pthread_mutex_unlock(&p->lock);
    return 1;
}

static void vlc_cleanup_cb(void *opaque) {
    (void)opaque;
}

static void *vlc_lock_cb(void *opaque, void **planes) {
    VtDecoderPlayer *p = (VtDecoderPlayer *)opaque;
    pthread_mutex_lock(&p->lock);
    *planes = p->frame_buf;
    return NULL;
}

static void vlc_unlock_cb(void *opaque, void *picture, void *const *planes) {
    (void)picture; (void)planes;
    VtDecoderPlayer *p = (VtDecoderPlayer *)opaque;
    p->frame_ready = 1;
    p->status.frames_decoded++;
    pthread_mutex_unlock(&p->lock);
}

static void vlc_display_cb(void *opaque, void *picture) {
    (void)opaque; (void)picture;
}

void vt_decoder_init(void) {
    load_libvlc();
    detect_modes();
}

void vt_decoder_file_stream_factory(const char *path, VtDecoderStreamFactory *factory) {
    (void)path;
    if (factory) memset(factory, 0, sizeof(*factory));
}

VtDecoderPlayer *vt_decoder_create(void) {
    VtDecoderPlayer *p = calloc(1, sizeof(VtDecoderPlayer));
    if (!p) return NULL;
    pthread_mutex_init(&p->lock, NULL);
    return p;
}

int vt_decoder_open(VtDecoderPlayer *p, const VtDecoderPlayerConfig *config) {
    if (!p || !config) return -1;
    if (load_libvlc() < 0) {
        p->status.error = 1;
        return -1;
    }
    detect_modes();
    p->cfg = *config;
    if (config->duration_hint_ms > 0) {
        p->status.duration_ms = config->duration_hint_ms;
    }

    if (config->stream.open) {
        if (config->stream.open(config->stream.opaque, &p->stream) != 0) {
            p->status.error = 1;
            return -1;
        }
        p->has_stream = 1;
    }

    const char *raw_url = (p->has_stream && p->stream.url) ? p->stream.url : "";
    char clean_url[4096];
    if (strncmp(raw_url, "file://", 7) == 0) {
        snprintf(clean_url, sizeof(clean_url), "https://%s", raw_url + 7);
    } else if (strncmp(raw_url, "vita-hls://", 11) == 0) {
        snprintf(clean_url, sizeof(clean_url), "%s", raw_url + 11);
    } else {
        snprintf(clean_url, sizeof(clean_url), "%s", raw_url);
    }

    int mode_idx = kick_store_get_decode_mode();
    if (mode_idx < 0 || mode_idx >= g_mode_count) mode_idx = 0;

    const char *args[] = {
        "--no-video-title-show",
        "--quiet",
        "--no-plugins-cache",
        "--network-caching=1000",
        g_modes[mode_idx].hw_arg
    };
    p->vlc_inst = g_vlc.new_inst(5, args);
    if (!p->vlc_inst && strcmp(g_modes[mode_idx].hw_arg, "--avcodec-hw=none") != 0) {
        vt_log("linux_decoder: libvlc_new failed with %s, falling back to CPU", g_modes[mode_idx].hw_arg);
        const char *fallback_args[] = {
            "--no-video-title-show",
            "--quiet",
            "--no-plugins-cache",
            "--network-caching=1000",
            "--avcodec-hw=none"
        };
        p->vlc_inst = g_vlc.new_inst(5, fallback_args);
    }
    if (!p->vlc_inst) {
        const char *minimal_args[] = { "--quiet", "--no-plugins-cache" };
        p->vlc_inst = g_vlc.new_inst(2, minimal_args);
    }
    if (!p->vlc_inst) {
        p->vlc_inst = g_vlc.new_inst(0, NULL);
    }
    if (!p->vlc_inst) {
        vt_log("linux_decoder: libvlc_new failed completely (VLC_PLUGIN_PATH=%s)",
               getenv("VLC_PLUGIN_PATH") ? getenv("VLC_PLUGIN_PATH") : "<unset>");
        g_vlc_usable_checked = 1;
        g_vlc_usable = 0;
        p->status.error = 1;
        return -1;
    }

    libvlc_media_t *media = g_vlc.media_new_location(p->vlc_inst, clean_url);
    if (!media) {
        p->status.error = 1;
        return -1;
    }

    p->mp = g_vlc.mp_new_from_media(media);
    g_vlc.media_release(media);
    if (!p->mp) {
        p->status.error = 1;
        return -1;
    }

    g_vlc.video_set_callbacks(p->mp, vlc_lock_cb, vlc_unlock_cb, vlc_display_cb, p);
    g_vlc.video_set_format_callbacks(p->mp, vlc_setup_cb, vlc_cleanup_cb);

    if (config->volume_percent >= 0) {
        g_vlc.audio_set_volume(p->mp, config->volume_percent);
    }

    if (g_vlc.mp_play(p->mp) < 0) {
        p->status.error = 1;
        return -1;
    }

    if (config->start_position_ms > 0) {
        g_vlc.mp_set_time(p->mp, (int64_t)config->start_position_ms);
    }
    if (config->start_paused) {
        g_vlc.mp_set_pause(p->mp, 1);
        p->status.paused = 1;
    }

    p->status.opened = 1;
    p->status.hardware_accelerated = (strcmp(g_modes[mode_idx].hw_arg, "--avcodec-hw=none") != 0);
    return 0;
}

void vt_decoder_destroy(VtDecoderPlayer *p) {
    if (!p) return;
    if (p->mp) {
        g_vlc.mp_stop(p->mp);
        g_vlc.mp_release(p->mp);
        p->mp = NULL;
    }
    if (p->vlc_inst) {
        g_vlc.release_inst(p->vlc_inst);
        p->vlc_inst = NULL;
    }
    if (p->sdl_tex) {
        SDL_DestroyTexture(p->sdl_tex);
        p->sdl_tex = NULL;
    }
    if (p->has_stream && p->stream.close) {
        p->stream.close(p->stream.opaque);
    }
    free(p->frame_buf);
    pthread_mutex_destroy(&p->lock);
    free(p);
}

void vt_decoder_set_paused(VtDecoderPlayer *p, int paused) {
    if (!p || !p->mp) return;
    p->status.paused = paused ? 1 : 0;
    g_vlc.mp_set_pause(p->mp, p->status.paused);
}

void vt_decoder_set_volume(VtDecoderPlayer *p, int percent) {
    if (!p || !p->mp) return;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    g_vlc.audio_set_volume(p->mp, percent);
}

#include <time.h>

static uint64_t now_ms_mono(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

int vt_decoder_seek(VtDecoderPlayer *p, uint64_t position_ms) {
    if (!p || !p->mp) return -1;
    p->seek_target_ms = position_ms;
    p->seek_hold_until_ms = now_ms_mono() + 2500;
    p->status.position_ms = position_ms;
    int64_t vlc_len = g_vlc.mp_get_length ? g_vlc.mp_get_length(p->mp) : 0;
    if (vlc_len > 0 && (p->status.duration_ms == 0 || (uint64_t)vlc_len >= (p->status.duration_ms * 9) / 10)) {
        g_vlc.mp_set_time(p->mp, (int64_t)position_ms);
    } else if (p->status.duration_ms > 0 && g_vlc.mp_set_position) {
        float f = (float)((double)position_ms / (double)p->status.duration_ms);
        if (f < 0.0f) f = 0.0f;
        if (f > 1.0f) f = 1.0f;
        g_vlc.mp_set_position(p->mp, f);
    } else {
        g_vlc.mp_set_time(p->mp, (int64_t)position_ms);
    }
    return 0;
}

int vt_decoder_present(VtDecoderPlayer *p, int fill_screen) {
    (void)fill_screen;
    if (!p) return 0;
    SDL_Renderer *ren = kick_linux_get_renderer();
    if (!ren) return 0;

    pthread_mutex_lock(&p->lock);
    if (p->frame_ready && p->frame_buf && p->vid_w > 0 && p->vid_h > 0) {
        if (!p->sdl_tex || p->tex_w != p->vid_w || p->tex_h != p->vid_h) {
            if (p->sdl_tex) SDL_DestroyTexture(p->sdl_tex);
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
            p->sdl_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                           SDL_TEXTUREACCESS_STREAMING,
                                           (int)p->vid_w, (int)p->vid_h);
            p->tex_w = p->vid_w;
            p->tex_h = p->vid_h;
        }
        if (p->sdl_tex) {
            SDL_UpdateTexture(p->sdl_tex, NULL, p->frame_buf, (int)p->pitch);
            p->status.frames_shown++;
        }
        p->frame_ready = 0;
    }
    pthread_mutex_unlock(&p->lock);

    if (p->sdl_tex) {
        SDL_RenderCopy(ren, p->sdl_tex, NULL, NULL);
        return 1;
    }
    return 0;
}

void vt_decoder_render_complete(VtDecoderPlayer *p) {
    (void)p;
}

void vt_decoder_get_status(VtDecoderPlayer *p, VtDecoderPlayerStatus *status) {
    if (!p || !status) return;
    pthread_mutex_lock(&p->lock);
    if (p->mp) {
        int64_t t = g_vlc.mp_get_time(p->mp);
        int64_t d = g_vlc.mp_get_length(p->mp);
        float pos = g_vlc.mp_get_position ? g_vlc.mp_get_position(p->mp) : -1.0f;
        int st = g_vlc.mp_get_state(p->mp);
        if (d > 0 && (uint64_t)d > p->status.duration_ms) {
            p->status.duration_ms = (uint64_t)d;
        }
        uint64_t reported_pos = p->status.position_ms;
        int have_reported = 0;
        if (d > 0 && p->status.duration_ms > 0 && (uint64_t)d >= (p->status.duration_ms * 9) / 10 && t >= 0) {
            reported_pos = (uint64_t)t;
            have_reported = 1;
        } else if (pos >= 0.0f && p->status.duration_ms > 0) {
            reported_pos = (uint64_t)(pos * (double)p->status.duration_ms);
            have_reported = 1;
        } else if (t >= 0) {
            reported_pos = (uint64_t)t;
            have_reported = 1;
        }
        if (now_ms_mono() < p->seek_hold_until_ms) {
            uint64_t diff = (reported_pos > p->seek_target_ms)
                                ? (reported_pos - p->seek_target_ms)
                                : (p->seek_target_ms - reported_pos);
            if (have_reported && diff <= 2000) {
                p->seek_hold_until_ms = 0;
                p->status.position_ms = reported_pos;
            } else {
                p->status.position_ms = p->seek_target_ms;
            }
        } else if (have_reported) {
            p->status.position_ms = reported_pos;
        }
        if (st == 6) p->status.eof = 1;    /* libvlc_Ended */
        if (st == 7) p->status.error = 1;  /* libvlc_Error */
    }
    *status = p->status;
    pthread_mutex_unlock(&p->lock);
}

VtDecoderBackend vt_decoder_backend(const VtDecoderPlayer *p) {
    (void)p;
    return VT_DECODER_BACKEND_HARDWARE;
}

int vt_decoder_available(void) {
    return check_libvlc_usable() == 0;
}

const char *vt_decoder_backend_name(const VtDecoderPlayer *p) {
    (void)p;
    return "libvlc";
}
