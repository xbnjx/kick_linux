#define _GNU_SOURCE
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>
#include <vita2d.h>

#include <SDL2/SDL.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <pthread.h>
#include <limits.h>
#include <libgen.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

/* ---- Path Translation (ux0:data/KickVita & app0:assets) ---- */
static const char *get_data_dir(void) {
    static char data_dir[PATH_MAX] = {0};
    if (data_dir[0]) return data_dir;
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0]) {
        snprintf(data_dir, sizeof(data_dir), "%s/kick-linux", xdg);
    } else {
        const char *home = getenv("HOME");
        if (!home || !home[0]) home = "/tmp";
        snprintf(data_dir, sizeof(data_dir), "%s/.config/kick-linux", home);
    }
    return data_dir;
}

const char *vt_linux_data_dir(void) {
    return get_data_dir();
}

const char *vt_linux_data_path(const char *filename) {
    static char bufs[8][PATH_MAX];
    static int idx = 0;
    char *b = bufs[idx];
    idx = (idx + 1) & 7;
    snprintf(b, PATH_MAX, "%s/%s", get_data_dir(), filename);
    return b;
}

static void resolve_vita_path(const char *in, char *out, size_t out_sz) {
    if (strncmp(in, "ux0:data/KickVita", 17) == 0) {
        snprintf(out, out_sz, "%s%s", get_data_dir(), in + 17);
        return;
    }
    if (strncmp(in, "app0:", 5) == 0) {
        const char *rel = in + 5;
        static const char *const subdirs[] = { "", "fonts/", "icons/" };
        if (access(rel, R_OK) == 0) {
            snprintf(out, out_sz, "%s", rel);
            return;
        }
        char exe_path[PATH_MAX];
        ssize_t len = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
        char *exe_dir = (len > 0) ? (exe_path[len] = '\0', dirname(exe_path)) : NULL;
        for (size_t i = 0; i < sizeof(subdirs) / sizeof(subdirs[0]); i++) {
            snprintf(out, out_sz, "assets/%s%s", subdirs[i], rel);
            if (access(out, R_OK) == 0) return;
            if (exe_dir) {
                snprintf(out, out_sz, "%s/../share/kick-linux/assets/%s%s", exe_dir, subdirs[i], rel);
                if (access(out, R_OK) == 0) return;
                snprintf(out, out_sz, "%s/../../share/kick-linux/assets/%s%s", exe_dir, subdirs[i], rel);
                if (access(out, R_OK) == 0) return;
                snprintf(out, out_sz, "%s/../assets/%s%s", exe_dir, subdirs[i], rel);
                if (access(out, R_OK) == 0) return;
            }
            snprintf(out, out_sz, "/usr/share/kick-linux/assets/%s%s", subdirs[i], rel);
            if (access(out, R_OK) == 0) return;
        }
        if (exe_dir) {
            snprintf(out, out_sz, "%s/../share/kick-linux/%s", exe_dir, rel);
            if (access(out, R_OK) == 0) return;
            snprintf(out, out_sz, "%s/%s", exe_dir, rel);
            if (access(out, R_OK) == 0) return;
        }
        snprintf(out, out_sz, "/usr/share/kick-linux/assets/%s", rel);
        return;
    }
    snprintf(out, out_sz, "%s", in);
}

/* ---- IO Shims ---- */
SceUID sceIoOpen(const char *file, int flags, SceMode mode) {
    char path[PATH_MAX];
    resolve_vita_path(file, path, sizeof(path));
    return (SceUID)open(path, flags, mode);
}

int sceIoClose(SceUID fd) {
    return close((int)fd);
}

int sceIoRead(SceUID fd, void *data, SceSize size) {
    return (int)read((int)fd, data, size);
}

int sceIoWrite(SceUID fd, const void *data, SceSize size) {
    return (int)write((int)fd, data, size);
}

SceOff sceIoLseek(SceUID fd, SceOff offset, int whence) {
    return (SceOff)lseek((int)fd, (off_t)offset, whence);
}

int sceIoRemove(const char *file) {
    char path[PATH_MAX];
    resolve_vita_path(file, path, sizeof(path));
    return unlink(path);
}

int sceIoRename(const char *oldname, const char *newname) {
    char p1[PATH_MAX], p2[PATH_MAX];
    resolve_vita_path(oldname, p1, sizeof(p1));
    resolve_vita_path(newname, p2, sizeof(p2));
    return rename(p1, p2);
}

static int mkdir_p(const char *path, mode_t mode) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (len > 0 && tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, mode);
            *p = '/';
        }
    }
    return mkdir(tmp, mode);
}

