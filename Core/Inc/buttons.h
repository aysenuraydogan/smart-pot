#ifndef BUTTONS_H
#define BUTTONS_H

#include <stdint.h>

/* Number of buttons: 2 (default, two external buttons) or 3.
   2 buttons: PE10 = A / NEXT (long press = BACK), PE11 = B / OK (long press = BACK)
   3 buttons: PE10 = UP, PE11 = OK (long press = BACK), PE12 = DOWN
   Each button: one leg to the pin, the other leg to GND (internal pull-up).
   Pins and .ioc labels stay the same (BTN_MODE, BTN_START, BTN_REACT). */
#ifndef BUTTON_COUNT
#define BUTTON_COUNT 2
#endif

typedef enum { KEY_NONE = 0, KEY_UP, KEY_DOWN, KEY_OK, KEY_BACK } Key;

/* Called every App_Loop pass; returns at most one key event. */
Key Buttons_Poll(uint32_t now);

#endif
