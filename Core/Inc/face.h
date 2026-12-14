#ifndef FACE_H
#define FACE_H

#include <stdint.h>

typedef enum { M_NEUTRAL, M_HAPPY, M_LOVE, M_SURPRISED, M_SLEEPY, M_FOCUS, M_THIRSTY } Mood;

void Face_Seed(uint32_t s);
void Face_Init(uint32_t now);
void Face_Update(uint32_t now, Mood m);                 /* blink + gaze, once per frame */
void Face_DrawEyes(int cxL, int cxR, int cy, float scale, Mood m);
void Face_DrawMouth(int cx, int cy, Mood m);
void Face_DrawDrop(int cx, int cy, int r, uint16_t color);   /* water drop icon */
int32_t Face_Rand(int32_t lo, int32_t hi);              /* [lo, hi) */

#endif