int sceIoMkdir(const char *dir, SceMode mode) {
    char path[PATH_MAX];
    resolve_vita_path(dir, path, sizeof(path));
    int r = mkdir_p(path, (mode_t)mode);
    return (r == 0 || errno == EEXIST) ? 0 : -1;
}

int sceIoRmdir(const char *path_in) {
    char path[PATH_MAX];
    resolve_vita_path(path_in, path, sizeof(path));
    return rmdir(path);
}

int sceIoGetstat(const char *file, struct SceIoStat *st_out) {
    char path[PATH_MAX];
    resolve_vita_path(file, path, sizeof(path));
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    if (st_out) {
        st_out->st_mode = st.st_mode;
        st_out->st_attr = 0;
        st_out->st_size = st.st_size;
    }
    return 0;
}

/* ---- Process & RTC Shims ---- */
void sceKernelExitProcess(int res) {
    exit(res);
}

uint64_t sceKernelGetProcessTimeWide(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

uint32_t sceKernelGetProcessTimeLow(void) {
    return (uint32_t)(sceKernelGetProcessTimeWide() & 0xFFFFFFFFU);
}

int sceKernelPowerTick(int type) {
    (void)type;
    return 0;
}

int sceRtcGetCurrentClockLocalTime(SceDateTime *t) {
    if (!t) return -1;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm_now;
    localtime_r(&ts.tv_sec, &tm_now);
    t->year = (uint16_t)(tm_now.tm_year + 1900);
    t->month = (uint16_t)(tm_now.tm_mon + 1);
    t->day = (uint16_t)tm_now.tm_mday;
    t->hour = (uint16_t)tm_now.tm_hour;
    t->minute = (uint16_t)tm_now.tm_min;
    t->second = (uint16_t)tm_now.tm_sec;
    t->microsecond = (uint32_t)(ts.tv_nsec / 1000);
    return 0;
}

int sceRtcGetCurrentClockUtc(SceDateTime *t) {
    if (!t) return -1;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm_now;
    gmtime_r(&ts.tv_sec, &tm_now);
    t->year = (uint16_t)(tm_now.tm_year + 1900);
    t->month = (uint16_t)(tm_now.tm_mon + 1);
    t->day = (uint16_t)tm_now.tm_mday;
    t->hour = (uint16_t)tm_now.tm_hour;
    t->minute = (uint16_t)tm_now.tm_min;
    t->second = (uint16_t)tm_now.tm_sec;
    t->microsecond = (uint32_t)(ts.tv_nsec / 1000);
    return 0;
}

/* ---- Thread & Mutex Shims ---- */
typedef struct {
    SceKernelThreadEntry entry;
    pthread_t thread;
    void *arg_copy;
    SceSize arg_len;
    int started;
    int ret;
} LinuxThread;

#define MAX_THREADS 64
static LinuxThread *g_threads[MAX_THREADS];
static pthread_mutex_t g_thread_table_lock = PTHREAD_MUTEX_INITIALIZER;

static void *thread_trampoline(void *p) {
    LinuxThread *lt = (LinuxThread *)p;
    lt->ret = lt->entry(lt->arg_len, lt->arg_copy);
    return NULL;
}

SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry,
                             int initPriority, int stackSize,
                             SceUInt attr, int cpuAffinityMask,
                             const void *option) {
    (void)name; (void)initPriority; (void)stackSize;
    (void)attr; (void)cpuAffinityMask; (void)option;
    LinuxThread *lt = calloc(1, sizeof(LinuxThread));
    if (!lt) return -1;
    lt->entry = entry;

    pthread_mutex_lock(&g_thread_table_lock);
    for (int i = 1; i < MAX_THREADS; i++) {
        if (!g_threads[i]) {
            g_threads[i] = lt;
            pthread_mutex_unlock(&g_thread_table_lock);
            return (SceUID)i;
        }
    }
    pthread_mutex_unlock(&g_thread_table_lock);
    free(lt);
    return -1;
}

int sceKernelStartThread(SceUID thid, SceSize arglen, void *argp) {
    pthread_mutex_lock(&g_thread_table_lock);
    LinuxThread *lt = (thid > 0 && thid < MAX_THREADS) ? g_threads[thid] : NULL;
    pthread_mutex_unlock(&g_thread_table_lock);
    if (!lt) return -1;

    if (arglen > 0 && argp) {
        lt->arg_copy = malloc(arglen);
        if (lt->arg_copy) memcpy(lt->arg_copy, argp, arglen);
        lt->arg_len = arglen;
    }
    if (pthread_create(&lt->thread, NULL, thread_trampoline, lt) != 0) {
        return -1;
    }
    lt->started = 1;
    return 0;
}

