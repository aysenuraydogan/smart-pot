/* Button input: debounce + short/long press + auto-repeat while held.
   Only readPin() touches the hardware. */
#include "buttons.h"
#include "main.h"
#include <stdbool.h>

#define DEBOUNCE_MS   25u
#define LONG_MS       700u
#define REPEAT_MS     150u

typedef enum { EV_NONE, EV_SHORT, EV_LONG, EV_REPEAT } BtnEv;

typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;
    bool repeat;          /* auto-repeat while held (up/down) */
    bool stable;          /* true = released (pull-up) */
    bool lastRead;
    uint32_t lastChange;
    uint32_t pressStart;
    uint32_t lastRepeat;
    bool longFired;
} Btn;

#if BUTTON_COUNT == 3
static Btn btns[3] = {
    { BTN_MODE_GPIO_Port,  BTN_MODE_Pin,  true,  true, true, 0, 0, 0, false },  /* UP     */
    { BTN_START_GPIO_Port, BTN_START_Pin, false, true, true, 0, 0, 0, false },  /* OK     */
    { BTN_REACT_GPIO_Port, BTN_REACT_Pin, true,  true, true, 0, 0, 0, false },  /* DOWN   */
};
#else
static Btn btns[2] = {
    { BTN_MODE_GPIO_Port,  BTN_MODE_Pin,  false, true, true, 0, 0, 0, false },  /* NEXT    */
    { BTN_START_GPIO_Port, BTN_START_Pin, false, true, true, 0, 0, 0, false },  /* OK      */
};
#endif

static bool readPin(const Btn *b)
{
    return HAL_GPIO_ReadPin(b->port, b->pin) == GPIO_PIN_SET;
}

static BtnEv update(Btn *b, uint32_t now)
{
    bool r = readPin(b);
    if (r != b->lastRead) { b->lastRead = r; b->lastChange = now; }

    if (now - b->lastChange > DEBOUNCE_MS && r != b->stable) {
        b->stable = r;
        if (!r) { b->pressStart = now; b->longFired = false; }
        else if (!b->longFired) return EV_SHORT;          /* short press on release */
    }
    if (!b->stable) {
        if (!b->longFired && now - b->pressStart > LONG_MS) {
            b->longFired = true;
            b->lastRepeat = now;
            return EV_LONG;
        }
        if (b->longFired && b->repeat && now - b->lastRepeat > REPEAT_MS) {
            b->lastRepeat = now;
            return EV_REPEAT;
        }
    }
    return EV_NONE;
}

Key Buttons_Poll(uint32_t now)
{
    for (int i = 0; i < BUTTON_COUNT; i++) {
        BtnEv e = update(&btns[i], now);
        if (e == EV_NONE) continue;
#if BUTTON_COUNT == 3
        if (i == 0) return KEY_UP;                        /* short, long, repeat: all UP */
        if (i == 2) return KEY_DOWN;
        return (e == EV_SHORT) ? KEY_OK : KEY_BACK;
#else
        if (e == EV_LONG) return KEY_BACK;
        return (i == 0) ? KEY_DOWN : KEY_OK;
#endif
    }
    return KEY_NONE;
}
