#ifndef _VITA2D_H_
#define _VITA2D_H_

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RGBA8
#define RGBA8(r, g, b, a) ((((uint32_t)(a) & 0xFF) << 24) | \
                           (((uint32_t)(b) & 0xFF) << 16) | \
                           (((uint32_t)(g) & 0xFF) << 8)  | \
                           (((uint32_t)(r) & 0xFF) << 0))
#endif

typedef struct vita2d_texture vita2d_texture;
typedef struct vita2d_font vita2d_font;
typedef struct vita2d_pgf vita2d_pgf;

int vita2d_init(void);
void vita2d_fini(void);
void vita2d_set_clear_color(uint32_t color);
void vita2d_start_drawing(void);
void vita2d_end_drawing(void);
void vita2d_clear_screen(void);
void vita2d_swap_buffers(void);
void vita2d_wait_rendering_done(void);
void *vita2d_get_context(void);
void *vita2d_get_current_fb(void);

void vita2d_enable_clipping(void);
void vita2d_disable_clipping(void);
void vita2d_set_clip_rectangle(int x_min, int y_min, int x_max, int y_max);

void vita2d_draw_rectangle(float x, float y, float w, float h, uint32_t color);
void vita2d_draw_line(float x0, float y0, float x1, float y1, uint32_t color);
void vita2d_draw_fill_circle(float x, float y, float radius, uint32_t color);

vita2d_texture *vita2d_create_empty_texture(unsigned int w, unsigned int h);
void vita2d_free_texture(vita2d_texture *texture);
unsigned int vita2d_texture_get_width(const vita2d_texture *texture);
unsigned int vita2d_texture_get_height(const vita2d_texture *texture);
unsigned int vita2d_texture_get_stride(const vita2d_texture *texture);
void *vita2d_texture_get_datap(const vita2d_texture *texture);
void vita2d_draw_texture_scale(const vita2d_texture *texture, float x, float y, float x_scale, float y_scale);
void vita2d_draw_texture_tint_scale(const vita2d_texture *texture, float x, float y, float x_scale, float y_scale, uint32_t color);

vita2d_texture *vita2d_load_PNG_file(const char *filename);
vita2d_texture *vita2d_load_PNG_buffer(const void *buffer);
vita2d_texture *vita2d_load_JPEG_buffer(const void *buffer, unsigned long buffer_size);

vita2d_font *vita2d_load_font_file(const char *filename);
void vita2d_free_font(vita2d_font *font);
int vita2d_font_draw_text(vita2d_font *font, int x, int y, uint32_t color, unsigned int size, const char *text);
int vita2d_font_text_width(vita2d_font *font, unsigned int size, const char *text);
int vita2d_font_has_glyph(vita2d_font *font, uint32_t cp);

vita2d_pgf *vita2d_load_default_pgf(void);
void vita2d_free_pgf(vita2d_pgf *pgf);
int vita2d_pgf_draw_text(vita2d_pgf *pgf, int x, int y, uint32_t color, float scale, const char *text);
int vita2d_pgf_text_width(vita2d_pgf *pgf, float scale, const char *text);

#ifdef __cplusplus
}
#endif

#endif