int sceKernelWaitThreadEnd(SceUID thid, int *stat, SceUInt *timeout) {
    (void)timeout;
    pthread_mutex_lock(&g_thread_table_lock);
    LinuxThread *lt = (thid > 0 && thid < MAX_THREADS) ? g_threads[thid] : NULL;
    pthread_mutex_unlock(&g_thread_table_lock);
    if (!lt) return -1;
    if (lt->started) {
        pthread_join(lt->thread, NULL);
        lt->started = 0;
    }
    if (stat) *stat = lt->ret;
    return 0;
}

int sceKernelDeleteThread(SceUID thid) {
    pthread_mutex_lock(&g_thread_table_lock);
    LinuxThread *lt = (thid > 0 && thid < MAX_THREADS) ? g_threads[thid] : NULL;
    if (lt) g_threads[thid] = NULL;
    pthread_mutex_unlock(&g_thread_table_lock);
    if (!lt) return -1;
    free(lt->arg_copy);
    free(lt);
    return 0;
}

int sceKernelExitDeleteThread(int status) {
    (void)status;
    pthread_exit(NULL);
    return 0;
}

int sceKernelDelayThread(SceUInt delay) {
    usleep(delay);
    return 0;
}

int sceKernelCreateLwMutex(SceKernelLwMutexWork *pWork, const char *pName,
                           unsigned int attr, int initCount, const void *pOptParam) {
    (void)pName; (void)attr; (void)initCount; (void)pOptParam;
    if (!pWork) return -1;
    pthread_mutexattr_t mattr;
    pthread_mutexattr_init(&mattr);
    pthread_mutexattr_settype(&mattr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&pWork->mtx, &mattr);
    pthread_mutexattr_destroy(&mattr);
    pWork->initialized = 1;
    return 0;
}

int sceKernelDeleteLwMutex(SceKernelLwMutexWork *pWork) {
    if (!pWork || !pWork->initialized) return -1;
    pthread_mutex_destroy(&pWork->mtx);
    pWork->initialized = 0;
    return 0;
}

int sceKernelLockLwMutex(SceKernelLwMutexWork *pWork, int lockCount, unsigned int *pTimeout) {
    (void)lockCount; (void)pTimeout;
    if (!pWork || !pWork->initialized) return -1;
    pthread_mutex_lock(&pWork->mtx);
    return 0;
}

int sceKernelUnlockLwMutex(SceKernelLwMutexWork *pWork, int unlockCount) {
    (void)unlockCount;
    if (!pWork || !pWork->initialized) return -1;
    pthread_mutex_unlock(&pWork->mtx);
    return 0;
}

/* ---- SDL2 + FreeType2 + Input State ---- */
static SDL_Window *g_window = NULL;
static SDL_Renderer *g_renderer = NULL;
static FT_Library g_ft = NULL;
static uint32_t g_clear_color = 0xFF090807;
static int g_quit_requested = 0;

static uint32_t g_mouse_buttons = 0;
static int g_mouse_x = 0;
static int g_mouse_y = 0;
static int g_mouse_moved = 0;
static int g_wheel_y = 0;
static int g_fullscreen = 0;
static int g_suppress_enter = 0;
static int g_win_w = 1280;
static int g_win_h = 720;
static SDL_GameController *g_pad = NULL;

int vt_linux_screen_w(void) {
    return g_win_w > 0 ? g_win_w : 1280;
}

int vt_linux_screen_h(void) {
    return g_win_h > 0 ? g_win_h : 720;
}

SDL_Renderer *kick_linux_get_renderer(void) {
    return g_renderer;
}

SDL_Window *kick_linux_get_window(void) {
    return g_window;
}

int kick_linux_poll_mouse_moved(void) {
    int m = g_mouse_moved;
    g_mouse_moved = 0;
    return m;
}

int kick_linux_poll_wheel(void) {
    int w = g_wheel_y;
    g_wheel_y = 0;
    return w;
}

void kick_linux_set_fullscreen(int fs) {
    g_fullscreen = fs ? 1 : 0;
    if (g_window) {
        SDL_SetWindowFullscreen(g_window, g_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    }
}

int kick_linux_is_fullscreen(void) {
    return g_fullscreen;
}

static void pump_sdl_events(void) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            g_quit_requested = 1;
        } else if (ev.type == SDL_WINDOWEVENT &&
                   (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                    ev.window.event == SDL_WINDOWEVENT_RESIZED)) {
            if (g_renderer) SDL_GetRendererOutputSize(g_renderer, &g_win_w, &g_win_h);
        } else if (ev.type == SDL_MOUSEMOTION) {
            g_mouse_moved = 1;
        } else if (ev.type == SDL_MOUSEWHEEL) {
            g_wheel_y += ev.wheel.y;
        } else if (ev.type == SDL_CONTROLLERDEVICEADDED && !g_pad) {
            g_pad = SDL_GameControllerOpen(ev.cdevice.which);
        } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED && g_pad) {
            SDL_GameControllerClose(g_pad);
            g_pad = NULL;
        }
    }
    if (g_renderer) {
        SDL_GetRendererOutputSize(g_renderer, &g_win_w, &g_win_h);
    }
    int mx = 0, my = 0;
    g_mouse_buttons = SDL_GetMouseState(&mx, &my);
    g_mouse_x = mx;
    g_mouse_y = my;
}

