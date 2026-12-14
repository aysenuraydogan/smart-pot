/*
  SMART POT - User interface (state machine) + Pomodoro + pot-to-pot communication
  Board: STM32F407G-DISC1

  Screens (state machine):
     HOME (face) --OK--> MENU --> POMODORO / SETTINGS / message to friend
          |                ^
          +------DOWN------+--> POMODORO

  3 buttons (buttons.h -> BUTTON_COUNT 3):
     PE10 = UP, PE11 = OK (long press = BACK), PE12 = DOWN
  2 buttons (BUTTON_COUNT 2):
     PE10 = NEXT (long = BACK), PE11 = OK (long = BACK)

  Link messages (USART2, one message per line, terminated by '\n'):
     HELLO, PING, PONG            connection
     ST:I / ST:W / ST:B / ST:P    my state: idle / focusing / on break / paused
     HEART, WAVE                  heart, hello
     POMO_START:w,b,l,n           start together (seconds: focus, break, long break; n = long break every n)
     POMO_PAUSE, POMO_RESUME      pause / resume (together mode)
     POMO_RESET, POMO_SKIP        reset / skip phase (together mode)
     POMO_DONE                    I finished a focus session
     ENV:t,p                      my temperature and pressure x10 (e.g. ENV:234,10132)
     PLANT:W                      my plant was watered
     TANK:L / TANK:O              my water tank is low / ok (on change and every 5 s)
*/
#include "app.h"
#include "main.h"
#include "st7735.h"
#include "gfx.h"
#include "buttons.h"
#include "pomo.h"
#include "link.h"
#include "face.h"
#include "bmp280.h"
#include "plant.h"
#include "ds_rtc.h"

/* ---------------- Hardware timer ----------------
   APP_TIM (TIM6 on DISC1, TIM3 on NUCLEO-F411, see board.h) gives an interrupt
   every 100 ms (Prescaler 8399, Period 999 at an 84 MHz timer clock).
   Pomodoro, sensors, clock and plant care are timed with these ticks.
   Animation and button debounce still use SysTick (HAL_GetTick, 1 ms).
   Set USE_HW_TIMER to 0 if the timer is not enabled in the .ioc file. */
#define USE_HW_TIMER 1

#include "board.h"
#if USE_HW_TIMER
#include "tim.h"
static volatile uint32_t hw_ticks = 0;              /* +1 every 100 ms */

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == APP_TIM_INSTANCE) hw_ticks++;
}
static uint32_t timerMs(void) { return hw_ticks * 100u; }
#else
static uint32_t timerMs(void) { return HAL_GetTick(); }
#endif
#include <string.h>
#include <stdbool.h>

/* ---------------- Colors ---------------- */
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_PINK    RGB565(255, 110, 150)
#define C_GRAY    RGB565(110, 110, 110)
#define C_DGRAY   RGB565(35, 35, 45)
#define C_LGRAY   RGB565(200, 200, 200)
#define C_GREEN   RGB565(40, 220, 90)
#define C_ORANGE  RGB565(255, 150, 0)
#define C_CYAN    RGB565(0, 200, 255)
#define C_BANNER  RGB565(40, 40, 110)
#define C_HEADER  RGB565(25, 25, 60)
#define C_SEL     RGB565(60, 70, 170)
#define C_RED     RGB565(255, 60, 60)

#define SLEEP_AFTER_MS    120000u   /* sleepy face after 2 min without input */
#define MENU_TIMEOUT_MS   20000u    /* leave menu after 20 s without input */
#define FRAME_MS          33u       /* ~30 FPS */
#define STATUS_EVERY_MS   3000u     /* send my state every 3 s (also acts as ping) */
#define LINK_TIMEOUT_MS   10000u
#define SENSOR_EVERY_MS   1000u     /* read BMP280 once per second */
#define SENSOR_RETRY_MS   5000u     /* retry init if the sensor is missing */
#define ENV_EVERY_MS      5000u     /* send my temperature/pressure to friend */
#define RTC_EVERY_MS      500u      /* read the clock twice per second */
#define POMO_BEEP_MS      2000u     /* buzzer length when a focus or break session ends */

#if BUTTON_COUNT == 3
  #define HINT_LIST   "^v:Move OK:Pick hold:Back"
  #define HINT_EDIT   "^v:Change   OK:Done"
#else
  #define HINT_LIST   "A:Next B:Select hold:Back"
  #define HINT_EDIT   "A:Increase   B:Done"
#endif

/* ---------------- State machine ---------------- */
typedef enum { UI_HOME, UI_MENU, UI_POMO, UI_SETTINGS, UI_SENSORS, UI_CLOCKSET } UiState;
static UiState ui = UI_HOME;

/* Menu */
enum { MI_POMO, MI_SENSORS, MI_WATER, MI_TOGETHER, MI_HEART, MI_WAVE, MI_SETTINGS, MI_HOME, MI_COUNT };
static const char *const menuItems[MI_COUNT] = {
    "Pomodoro", "Sensors", "Water plant", "Start together", "Send heart", "Say hello", "Settings", "Home"
};
static int menuSel = 0, menuTop = 0;

/* Settings */
typedef struct {
    uint8_t workMin, breakMin, longMin, longEvery;
    bool demo;
} Settings;
static Settings cfg = { 25, 5, 15, 4, false };

