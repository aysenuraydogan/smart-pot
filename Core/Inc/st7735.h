#ifndef ST7735_H
#define ST7735_H

#include <stdint.h>

/* Landscape mode (160x128).
   If red and blue are swapped, use 0xA8 instead of 0xA0.
   If the image is flipped/mirrored, try 0x60 (or 0x68). */
#define ST7735_MADCTL   0xA0

/* If a strip of garbage pixels shows at the edge, set offsets to 1-2 */
#define ST7735_XOFF     1
#define ST7735_YOFF     2

#define ST7735_WIDTH    160
#define ST7735_HEIGHT   128

void ST7735_Init(void);
void ST7735_PushFramebuffer(const uint16_t *fb);

#endif