int sceCtrlSetSamplingMode(int mode) {
    (void)mode;
    return 0;
}

int sceCtrlPeekBufferPositive(int port, SceCtrlData *pad_data, int count) {
    (void)port; (void)count;
    if (!pad_data) return -1;
    memset(pad_data, 0, sizeof(*pad_data));
    pad_data->lx = 128;
    pad_data->ly = 128;
    pad_data->rx = 128;
    pad_data->ry = 128;

    pump_sdl_events();
    if (g_quit_requested) {
        exit(0);
    }

    const uint8_t *k = SDL_GetKeyboardState(NULL);
    uint32_t b = 0;
    if (k[SDL_SCANCODE_ESCAPE]) b |= SCE_CTRL_CIRCLE;

    if (g_pad) {
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_DPAD_UP)) b |= SCE_CTRL_UP;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) b |= SCE_CTRL_DOWN;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) b |= SCE_CTRL_LEFT;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) b |= SCE_CTRL_RIGHT;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_A)) b |= SCE_CTRL_CROSS;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_B)) b |= SCE_CTRL_CIRCLE;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_Y)) b |= SCE_CTRL_TRIANGLE;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_X)) b |= SCE_CTRL_SQUARE;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) b |= SCE_CTRL_LTRIGGER;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) b |= SCE_CTRL_RTRIGGER;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_START)) b |= SCE_CTRL_START;
        if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_BACK)) b |= SCE_CTRL_SELECT;
    }

    pad_data->buttons = b;
    return 1;
}

int sceCtrlReadBufferPositive(int port, SceCtrlData *pad_data, int count) {
    return sceCtrlPeekBufferPositive(port, pad_data, count);
}

int sceTouchSetSamplingState(uint32_t port, uint32_t state) {
    (void)port; (void)state;
    return 0;
}

int sceTouchGetSamplingState(uint32_t port, SceTouchSamplingState *pState) {
    (void)port;
    if (pState) *pState = SCE_TOUCH_SAMPLING_STATE_START;
    return 0;
}

int sceTouchGetPanelInfo(uint32_t port, SceTouchPanelInfo *pPanelInfo) {
    (void)port;
    if (!pPanelInfo) return -1;
    memset(pPanelInfo, 0, sizeof(*pPanelInfo));
    pPanelInfo->minDispX = 0;
    pPanelInfo->minDispY = 0;
    pPanelInfo->maxDispX = 1919;
    pPanelInfo->maxDispY = 1087;
    pPanelInfo->minAaX = 0;
    pPanelInfo->minAaY = 0;
    pPanelInfo->maxAaX = 1919;
    pPanelInfo->maxAaY = 1087;
    return 0;
}

int sceTouchPeek(uint32_t port, SceTouchData *pData, uint32_t nBufs) {
    (void)nBufs;
    if (!pData) return -1;
    memset(pData, 0, sizeof(*pData));
    if (port != SCE_TOUCH_PORT_FRONT) return 0;

    pump_sdl_events();
    if (g_mouse_buttons & SDL_BUTTON(SDL_BUTTON_LEFT)) {
        int win_w = 1, win_h = 1;
        if (g_window) SDL_GetWindowSize(g_window, &win_w, &win_h);
        if (win_w <= 0) win_w = 1;
        if (win_h <= 0) win_h = 1;
        pData->reportNum = 1;
        pData->report[0].id = 0;
        pData->report[0].force = 128;
        pData->report[0].x = (int16_t)((g_mouse_x * g_win_w) / win_w);
        pData->report[0].y = (int16_t)((g_mouse_y * g_win_h) / win_h);
    }
    return 1;
}

int sceTouchRead(uint32_t port, SceTouchData *pData, uint32_t nBufs) {
    return sceTouchPeek(port, pData, nBufs);
}

int sceDisplayWaitVblankStart(void) {
    SDL_Delay(16);
    return 0;
}

/* ---- vita2d Implementation ---- */
struct vita2d_texture {
    SDL_Texture *tex;
    void *pixels;
    unsigned int w;
    unsigned int h;
    unsigned int stride;
    int dirty;
};

struct vita2d_font {
    FT_Face face;
};