enum { SI_WORK, SI_BREAK, SI_LONG, SI_EVERY, SI_DEMO, SI_SOUND, SI_CLOCK, SI_BACK, SI_COUNT };
typedef struct { const char *label; uint8_t *val; uint8_t min, max, step; const char *unit; } NumDef;
static const NumDef numDefs[4] = {
    { "Focus",         &cfg.workMin,   5, 60, 5, "min" },
    { "Break",         &cfg.breakMin,  1, 30, 1, "min" },
    { "Long break",    &cfg.longMin,   5, 45, 5, "min" },
    { "Long every",    &cfg.longEvery, 2,  8, 1, ""    },
};
static int setSel = 0, setTop = 0;
static bool editing = false;

#define VISIBLE_ROWS 5

/* Face / banner */
static Mood tempMood = M_NEUTRAL;
static uint32_t tempMoodUntil = 0;
static char bannerText[27] = "";
static uint32_t bannerUntil = 0;
static uint32_t lastKeyAt = 0;

/* Communication */
static bool together = false;           /* are we in together mode */
static char friendState = 0;            /* 'I','W','B','P' */
static uint32_t lastRx = 0, lastStatus = 0, lastFrame = 0;
static char lastSentState = 0;

/* Sensors */
static uint32_t lastSensor = 0, lastSensorTry = 0, lastEnv = 0;
static bool friendEnv = false;          /* got a temperature from friend */
static int32_t friendT10 = 0;           /* friend temperature x10 */
static uint32_t friendEnvAt = 0;
static uint32_t lastRtc = 0, lastRtcTry = 0;
static bool wateredTimeValid = false;

/* Water tank state (with a small delay so it does not flicker) */
static bool tankLow = false;
static uint32_t tankChangeSince = 0;
static bool friendTankLow = false;
static uint32_t friendTankAt = 0, lastTankSent = 0;
static uint8_t wateredH = 0, wateredM = 0;

/* Clock setting screen: 0 hour, 1 minute, 2 day, 3 month, 4 year */
static int clkField = 0;
static int clkVal[5];
static const int clkMin[5] = { 0,  0,  1,  1, 2024 };
static const int clkMax[5] = { 23, 59, 31, 12, 2099 };

/* ---------------- Helpers ---------------- */
static void setTempMood(Mood m, uint32_t ms) { tempMood = m; tempMoodUntil = HAL_GetTick() + ms; }

static void showBanner(const char *txt)
{
    strncpy(bannerText, txt, sizeof(bannerText) - 1);
    bannerText[sizeof(bannerText) - 1] = 0;
    bannerUntil = HAL_GetTick() + 2500;
}

static bool linkUp(uint32_t now) { return lastRx != 0 && (now - lastRx) < LINK_TIMEOUT_MS; }

static void currentDurations(PomoDurations *d)
{
    if (cfg.demo) { d->workS = 60; d->breakS = 20; d->longS = 30; }
    else {
        d->workS  = cfg.workMin  * 60u;
        d->breakS = cfg.breakMin * 60u;
        d->longS  = cfg.longMin  * 60u;
    }
    d->longEvery = cfg.longEvery;
}

static char myState(void)
{
    switch (Pomo_Phase()) {
    case P_IDLE: return 'I';
    case P_WORK: return Pomo_Paused() ? 'P' : 'W';
    default:     return Pomo_Paused() ? 'P' : 'B';
    }
}

static char *utoa_(uint32_t v, char *p)    /* writes to p, returns end */
{
    char tmp[11]; int n = 0;
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}

static const char *parseU32(const char *s, uint32_t *out)
{
    uint32_t v = 0; bool any = false;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (uint32_t)(*s++ - '0'); any = true; }
    *out = v;
    return any ? s : 0;
}

static void formatMMSS(uint32_t ms, char *buf)
{
    uint32_t sec = (ms + 999) / 1000;
    uint32_t mm = sec / 60, ss = sec % 60;
    if (mm > 99) mm = 99;
    buf[0] = (char)('0' + mm / 10); buf[1] = (char)('0' + mm % 10); buf[2] = ':';
    buf[3] = (char)('0' + ss / 10); buf[4] = (char)('0' + ss % 10); buf[5] = 0;
}

/* ---------------- Pomodoro actions (forwarded to friend when needed) ---------------- */
static void sendStart(const PomoDurations *d)
{
    char m[40] = "POMO_START:";
    char *p = m + strlen(m);
    p = utoa_(d->workS, p);  *p++ = ',';
    p = utoa_(d->breakS, p); *p++ = ',';
    p = utoa_(d->longS, p);  *p++ = ',';
    utoa_(d->longEvery, p);
    Link_Send(m);
}

static void actStartWork(void)
{
    PomoDurations d;
    currentDurations(&d);
    Pomo_Start(&d);
    if (together) sendStart(&d);
}

static void actStartTogether(void)
{
    PomoDurations d;
    currentDurations(&d);
    together = true;
    Pomo_Start(&d);
    sendStart(&d);
    showBanner(linkUp(HAL_GetTick()) ? "Started together!" : "Invite sent");
}

