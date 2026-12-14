#include "link.h"
#include "main.h"
#include "usart.h"
#include "board.h"
#include <string.h>

#define RXQ_SIZE 128
static volatile uint8_t rxq[RXQ_SIZE];
static volatile uint16_t rxHead = 0, rxTail = 0;
static uint8_t rxByte;
static char lineBuf[40];
static uint8_t lineLen = 0;

void Link_Init(void)
{
    HAL_UART_Receive_IT(&LINK_UART, &rxByte, 1);
}

void Link_Send(const char *m)
{
    HAL_UART_Transmit(&LINK_UART, (uint8_t *)m, (uint16_t)strlen(m), 20);
    uint8_t nl = '\n';
    HAL_UART_Transmit(&LINK_UART, &nl, 1, 20);
}

bool Link_Poll(char *out, size_t outSize)
{
    while (rxTail != rxHead) {
        char c = (char)rxq[rxTail];
        rxTail = (uint16_t)((rxTail + 1) % RXQ_SIZE);
        if (c == '\r') continue;
        if (c == '\n') {
            lineBuf[lineLen] = 0;
            bool got = lineLen > 0;
            lineLen = 0;
            if (got) {
                strncpy(out, lineBuf, outSize - 1);
                out[outSize - 1] = 0;
                return true;
            }
        } else if (lineLen < sizeof(lineBuf) - 1) {
            lineBuf[lineLen++] = c;
        }
    }
    return false;
}

/* Interrupt: each received byte goes into the queue */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == LINK_USART) {
        uint16_t next = (uint16_t)((rxHead + 1) % RXQ_SIZE);
        if (next != rxTail) { rxq[rxHead] = rxByte; rxHead = next; }
        HAL_UART_Receive_IT(&LINK_UART, &rxByte, 1);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == LINK_USART) HAL_UART_Receive_IT(&LINK_UART, &rxByte, 1);
}