struct vita2d_pgf {
    FT_Face face;
};

int vita2d_init(void) {
    SDL_SetHint("SDL_VIDEO_X11_WMCLASS", "kick-linux");
    SDL_SetHint("SDL_APP_NAME", "Kick Linux");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return -1;
    }
    g_window = SDL_CreateWindow("Kick Linux",
                                SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                1280, 720,
                                SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!g_window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return -1;
    }
    {
        char icon_path[PATH_MAX];
        resolve_vita_path("app0:kick-linux.png", icon_path, sizeof(icon_path));
        int iw = 0, ih = 0, icomp = 0;
        unsigned char *icon_rgba = stbi_load(icon_path, &iw, &ih, &icomp, 4);
        if (icon_rgba && iw > 0 && ih > 0) {
            SDL_Surface *icon_surf = SDL_CreateRGBSurfaceWithFormatFrom(
                icon_rgba, iw, ih, 32, iw * 4, SDL_PIXELFORMAT_RGBA32);
            if (icon_surf) {
                SDL_SetWindowIcon(g_window, icon_surf);
                SDL_FreeSurface(icon_surf);
            }
            stbi_image_free(icon_rgba);
        }
    }
    g_renderer = SDL_CreateRenderer(g_window, -1,
                                    SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_renderer) {
        g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!g_renderer) return -1;

    SDL_GetRendererOutputSize(g_renderer, &g_win_w, &g_win_h);
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);

    if (FT_Init_FreeType(&g_ft) != 0) {
        fprintf(stderr, "FT_Init_FreeType failed\n");
        return -1;
    }
    return 1;
}

void vita2d_fini(void) {
    if (g_pad) {
        SDL_GameControllerClose(g_pad);
        g_pad = NULL;
    }
    if (g_ft) {
        FT_Done_FreeType(g_ft);
        g_ft = NULL;
    }
    if (g_renderer) {
        SDL_DestroyRenderer(g_renderer);
        g_renderer = NULL;
    }
    if (g_window) {
        SDL_DestroyWindow(g_window);
        g_window = NULL;
    }
    SDL_Quit();
}

void vita2d_set_clear_color(uint32_t color) {
    g_clear_color = color;
}

void vita2d_start_drawing(void) {
}

void vita2d_end_drawing(void) {
}

void vita2d_clear_screen(void) {
    uint8_t r = (g_clear_color >> 0) & 0xFF;
    uint8_t g = (g_clear_color >> 8) & 0xFF;
    uint8_t b = (g_clear_color >> 16) & 0xFF;
    uint8_t a = (g_clear_color >> 24) & 0xFF;
    SDL_SetRenderDrawColor(g_renderer, r, g, b, a);
    SDL_RenderClear(g_renderer);
}

void vita2d_swap_buffers(void) {
    SDL_RenderPresent(g_renderer);
}

void vita2d_wait_rendering_done(void) {
}

void *vita2d_get_context(void) { return g_renderer; }
void *vita2d_get_current_fb(void) { return (void *)1; }

void vita2d_enable_clipping(void) {
}

void vita2d_disable_clipping(void) {
    SDL_RenderSetClipRect(g_renderer, NULL);
}

void vita2d_set_clip_rectangle(int x_min, int y_min, int x_max, int y_max) {
    SDL_Rect r = { x_min, y_min, x_max - x_min, y_max - y_min };
    SDL_RenderSetClipRect(g_renderer, &r);
}

static void set_color(uint32_t color) {
    SDL_SetRenderDrawColor(g_renderer,
                           (color >> 0) & 0xFF,
                           (color >> 8) & 0xFF,
                           (color >> 16) & 0xFF,
                           (color >> 24) & 0xFF);
}

void vita2d_draw_rectangle(float x, float y, float w, float h, uint32_t color) {
    set_color(color);
    SDL_FRect r = { x, y, w, h };
    SDL_RenderFillRectF(g_renderer, &r);
}

void vita2d_draw_line(float x0, float y0, float x1, float y1, uint32_t color) {
    set_color(color);
    SDL_RenderDrawLineF(g_renderer, x0, y0, x1, y1);
}

void vita2d_draw_fill_circle(float cx, float cy, float radius, uint32_t color) {
    set_color(color);
    int r = (int)radius;
    for (int dy = -r; dy <= r; dy++) {
        int dx = (int)SDL_sqrtf((float)(r * r - dy * dy));
        SDL_RenderDrawLine(g_renderer, (int)cx - dx, (int)cy + dy, (int)cx + dx, (int)cy + dy);
    }
}