static void actTogglePause(void)
{
    bool p = !Pomo_Paused();
    Pomo_SetPaused(p);
    if (together) Link_Send(p ? "POMO_PAUSE" : "POMO_RESUME");
}

static void actReset(void)
{
    if (together) Link_Send("POMO_RESET");
    together = false;
    Pomo_Reset();
    showBanner("Reset");
}

static void actSkip(void)
{
    Pomo_Skip();
    if (together) Link_Send("POMO_SKIP");
}

static void actHeart(void)
{
    Link_Send("HEART");
    setTempMood(M_HAPPY, 1500);
    showBanner("Heart sent");
}

static void actWave(void)
{
    Link_Send("WAVE");
    setTempMood(M_HAPPY, 1500);
    showBanner("Hello sent");
}

/* ---------------- List helper ---------------- */
static void listMove(int *sel, int *top, int count, int dir)
{
    *sel = (*sel + dir + count) % count;
    if (*sel < *top) *top = *sel;
    if (*sel >= *top + VISIBLE_ROWS) *top = *sel - VISIBLE_ROWS + 1;
}

static void adjustNum(int item, int dir, bool wrap)
{
    const NumDef *d = &numDefs[item];
    int v = (int)*d->val + dir * (int)d->step;
    if (v > d->max) v = wrap ? d->min : d->max;
    if (v < d->min) v = wrap ? d->max : d->min;
    *d->val = (uint8_t)v;
}

/* ---------------- Key events -> state transitions ---------------- */
static void onKey(Key k)
{
    switch (ui) {
    case UI_HOME:
        if (k == KEY_OK)        { ui = UI_MENU; menuSel = 0; menuTop = 0; }
        else if (k == KEY_DOWN) ui = UI_POMO;
        else if (k == KEY_UP)   actHeart();
        break;

    case UI_MENU:
        if (k == KEY_UP)        listMove(&menuSel, &menuTop, MI_COUNT, -1);
        else if (k == KEY_DOWN) listMove(&menuSel, &menuTop, MI_COUNT, +1);
        else if (k == KEY_BACK) ui = UI_HOME;
        else if (k == KEY_OK) {
            switch (menuSel) {
            case MI_POMO:     ui = UI_POMO; break;
            case MI_SENSORS:  ui = UI_SENSORS; break;
            case MI_WATER:    Plant_RequestCheck(); showBanner("Checking soil..."); break;
            case MI_TOGETHER: actStartTogether(); ui = UI_POMO; break;
            case MI_HEART:    actHeart(); break;
            case MI_WAVE:     actWave(); break;
            case MI_SETTINGS: ui = UI_SETTINGS; setSel = 0; setTop = 0; editing = false; break;
            default:          ui = UI_HOME; break;
            }
        }
        break;

    case UI_POMO:
        if (k == KEY_OK) {
            if (Pomo_Phase() == P_IDLE) actStartWork();
            else actTogglePause();
        } else if (k == KEY_BACK) {
            ui = UI_MENU;
        } else if (k == KEY_UP) {
            actHeart();
        } else if (k == KEY_DOWN) {
            if (Pomo_Paused()) actReset();
            else if (Pomo_Phase() == P_BREAK || Pomo_Phase() == P_LONG_BREAK) actSkip();
        }
        break;

    case UI_SENSORS:
        if (k == KEY_OK || k == KEY_BACK) ui = UI_MENU;
        break;

    case UI_CLOCKSET: {
        int f = clkField;
        if (k == KEY_UP || (k == KEY_DOWN && BUTTON_COUNT != 3)) {
            clkVal[f] = (clkVal[f] >= clkMax[f]) ? clkMin[f] : clkVal[f] + 1;
        } else if (k == KEY_DOWN) {
            clkVal[f] = (clkVal[f] <= clkMin[f]) ? clkMax[f] : clkVal[f] - 1;
        } else if (k == KEY_OK) {
            if (++clkField > 4) {
                bool okSet = RTC_Set((uint8_t)clkVal[0], (uint8_t)clkVal[1], 0,
                                     (uint8_t)clkVal[2], (uint8_t)clkVal[3], (uint16_t)clkVal[4]);
                showBanner(okSet ? "Time saved" : "RTC write failed");
                ui = UI_SETTINGS;
            }
        } else if (k == KEY_BACK) {
            ui = UI_SETTINGS;
        }
        break;
    }

    case UI_SETTINGS:
        if (editing) {
            if (k == KEY_UP)        adjustNum(setSel, +1, false);
            else if (k == KEY_DOWN) adjustNum(setSel, BUTTON_COUNT == 3 ? -1 : +1, BUTTON_COUNT != 3);
            else                    editing = false;          /* OK or BACK: finish */
        } else {
            if (k == KEY_UP)        listMove(&setSel, &setTop, SI_COUNT, -1);
            else if (k == KEY_DOWN) listMove(&setSel, &setTop, SI_COUNT, +1);
            else if (k == KEY_BACK) ui = UI_MENU;
            else if (k == KEY_OK) {
                if (setSel == SI_DEMO) {
                    cfg.demo = !cfg.demo;
                    showBanner(cfg.demo ? "Demo: 1 min / 20 s" : "Normal durations");
                } else if (setSel == SI_SOUND) {
                    Buzzer_SetEnabled(!Buzzer_Enabled());
                    if (Buzzer_Enabled()) Buzzer_Beep(150);
                } else if (setSel == SI_CLOCK) {
                    if (!RTC_IsOk()) showBanner("RTC not found");
                    else {
                        clkVal[0] = rtc_hours; clkVal[1] = rtc_minutes;
                        clkVal[2] = rtc_day;   clkVal[3] = rtc_month; clkVal[4] = rtc_year;
                        for (int i = 0; i < 5; i++) {
                            if (clkVal[i] < clkMin[i] || clkVal[i] > clkMax[i]) clkVal[i] = clkMin[i];
                        }
                        clkField = 0;
                        ui = UI_CLOCKSET;
                    }
                } else if (setSel == SI_BACK) ui = UI_MENU;
                else editing = true;
            }
        }
        break;
    }
}

