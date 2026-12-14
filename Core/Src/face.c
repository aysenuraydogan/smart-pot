/* Eye and mouth animations */
#include "face.h"
#include "gfx.h"
#include <stdbool.h>

#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_RED     RGB565(255, 40, 60)
#define C_PINK    RGB565(255, 110, 150)
#define C_CYAN    RGB565(0, 200, 255)
#define C_BLUE    RGB565(60, 150, 255)

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline float fabsf_(float x) { return x < 0 ? -x : x; }
static inline float fminf_(float a, float b) { return a < b ? a : b; }

static uint32_t rngState = 2463534242u;
static uint32_t rng(void)
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return rngState;
}
int32_t Face_Rand(int32_t lo, int32_t hi) { return lo + (int32_t)(rng() % (uint32_t)(hi - lo)); }
void Face_Seed(uint32_t s) { rngState ^= s; if (!rngState) rngState = 1; }

static float lookX = 0, lookY = 0, tLookX = 0, tLookY = 0;
static uint32_t nextLook = 0, nextBlink = 0, blinkStart = 0;
static bool blinking = false;
static float openness = 1.0f;

void Face_Init(uint32_t now)
{
    nextBlink = now + 2000;
    nextLook = now + 1000;
}

static float blinkOpenness(uint32_t now)
{
    const uint32_t D = 180;
    if (!blinking) {
        if (now < nextBlink) return 1.0f;
        blinking = true;
        blinkStart = now;
    }
    uint32_t t = now - blinkStart;
    if (t >= D) {
        blinking = false;
        nextBlink = now + (uint32_t)Face_Rand(2000, 5000);
        return 1.0f;
    }
    float p = (float)t / (float)D;
    return fabsf_(p * 2.0f - 1.0f);
}

void Face_Update(uint32_t now, Mood m)
{
    openness = blinkOpenness(now);
    if (m == M_FOCUS)       { tLookX = 0; tLookY = 0.6f; }
    else if (m == M_THIRSTY){ tLookX = 0; tLookY = 0.7f; }    /* tired, looks down */
    else if (m == M_SLEEPY) { tLookX = 0; tLookY = 0.5f; }
    else if (now >= nextLook) {
        tLookX = (float)Face_Rand(-100, 101) / 100.0f;
        tLookY = (float)Face_Rand(-60, 61) / 100.0f;
        if (Face_Rand(0, 3) == 0) { tLookX = 0; tLookY = 0; }
        nextLook = now + (uint32_t)Face_Rand(1500, 4000);
    }
    lookX += (tLookX - lookX) * 0.2f;
    lookY += (tLookY - lookY) * 0.2f;
}

static void drawEye(int cx, int cy, float s, Mood m)
{
    int w = (int)(34 * s);
    int h = (int)(42 * s);
    if (m == M_SURPRISED) { w = w * 115 / 100; h = h * 115 / 100; }
    int R = w / 2;

    if (m == M_HAPPY) {
        gfx_fillCircle(cx, cy, R, C_WHITE);
        gfx_fillCircle(cx, cy + R * 6 / 10, R + 2, C_BLACK);
        return;
    }
    if (m == M_LOVE) {
        int r = R / 2 + 1;
        gfx_fillCircle(cx - r + 1, cy - r / 2, r, C_RED);
        gfx_fillCircle(cx + r - 1, cy - r / 2, r, C_RED);
        gfx_fillTriangle(cx - 2 * r + 1, cy - r / 4, cx + 2 * r - 1, cy - r / 4, cx, cy + R, C_RED);
        return;
    }

    float o = openness;
    if (m == M_SLEEPY) o = fminf_(o, 0.3f);
    if (m == M_FOCUS)  o = fminf_(o, 0.65f);
    if (m == M_THIRSTY) o = fminf_(o, 0.8f);

    if (o < 0.15f) {
        gfx_fillRoundRect(cx - w / 2, cy - 2, w, 4, 2, C_WHITE);
        return;
    }

    int eh = imax(6, (int)(h * o));
    int rr = imin((int)(10 * s), eh / 2);
    gfx_fillRoundRect(cx - w / 2, cy - eh / 2, w, eh, rr, C_WHITE);

    int pr = (m == M_SURPRISED) ? (int)(6 * s) : (int)(10 * s);
    pr = imax(2, imin(pr, eh / 2 - 2));
    int px = cx + (int)(lookX * (float)imax(0, w / 2 - pr - 2));
    int py = cy + (int)(lookY * (float)imax(0, eh / 2 - pr - 2));
    gfx_fillCircle(px, py, pr, C_BLACK);
    gfx_fillCircle(px - pr / 3, py - pr / 3, imax(1, pr / 4), C_WHITE);

    if (m == M_THIRSTY) {                      /* droopy outer lids = tired, thirsty look */
        int top = cy - eh / 2 - 1, x0 = cx - w / 2 - 1, x1 = cx + w / 2 + 1;
        if (cx < GFX_W / 2) gfx_fillTriangle(x0, top, x1, top, x0, top + eh * 6 / 10, C_BLACK);
        else                gfx_fillTriangle(x0, top, x1, top, x1, top + eh * 6 / 10, C_BLACK);
    }
}

void Face_DrawDrop(int cx, int cy, int r, uint16_t color)
{
    gfx_fillCircle(cx, cy, r, color);
    gfx_fillTriangle(cx - r, cy - 1, cx + r, cy - 1, cx, cy - r * 2 - 2, color);
    gfx_fillCircle(cx - r / 3, cy - r / 4, r > 3 ? r / 4 : 1, C_WHITE);   /* shine */
}

void Face_DrawEyes(int cxL, int cxR, int cy, float scale, Mood m)
{
    drawEye(cxL, cy, scale, m);
    drawEye(cxR, cy, scale, m);
}

void Face_DrawMouth(int cx, int cy, Mood m)
{
    const int r = 7;
    switch (m) {
    case M_HAPPY:
    case M_LOVE:
        gfx_fillCircle(cx, cy, r, C_PINK);
        gfx_fillRect(cx - r - 1, cy - r - 1, 2 * r + 3, r + 1, C_BLACK);
        break;
    case M_SURPRISED:
        gfx_fillCircle(cx, cy, 5, C_PINK);
        gfx_fillCircle(cx, cy, 2, C_BLACK);
        break;
    case M_THIRSTY:                            /* open mouth, tongue out, water drop wish */
        gfx_fillRoundRect(cx - 7, cy - 4, 14, 9, 4, C_PINK);
        gfx_fillRoundRect(cx - 5, cy - 2, 10, 4, 2, C_BLACK);
        gfx_fillRoundRect(cx - 3, cy + 2, 7, 7, 3, C_RED);
        Face_DrawDrop(cx + 58, cy - 58, 6, C_BLUE);
        break;
    case M_SLEEPY:
        gfx_fillRoundRect(cx - 4, cy, 8, 3, 1, C_PINK);
        gfx_text(cx + 40, cy - 70, "z Z", C_CYAN, 1);
        break;
    default:
        gfx_fillRoundRect(cx - 5, cy, 10, 3, 1, C_PINK);
        break;
    }
}