vita2d_texture *vita2d_create_empty_texture(unsigned int w, unsigned int h) {
    vita2d_texture *t = calloc(1, sizeof(vita2d_texture));
    if (!t) return NULL;
    t->w = w;
    t->h = h;
    t->stride = w * 4;
    t->pixels = calloc(1, (size_t)w * h * 4);
    t->tex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888,
                               SDL_TEXTUREACCESS_STREAMING, (int)w, (int)h);
    t->dirty = 1;
    if (!t->pixels || !t->tex) {
        vita2d_free_texture(t);
        return NULL;
    }
    SDL_SetTextureBlendMode(t->tex, SDL_BLENDMODE_BLEND);
    return t;
}

void vita2d_free_texture(vita2d_texture *texture) {
    if (!texture) return;
    if (texture->tex) SDL_DestroyTexture(texture->tex);
    free(texture->pixels);
    free(texture);
}

unsigned int vita2d_texture_get_width(const vita2d_texture *texture) {
    return texture ? texture->w : 0;
}

unsigned int vita2d_texture_get_height(const vita2d_texture *texture) {
    return texture ? texture->h : 0;
}

unsigned int vita2d_texture_get_stride(const vita2d_texture *texture) {
    return texture ? texture->stride : 0;
}

void *vita2d_texture_get_datap(const vita2d_texture *texture) {
    if (!texture) return NULL;
    ((vita2d_texture *)texture)->dirty = 1;
    return texture->pixels;
}

void vita2d_draw_texture_scale(const vita2d_texture *texture, float x, float y, float x_scale, float y_scale) {
    vita2d_draw_texture_tint_scale(texture, x, y, x_scale, y_scale, 0xFFFFFFFF);
}

void vita2d_draw_texture_tint_scale(const vita2d_texture *texture, float x, float y, float x_scale, float y_scale, uint32_t color) {
    if (!texture || !texture->tex) return;
    vita2d_texture *mut = (vita2d_texture *)texture;
    if (mut->dirty && mut->pixels) {
        SDL_UpdateTexture(mut->tex, NULL, mut->pixels, (int)mut->stride);
        mut->dirty = 0;
    }
    SDL_SetTextureColorMod(mut->tex, (color >> 0) & 0xFF, (color >> 8) & 0xFF, (color >> 16) & 0xFF);
    SDL_SetTextureAlphaMod(mut->tex, (color >> 24) & 0xFF);
    SDL_FRect dst = { x, y, (float)texture->w * x_scale, (float)texture->h * y_scale };
    SDL_RenderCopyF(g_renderer, mut->tex, NULL, &dst);
}

static vita2d_texture *texture_from_rgba(unsigned char *rgba, int w, int h) {
    if (!rgba || w <= 0 || h <= 0) return NULL;
    vita2d_texture *t = vita2d_create_empty_texture((unsigned int)w, (unsigned int)h);
    if (!t) {
        stbi_image_free(rgba);
        return NULL;
    }
    memcpy(t->pixels, rgba, (size_t)w * (size_t)h * 4);
    t->dirty = 1;
    stbi_image_free(rgba);
    return t;
}

vita2d_texture *vita2d_load_PNG_file(const char *filename) {
    char path[PATH_MAX];
    resolve_vita_path(filename, path, sizeof(path));
    int w = 0, h = 0, comp = 0;
    unsigned char *rgba = stbi_load(path, &w, &h, &comp, 4);
    return texture_from_rgba(rgba, w, h);
}

static size_t detect_png_size(const uint8_t *buf) {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (!buf || memcmp(buf, sig, 8) != 0) return 0;
    size_t pos = 8;
    for (int i = 0; i < 4096; i++) {
        uint32_t len = ((uint32_t)buf[pos] << 24) | ((uint32_t)buf[pos+1] << 16) |
                       ((uint32_t)buf[pos+2] << 8) | (uint32_t)buf[pos+3];
        const uint8_t *type = buf + pos + 4;
        pos += 12 + (size_t)len;
        if (memcmp(type, "IEND", 4) == 0) return pos;
    }
    return 0;
}

vita2d_texture *vita2d_load_PNG_buffer(const void *buffer) {
    size_t sz = detect_png_size((const uint8_t *)buffer);
    if (sz == 0) return NULL;
    int w = 0, h = 0, comp = 0;
    unsigned char *rgba = stbi_load_from_memory((const stbi_uc *)buffer, (int)sz, &w, &h, &comp, 4);
    return texture_from_rgba(rgba, w, h);
}

vita2d_texture *vita2d_load_JPEG_buffer(const void *buffer, unsigned long buffer_size) {
    if (!buffer || buffer_size == 0) return NULL;
    int w = 0, h = 0, comp = 0;
    unsigned char *rgba = stbi_load_from_memory((const stbi_uc *)buffer, (int)buffer_size, &w, &h, &comp, 4);
    return texture_from_rgba(rgba, w, h);
}