/* ---------------- Incoming messages ---------------- */
static void handleMsg(const char *m, uint32_t now)
{
    lastRx = now;

    if (!strcmp(m, "PING")) {
        Link_Send("PONG");
    } else if (!strncmp(m, "ST:", 3)) {
        friendState = m[3];
    } else if (!strncmp(m, "ENV:", 4)) {          /* ENV:<temp x10>,<pressure x10> */
        const char *p = m + 4;
        bool neg = (*p == '-');
        if (neg) p++;
        uint32_t v;
        if (parseU32(p, &v)) {
            friendT10 = neg ? -(int32_t)v : (int32_t)v;
            friendEnv = true;
            friendEnvAt = now;
        }
    } else if (!strcmp(m, "HEART")) {
        setTempMood(M_LOVE, 3000);
        showBanner("<3 Heart received!");
    } else if (!strcmp(m, "WAVE")) {
        setTempMood(M_SURPRISED, 2000);
        showBanner("Your friend says hi!");
    } else if (!strncmp(m, "POMO_START", 10)) {
        PomoDurations d;
        currentDurations(&d);                      /* without parameters use my own settings */
        if (m[10] == ':') {
            uint32_t v[4];
            const char *p = m + 11;
            int i = 0;
            for (; i < 4 && p; i++) {
                p = parseU32(p, &v[i]);
                if (p && *p == ',') p++;
            }
            if (p && i == 4 && v[0] && v[1] && v[2]) {
                d.workS = v[0]; d.breakS = v[1]; d.longS = v[2]; d.longEvery = (uint8_t)v[3];
            }
        }
        together = true;
        Pomo_Start(&d);
        ui = UI_POMO;
        editing = false;
        setTempMood(M_SURPRISED, 1500);
        showBanner("Let's focus together!");
    } else if (!strcmp(m, "POMO_PAUSE")) {
        if (together) { Pomo_SetPaused(true);  showBanner("Friend paused"); }
    } else if (!strcmp(m, "POMO_RESUME")) {
        if (together) { Pomo_SetPaused(false); showBanner("Resumed"); }
    } else if (!strcmp(m, "POMO_RESET")) {
        if (together) { together = false; Pomo_Reset(); showBanner("Friend reset timer"); }
    } else if (!strcmp(m, "POMO_SKIP")) {
        if (together) Pomo_Skip();
    } else if (!strcmp(m, "PLANT:W")) {
        setTempMood(M_HAPPY, 2000);
        showBanner("Friend's plant watered");
    } else if (!strncmp(m, "TANK:", 5)) {
        bool low = (m[5] == 'L');
        if (low && !friendTankLow) { setTempMood(M_SURPRISED, 2500); showBanner("Friend's water is low!"); }
        if (!low && friendTankLow) showBanner("Friend refilled water");
        friendTankLow = low;
        friendTankAt = now;
    } else if (!strcmp(m, "POMO_DONE")) {
        if (!together) { setTempMood(M_HAPPY, 3000); showBanner("Your friend finished!"); }
    }
    /* HELLO / PONG: only refresh the link indicator */
}

/* ---------------- Drawing ---------------- */
static Mood currentMood(uint32_t now)
{
    if (now < tempMoodUntil) return tempMood;
    if (Pomo_Phase() == P_WORK && !Pomo_Paused()) return M_FOCUS;
    if (tankLow) return M_THIRSTY;                                  /* water tank is low */
    if (!Pomo_Running() && now - lastKeyAt > SLEEP_AFTER_MS) return M_SLEEPY;
    return M_NEUTRAL;
}

static uint16_t phaseColor(void)
{
    if (Pomo_Paused()) return C_GRAY;
    return (Pomo_Phase() == P_BREAK || Pomo_Phase() == P_LONG_BREAK) ? C_GREEN : C_ORANGE;
}

static const char *phaseLabel(void)
{
    if (Pomo_Paused()) return "PAUSED";
    switch (Pomo_Phase()) {
    case P_WORK:       return "FOCUS";
    case P_BREAK:      return "BREAK";
    case P_LONG_BREAK: return "LONG BREAK";
    default:           return "READY";
    }
}

static void drawHeader(const char *title, uint32_t now)
{
    gfx_fillRect(0, 0, GFX_W, 13, C_HEADER);
    gfx_text(4, 3, title, C_WHITE, 1);
    if (together) gfx_text(128, 3, "<3", C_PINK, 1);
    gfx_fillCircle(153, 6, 3, linkUp(now) ? C_GREEN : C_GRAY);
}

