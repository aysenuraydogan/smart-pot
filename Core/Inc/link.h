#ifndef LINK_H
#define LINK_H

/* Communication layer between the two pots.
   USART2 (PA2 TX, PA3 RX), 115200 baud, lines end with '\n'.
   The rest of the application only uses these 3 functions. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

void Link_Init(void);
void Link_Send(const char *msg);                 /* '\n' is appended automatically */
bool Link_Poll(char *out, size_t outSize);       /* true when a full line was received */

#endif