/* ---- FreeType2 Font Rendering ---- */
static uint32_t utf8_next(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    if (!*s) return 0;
    uint32_t cp;
    if (*s < 0x80) { cp = *s++; }
    else if ((*s & 0xE0) == 0xC0) { cp = (*s++ & 0x1F) << 6; if (*s) cp |= (*s++ & 0x3F); }
    else if ((*s & 0xF0) == 0xE0) { cp = (*s++ & 0x0F) << 12; if (*s) cp |= (*s++ & 0x3F) << 6; if (*s) cp |= (*s++ & 0x3F); }
    else if ((*s & 0xF8) == 0xF0) { cp = (*s++ & 0x07) << 18; if (*s) cp |= (*s++ & 0x3F) << 12; if (*s) cp |= (*s++ & 0x3F) << 6; if (*s) cp |= (*s++ & 0x3F); }
    else { cp = '?'; s++; }
    *p = (const char *)s;
    return cp;
}

vita2d_font *vita2d_load_font_file(const char *filename) {
    char path[PATH_MAX];
    resolve_vita_path(filename, path, sizeof(path));
    vita2d_font *f = calloc(1, sizeof(vita2d_font));
    if (!f) return NULL;
    if (FT_New_Face(g_ft, path, 0, &f->face) != 0) {
        free(f);
        return NULL;
    }
    return f;
}

void vita2d_free_font(vita2d_font *font) {
    if (!font) return;
    if (font->face) FT_Done_Face(font->face);
    free(font);
}

typedef struct {
    FT_Face face;
    unsigned int size;
    uint32_t cp;
    SDL_Texture *tex;
    int w;
    int h;
    int left;
    int top;
    int advance_x;
    unsigned int last_used;
} GlyphCacheEntry;

#define GLYPH_CACHE_CAP 512
static GlyphCacheEntry g_glyph_cache[GLYPH_CACHE_CAP];
static unsigned int g_glyph_tick = 1;

static const GlyphCacheEntry *get_cached_glyph(FT_Face face, unsigned int size, uint32_t cp) {
    g_glyph_tick++;
    int free_idx = -1;
    int lru_idx = 0;
    unsigned int lru_tick = UINT32_MAX;

    for (int i = 0; i < GLYPH_CACHE_CAP; i++) {
        GlyphCacheEntry *e = &g_glyph_cache[i];
        if (e->face == face && e->size == size && e->cp == cp) {
            e->last_used = g_glyph_tick;
            return e;
        }
        if (!e->face && free_idx < 0) free_idx = i;
        if (e->last_used < lru_tick) {
            lru_tick = e->last_used;
            lru_idx = i;
        }
    }

    FT_Set_Pixel_Sizes(face, 0, size);
    if (FT_Load_Char(face, cp, FT_LOAD_RENDER) != 0) return NULL;
    FT_GlyphSlot slot = face->glyph;
    FT_Bitmap *bmp = &slot->bitmap;

    int idx = (free_idx >= 0) ? free_idx : lru_idx;
    GlyphCacheEntry *dst = &g_glyph_cache[idx];
    if (dst->tex) {
        SDL_DestroyTexture(dst->tex);
        dst->tex = NULL;
    }

    dst->face = face;
    dst->size = size;
    dst->cp = cp;
    dst->w = (int)bmp->width;
    dst->h = (int)bmp->rows;
    dst->left = slot->bitmap_left;
    dst->top = slot->bitmap_top;
    dst->advance_x = (int)(slot->advance.x >> 6);
    dst->last_used = g_glyph_tick;

    if (bmp->width > 0 && bmp->rows > 0 && bmp->buffer) {
        SDL_Texture *tex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888,
                                             SDL_TEXTUREACCESS_STATIC, (int)bmp->width, (int)bmp->rows);
        if (tex) {
            uint32_t *buf = malloc((size_t)bmp->width * bmp->rows * 4);
            if (buf) {
                for (unsigned int row = 0; row < bmp->rows; row++) {
                    for (unsigned int col = 0; col < bmp->width; col++) {
                        uint8_t alpha = bmp->buffer[row * bmp->pitch + col];
                        buf[row * bmp->width + col] = ((uint32_t)alpha << 24) | 0x00FFFFFFU;
                    }
                }
                SDL_UpdateTexture(tex, NULL, buf, (int)bmp->width * 4);
                SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
                free(buf);
            }
            dst->tex = tex;
        }
    }
    return dst;
}