static void drawHint(const char *h)
{
    gfx_fillRect(0, 116, GFX_W, 12, C_DGRAY);
    gfx_text(2, 118, h, C_LGRAY, 1);
}

static void drawRow(int y, bool sel, uint16_t barColor)
{
    if (sel) gfx_fillRoundRect(3, y, GFX_W - 12, 18, 4, barColor);
}

static void drawScrollMarks(int top, int count)
{
    if (top > 0)                    gfx_text(152, 18, "^", C_GRAY, 1);
    if (top + VISIBLE_ROWS < count) gfx_text(152, 104, "v", C_GRAY, 1);
}

/* "23.4" style text from a value x10 */
static void fmtTenths(int32_t v, char *buf)
{
    if (v < 0) { *buf++ = '-'; v = -v; }
    char *p = utoa_((uint32_t)v / 10, buf);
    *p++ = '.';
    *p++ = (char)('0' + v % 10);
    *p = 0;
}

/* draws "23.4 C" with a small degree ring, returns end x */
static int drawTempC(int x, int y, int32_t t10, uint16_t c, int size)
{
    char b[12];
    fmtTenths(t10, b);
    gfx_text(x, y, b, c, size);
    x += gfx_textWidth(b, size) + 2 * size;
    int r = size + 1;
    gfx_fillCircle(x + r, y + r, r, c);
    gfx_fillCircle(x + r, y + r, r - size > 0 ? r - size : 0, C_BLACK);
    x += 2 * r + size;
    gfx_char(x, y, 'C', c, size);
    return x + 6 * size;
}

static bool friendThirsty(uint32_t now)
{
    return friendTankLow && linkUp(now) && now - friendTankAt < 3 * ENV_EVERY_MS;
}

static int32_t myTemp10(void) { return (int32_t)(temperature_c * 10.0 + (temperature_c >= 0 ? 0.5 : -0.5)); }

static void two(char *p, int v) { p[0] = (char)('0' + (v / 10) % 10); p[1] = (char)('0' + v % 10); }

static void drawSensorRow(int y, const char *label, int32_t raw, const char *state, uint16_t stateColor)
{
    gfx_text(6, y, label, C_GRAY, 1);
    char b[12];
    if (raw >= 0) { utoa_((uint32_t)raw, b); gfx_text(52, y, b, C_LGRAY, 1); }
    else gfx_text(52, y, "--", C_GRAY, 1);
    gfx_text(96, y, state, stateColor, 1);
}

static void drawSensors(uint32_t now)
{
    drawHeader("SENSORS", now);

    /* temperature + pressure */
    if (BMP280_IsOk()) {
        drawTempC(6, 18, myTemp10(), C_ORANGE, 2);
        char b[12];
        utoa_((uint32_t)(pressure_hpa + 0.5), b);
        strcat(b, " hPa");
        gfx_text(154 - gfx_textWidth(b, 1), 22, b, C_CYAN, 1);
    } else {
        gfx_text(6, 22, "BMP280 not found (PB6/PB9)", C_ORANGE, 1);
    }

    /* plant */
    bool soilValid = soil_adc_raw >= 0, waterValid = water_adc_raw >= 0;
    drawSensorRow(40, "Soil", soil_adc_raw,
                  !soilValid ? "--" : (Plant_SoilDry() ? "DRY" : "WET"),
                  !soilValid ? C_GRAY : (Plant_SoilDry() ? C_ORANGE : C_GREEN));
    drawSensorRow(52, "Water", water_adc_raw,
                  !waterValid ? "--" : (Plant_WaterOk() ? "OK" : "LOW"),
                  !waterValid ? C_GRAY : (Plant_WaterOk() ? C_GREEN : C_RED));
    gfx_text(6, 64, "Pump", C_GRAY, 1);
    if (Plant_PumpRunning()) gfx_text(52, 64, "ON", C_CYAN, 1);
    else {
        char b[20] = "off";
        if (wateredTimeValid) {
            strcpy(b, "last ");
            two(b + 5, wateredH); b[7] = ':'; two(b + 8, wateredM); b[10] = 0;
        }
        gfx_text(52, 64, b, C_LGRAY, 1);
    }

    /* date and time */
    if (RTC_IsOk()) {
        char d[24];
        two(d, rtc_day); d[2] = '.'; two(d + 3, rtc_month); d[5] = '.';
        utoa_(rtc_year, d + 6);
        strcat(d, "  ");
        char *p = d + strlen(d);
        two(p, rtc_hours); p[2] = ':'; two(p + 3, rtc_minutes); p[5] = ':'; two(p + 6, rtc_seconds); p[8] = 0;
        gfx_textCenter(d, 80, C_WHITE, 1);
    } else {
        gfx_textCenter("RTC not found (0x68)", 80, C_GRAY, 1);
    }

    /* friend */
    if (friendEnv && linkUp(now) && now - friendEnvAt < 3 * ENV_EVERY_MS) {
        gfx_text(6, 100, "Friend:", C_PINK, 1);
        int x = drawTempC(52, 100, friendT10, C_PINK, 1);
        if (friendThirsty(now)) gfx_text(x + 6, 100, "water LOW", C_RED, 1);
    } else if (friendThirsty(now)) {
        gfx_textCenter("Friend: water LOW", 100, C_RED, 1);
    } else {
        gfx_textCenter("Friend: --", 100, C_GRAY, 1);
    }
#if BUTTON_COUNT == 3
    drawHint("OK:Back");
#else
    drawHint("B:Back");
#endif
}

