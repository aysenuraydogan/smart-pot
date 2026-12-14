#ifndef GFX_LIB_H
#define GFX_LIB_H

#include <stdint.h>

#define GFX_W 160
#define GFX_H 128

#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

/* Frame buffer (40 KB). Everything is drawn here, then sent to the display at once. */
extern uint16_t gfx_fb[GFX_W * GFX_H];

void gfx_fill(uint16_t c);
void gfx_hline(int x, int y, int w, uint16_t c);
void gfx_fillRect(int x, int y, int w, int h, uint16_t c);
void gfx_fillCircle(int cx, int cy, int r, uint16_t c);
void gfx_fillRoundRect(int x, int y, int w, int h, int r, uint16_t c);
void gfx_fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c);

void gfx_char(int x, int y, char ch, uint16_t c, int size);
void gfx_text(int x, int y, const char *s, uint16_t c, int size);
int  gfx_textWidth(const char *s, int size);
void gfx_textCenter(const char *s, int y, uint16_t c, int size);

#endif