int vita2d_font_draw_text(vita2d_font *font, int x, int y, uint32_t color, unsigned int size, const char *text) {
    if (!font || !font->face || !text || !text[0]) return 0;
    int pen_x = x;
    int pen_y = y;
    uint8_t r = (color >> 0) & 0xFF;
    uint8_t g = (color >> 8) & 0xFF;
    uint8_t b = (color >> 16) & 0xFF;
    uint8_t a = (color >> 24) & 0xFF;

    const char *p = text;
    uint32_t cp;
    while ((cp = utf8_next(&p)) != 0) {
        const GlyphCacheEntry *ge = get_cached_glyph(font->face, size, cp);
        if (!ge) continue;
        if (ge->tex && ge->w > 0 && ge->h > 0) {
            SDL_SetTextureColorMod(ge->tex, r, g, b);
            SDL_SetTextureAlphaMod(ge->tex, a);
            SDL_Rect dst = { pen_x + ge->left, pen_y - ge->top, ge->w, ge->h };
            SDL_RenderCopy(g_renderer, ge->tex, NULL, &dst);
        }
        pen_x += ge->advance_x;
    }
    return pen_x - x;
}

int vita2d_font_text_width(vita2d_font *font, unsigned int size, const char *text) {
    if (!font || !font->face || !text || !text[0]) return 0;
    FT_Set_Pixel_Sizes(font->face, 0, size);
    int w = 0;
    const char *p = text;
    uint32_t cp;
    while ((cp = utf8_next(&p)) != 0) {
        if (FT_Load_Char(font->face, cp, FT_LOAD_DEFAULT) == 0) {
            w += (int)(font->face->glyph->advance.x >> 6);
        }
    }
    return w;
}

int vita2d_font_has_glyph(vita2d_font *font, uint32_t cp) {
    if (!font || !font->face) return 0;
    return FT_Get_Char_Index(font->face, cp) != 0;
}

vita2d_pgf *vita2d_load_default_pgf(void) {
    vita2d_font *f = vita2d_load_font_file("app0:assets/font.ttf");
    return (vita2d_pgf *)f;
}

void vita2d_free_pgf(vita2d_pgf *pgf) {
    vita2d_free_font((vita2d_font *)pgf);
}

int vita2d_pgf_draw_text(vita2d_pgf *pgf, int x, int y, uint32_t color, float scale, const char *text) {
    unsigned int sz = (unsigned int)(18.0f * scale);
    if (sz < 8) sz = 8;
    return vita2d_font_draw_text((vita2d_font *)pgf, x, y, color, sz, text);
}

int vita2d_pgf_text_width(vita2d_pgf *pgf, float scale, const char *text) {
    unsigned int sz = (unsigned int)(18.0f * scale);
    if (sz < 8) sz = 8;
    return vita2d_font_text_width((vita2d_font *)pgf, sz, text);
}

/* ---- Additional Thread & IME Stubs ---- */
SceUID sceKernelGetThreadId(void) { return 1; }
int sceKernelChangeThreadPriority(SceUID thid, int priority) { (void)thid; (void)priority; return 0; }
void sceImeParamInit(void *param) { if (param) memset(param, 0, 64); }
int sceImeOpen(const void *param) { (void)param; return 0; }
int sceImeUpdate(void) { return 0; }
int sceImeClose(void) { return 0; }

/* ---- SDL2 Text Input Bridge ---- */
void kick_linux_text_input_start(void) {
    SDL_StartTextInput();
}

void kick_linux_text_input_stop(void) {
    SDL_StopTextInput();
    g_suppress_enter = 1;
}

void kick_linux_text_input_poll(char *utf8_out, int max_bytes,
                                int *backspace, int *enter, int *escape) {
    if (utf8_out && max_bytes > 0) utf8_out[0] = '\0';
    if (backspace) *backspace = 0;
    if (enter) *enter = 0;
    if (escape) *escape = 0;

    if (g_renderer) SDL_GetRendererOutputSize(g_renderer, &g_win_w, &g_win_h);

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            exit(0);
        } else if (ev.type == SDL_WINDOWEVENT &&
                   (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                    ev.window.event == SDL_WINDOWEVENT_RESIZED)) {
            if (g_renderer) SDL_GetRendererOutputSize(g_renderer, &g_win_w, &g_win_h);
        } else if (ev.type == SDL_TEXTINPUT && utf8_out && max_bytes > 1) {
            size_t cur = strlen(utf8_out);
            size_t add = strlen(ev.text.text);
            if (cur + add < (size_t)max_bytes) {
                memcpy(utf8_out + cur, ev.text.text, add + 1);
            }
        } else if (ev.type == SDL_KEYDOWN) {
            if (ev.key.keysym.sym == SDLK_BACKSPACE && backspace) *backspace = 1;
            else if ((ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER) && enter) *enter = 1;
            else if (ev.key.keysym.sym == SDLK_ESCAPE && escape) *escape = 1;
        }
    }
}