static void drawClockSet(uint32_t now)
{
    drawHeader("SET TIME", now);
    char b[4];
    /* HH:MM, size 3 */
    const int tx = (GFX_W - (5 * 18 - 3)) / 2, ty = 26;
    two(b, clkVal[0]); b[2] = 0;
    gfx_text(tx, ty, b, clkField == 0 ? C_ORANGE : C_WHITE, 3);
    gfx_char(tx + 36, ty, ':', C_WHITE, 3);
    two(b, clkVal[1]); b[2] = 0;
    gfx_text(tx + 54, ty, b, clkField == 1 ? C_ORANGE : C_WHITE, 3);
    /* DD.MM.YYYY, size 2 */
    const int dx = (GFX_W - (10 * 12 - 2)) / 2, dy = 64;
    two(b, clkVal[2]); b[2] = 0;
    gfx_text(dx, dy, b, clkField == 2 ? C_ORANGE : C_WHITE, 2);
    gfx_char(dx + 24, dy, '.', C_WHITE, 2);
    two(b, clkVal[3]); b[2] = 0;
    gfx_text(dx + 36, dy, b, clkField == 3 ? C_ORANGE : C_WHITE, 2);
    gfx_char(dx + 60, dy, '.', C_WHITE, 2);
    char y[6];
    utoa_((uint32_t)clkVal[4], y);
    gfx_text(dx + 72, dy, y, clkField == 4 ? C_ORANGE : C_WHITE, 2);

    /* underline the field being edited */
    static const int ux[5] = { 0, 54, 0, 36, 72 };
    if (clkField < 2) gfx_fillRect(tx + ux[clkField], ty + 23, 33, 2, C_ORANGE);
    else gfx_fillRect(dx + ux[clkField], dy + 16, clkField == 4 ? 46 : 22, 2, C_ORANGE);

    gfx_textCenter(clkField < 4 ? "Seconds start at 00" : "Last field: OK saves", 92, C_GRAY, 1);
#if BUTTON_COUNT == 3
    drawHint("^v:Change OK:Next");
#else
    drawHint("A:+1  B:Next  hold:Exit");
#endif
}

static void drawHome(uint32_t now, Mood m)
{
    if (BMP280_IsOk()) drawTempC(4, 3, myTemp10(), C_LGRAY, 1);
    if (RTC_IsOk()) {
        char t[6];
        two(t, rtc_hours); t[2] = ':'; two(t + 3, rtc_minutes); t[5] = 0;
        gfx_text(144 - gfx_textWidth(t, 1), 3, t, C_LGRAY, 1);
    }
    Face_DrawEyes(52, 108, 56, 1.0f, m);
    Face_DrawMouth(80, 98, m);
    gfx_fillCircle(153, 6, 3, linkUp(now) ? C_GREEN : C_GRAY);
    if (friendThirsty(now)) {                             /* friend's tank is low */
        Face_DrawDrop(8, 119, 4, C_RED);
        gfx_text(16, 116, "Friend!", C_RED, 1);
    }
    if (Pomo_Phase() != P_IDLE) {                         /* timer is running in background */
        char t[6];
        formatMMSS(Pomo_RemainingMs(), t);
        gfx_textCenter(t, 116, phaseColor(), 1);
    }
}

static void drawMenu(uint32_t now)
{
    drawHeader("MENU", now);
    for (int r = 0; r < VISIBLE_ROWS && menuTop + r < MI_COUNT; r++) {
        int i = menuTop + r, y = 16 + r * 20;
        bool sel = (i == menuSel);
        drawRow(y, sel, C_SEL);
        gfx_text(10, y + 5, menuItems[i], sel ? C_WHITE : C_LGRAY, 1);
        if (i == MI_POMO || i == MI_SENSORS || i == MI_SETTINGS) gfx_text(138, y + 5, ">", sel ? C_WHITE : C_GRAY, 1);
    }
    drawScrollMarks(menuTop, MI_COUNT);
    drawHint(HINT_LIST);
}

static void drawSettings(uint32_t now)
{
    drawHeader("SETTINGS", now);
    for (int r = 0; r < VISIBLE_ROWS && setTop + r < SI_COUNT; r++) {
        int i = setTop + r, y = 16 + r * 20;
        bool sel = (i == setSel);
        bool ed = sel && editing;
        drawRow(y, sel, ed ? RGB565(120, 70, 0) : C_SEL);
        uint16_t tc = sel ? C_WHITE : C_LGRAY;
        char val[12] = "";
        const char *label;
        if (i < 4) {
            label = numDefs[i].label;
            char *p = val;
            if (ed) *p++ = '<';
            p = utoa_(*numDefs[i].val, p);
            if (numDefs[i].unit[0]) { *p++ = ' '; strcpy(p, numDefs[i].unit); p += strlen(p); }
            if (ed) { *p++ = '>'; *p = 0; }
        } else if (i == SI_DEMO) {
            label = "Demo mode";
            strcpy(val, cfg.demo ? "On" : "Off");
        } else if (i == SI_SOUND) {
            label = "Sound";
            strcpy(val, Buzzer_Enabled() ? "On" : "Off");
        } else if (i == SI_CLOCK) {
            label = "Set time";
            strcpy(val, ">");
        } else {
            label = "< Back";
        }
        gfx_text(10, y + 5, label, tc, 1);
        if (val[0]) gfx_text(148 - gfx_textWidth(val, 1), y + 5, val, ed ? C_ORANGE : tc, 1);
    }
    drawScrollMarks(setTop, SI_COUNT);
    drawHint(editing ? HINT_EDIT : HINT_LIST);
}

static void drawPomo(uint32_t now, Mood m)
{
    drawHeader(together ? "POMODORO  together" : "POMODORO", now);
    Face_DrawEyes(66, 94, 27, 0.42f, m);

    PomoDurations d;
    currentDurations(&d);
    uint32_t ms = (Pomo_Phase() == P_IDLE) ? d.workS * 1000u : Pomo_RemainingMs();
    char t[6];
    formatMMSS(ms, t);
    uint16_t col = phaseColor();
    gfx_textCenter(t, 41, col, 3);
    gfx_textCenter(phaseLabel(), 65, C_WHITE, 1);

    /* cycle dots: finished focus sessions */
    int n = cfg.longEvery, done = Pomo_Cycles();
    int x0 = 80 - (n - 1) * 5;
    for (int i = 0; i < n; i++) {
        gfx_fillCircle(x0 + i * 10, 79, 2, i < done ? C_PINK : C_DGRAY);
    }

    /* progress bar */
    const int bx = 20, by = 86, bw = 120, bh = 8;
    gfx_fillRoundRect(bx, by, bw, bh, 3, C_GRAY);
    gfx_fillRoundRect(bx + 1, by + 1, bw - 2, bh - 2, 2, C_BLACK);
    if (Pomo_Phase() != P_IDLE && Pomo_TotalMs()) {
        int filled = (int)((uint64_t)(Pomo_TotalMs() - Pomo_RemainingMs()) * bw / Pomo_TotalMs());
        if (filled > 6) gfx_fillRoundRect(bx, by, filled, bh, 3, col);
    }

    /* friend's state */
    if (friendThirsty(now)) {
        gfx_textCenter("Friend: water low!", 101, C_RED, 1);
    } else if (linkUp(now)) {
        const char *fs = "Friend: idle";
        if (friendState == 'W') fs = "Friend: focusing";
        if (friendState == 'B') fs = "Friend: on break";
        if (friendState == 'P') fs = "Friend: paused";
        gfx_textCenter(fs, 101, C_CYAN, 1);
    } else {
        gfx_textCenter("Friend: not connected", 101, C_GRAY, 1);
    }
    if (cfg.demo) gfx_text(2, 101, "D", C_CYAN, 1);

    /* key hints for the current state */
#if BUTTON_COUNT == 3
    if (Pomo_Phase() == P_IDLE)  drawHint("OK:Start ^:Heart hold:Back");
    else if (Pomo_Paused())      drawHint("OK:Resume  v:Reset");
    else if (Pomo_Phase() == P_WORK) drawHint("OK:Pause  hold OK:Back");
    else                         drawHint("OK:Pause  v:Skip break");
#else
    if (Pomo_Phase() == P_IDLE)  drawHint("B:Start   hold:Back");
    else if (Pomo_Paused())      drawHint("B:Resume   A:Reset");
    else if (Pomo_Phase() == P_WORK) drawHint("B:Pause   hold:Back");
    else                         drawHint("B:Pause  A:Skip break");
#endif
}

static void render(uint32_t now)
{
    Mood m = currentMood(now);
    Face_Update(now, m);

    gfx_fill(C_BLACK);
    switch (ui) {
    case UI_HOME:     drawHome(now, m); break;
    case UI_MENU:     drawMenu(now); break;
    case UI_SETTINGS: drawSettings(now); break;
    case UI_POMO:     drawPomo(now, m); break;
    case UI_SENSORS:  drawSensors(now); break;
    case UI_CLOCKSET: drawClockSet(now); break;
    }

    if (now < bannerUntil) {
        gfx_fillRoundRect(6, 1, 148, 13, 4, C_BANNER);
        gfx_textCenter(bannerText, 4, C_WHITE, 1);
    }
    ST7735_PushFramebuffer(gfx_fb);
}

/* ---------------- Public functions ---------------- */
void App_Init(void)
{
    ST7735_Init();
    gfx_fill(C_BLACK);
    ST7735_PushFramebuffer(gfx_fb);

    uint32_t now = HAL_GetTick();
    Face_Seed(SysTick->VAL ^ (now * 2654435761u));
    Face_Init(now);
#if USE_HW_TIMER
    HAL_TIM_Base_Start_IT(&APP_TIM);
#endif
    Pomo_Init(timerMs());
    Link_Init();
    lastKeyAt = now;
    if (BMP280_Init()) BMP280_Read();
    RTC_Init();
    lastRtcTry = timerMs();
    Plant_Init(timerMs());
    lastSensorTry = timerMs();

    Link_Send("HELLO");
#if BUTTON_COUNT == 3
    showBanner("OK: Menu   v: Pomodoro");
#else
    showBanner("B: Menu   A: Pomodoro");
#endif
}

void App_Loop(void)
{
    uint32_t now = HAL_GetTick();     /* SysTick: buttons, animation, messages */
    uint32_t tnow = timerMs();        /* HW timer: pomodoro, sensors, clock, plant */

    /* 1) Buttons */
    Key k = Buttons_Poll(now);
    if (k != KEY_NONE) {
        lastKeyAt = now;
        Face_Seed(SysTick->VAL);
        onKey(k);
    }

    /* 2) Leave menu after inactivity */
    if ((ui == UI_MENU || ui == UI_SETTINGS || ui == UI_CLOCKSET) && now - lastKeyAt > MENU_TIMEOUT_MS) {
        ui = (Pomo_Phase() != P_IDLE) ? UI_POMO : UI_HOME;
        editing = false;
    }

    /* 3) Incoming messages */
    char line[40];
    while (Link_Poll(line, sizeof line)) handleMsg(line, now);

    /* 4) Pomodoro */
    PomoEvent e = Pomo_Tick(tnow);
    if (e == PE_WORK_DONE) {
        Buzzer_Beep(POMO_BEEP_MS);
        Link_Send("POMO_DONE");
        setTempMood(M_HAPPY, 4000);
        showBanner(Pomo_Phase() == P_LONG_BREAK ? "Great! Long break" : "Well done! Break time");
    } else if (e == PE_BREAK_DONE) {
        Buzzer_Beep(POMO_BEEP_MS);
        setTempMood(M_SURPRISED, 2000);
        showBanner("Break over! OK: go on");
    }

    /* 5) Report my state: on change, otherwise every 3 s (acts as ping) */
    char st = myState();
    if (st != lastSentState || now - lastStatus >= STATUS_EVERY_MS) {
        char msg[5] = { 'S', 'T', ':', st, 0 };
        Link_Send(msg);
        lastSentState = st;
        lastStatus = now;
    }

    /* 6) Sensors: read once per second, retry if missing, share with friend */
    if (BMP280_IsOk()) {
        if (tnow - lastSensor >= SENSOR_EVERY_MS) { lastSensor = tnow; BMP280_Read(); }
        if (tnow - lastEnv >= ENV_EVERY_MS) {
            lastEnv = tnow;
            char msg[24] = "ENV:";
            int32_t t = myTemp10();
            char *p = msg + 4;
            if (t < 0) { *p++ = '-'; t = -t; }
            p = utoa_((uint32_t)t, p); *p++ = ',';
            utoa_((uint32_t)(pressure_hpa * 10.0 + 0.5), p);
            Link_Send(msg);
        }
    } else if (tnow - lastSensorTry >= SENSOR_RETRY_MS) {
        lastSensorTry = tnow;
        BMP280_Init();
    }

    /* 7) Clock: read twice per second, retry if missing */
    if (RTC_IsOk()) {
        if (tnow - lastRtc >= RTC_EVERY_MS) { lastRtc = tnow; RTC_Read(); }
    } else if (tnow - lastRtcTry >= SENSOR_RETRY_MS) {
        lastRtcTry = tnow;
        RTC_Init();
    }

    /* 8) Plant care: soil check, pump, buzzer */
    PlantEvent pe = Plant_Update(tnow);
    if (pe == PLANT_EV_WATERED) {
        setTempMood(M_HAPPY, 3000);
        showBanner("Watering... thanks!");
        Link_Send("PLANT:W");
        if (RTC_IsOk()) { wateredTimeValid = true; wateredH = rtc_hours; wateredM = rtc_minutes; }
    } else if (pe == PLANT_EV_NO_WATER) {
        setTempMood(M_THIRSTY, 3000);
        showBanner("Tank empty! Add water");
    } else if (pe == PLANT_EV_SOIL_OK) {
        showBanner("Soil is wet, no water");
    } else if (pe == PLANT_EV_SENSOR_ERROR) {
        showBanner("Soil sensor error");
    }

    /* 9) Water tank state: low after 2 s below the limit, ok again after 2 s above it */
    if (water_adc_raw >= 0) {
        bool lowNow = !Plant_WaterOk();
        if (lowNow == tankLow) tankChangeSince = now;
        else if (now - tankChangeSince >= 2000) {
            tankLow = lowNow;
            tankChangeSince = now;
            Link_Send(tankLow ? "TANK:L" : "TANK:O");
            lastTankSent = now;
            if (tankLow) { showBanner("Water tank is low!"); Buzzer_Beep(300); }
            else         { setTempMood(M_HAPPY, 2000); showBanner("Tank refilled, thanks!"); }
        }
        if (now - lastTankSent >= ENV_EVERY_MS) {        /* repeat so a newly connected friend knows */
            lastTankSent = now;
            Link_Send(tankLow ? "TANK:L" : "TANK:O");
        }
    }

    /* 10) Display */
    if (now - lastFrame >= FRAME_MS) {
        lastFrame = now;
        render(now);
    }
}
