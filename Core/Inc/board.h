#ifndef BOARD_H
#define BOARD_H
/* Board selection: the same code runs on both pots.
   CubeIDE defines the MCU macro (STM32F411xE or STM32F407xx) automatically,
   so nothing has to be changed by hand.

   Pins are taken from the CubeMX labels in main.h (TFT_CS, TFT_DC, TFT_RST,
   BTN_MODE, BTN_START, BTN_REACT, PUMP_EN, BUZZER), so only the peripheral
   handles and ADC channels differ between the boards. */

#include "main.h"

#if defined(STM32F411xE)
/* ---------- NUCLEO-F411RE ----------
   USART2 (PA2/PA3) is wired to the ST-LINK USB port on the Nucleo,
   so the ESP32 uses USART1 instead. The F411 has no TIM6, so TIM3 is used. */
  #define BOARD_NAME        "NUCLEO-F411RE"
  #define TFT_SPI           hspi2        /* SPI2: PB13 SCK, PB15 MOSI */
  #define LINK_UART         huart1       /* USART1: PA9 TX, PA10 RX -> ESP32 */
  #define LINK_USART        USART1
  #define APP_TIM           htim3        /* 100 ms tick */
  #define APP_TIM_INSTANCE  TIM3
  #define SOIL_ADC_CHANNEL  ADC_CHANNEL_0   /* PA0 = A0 */
  #define WATER_ADC_CHANNEL ADC_CHANNEL_1   /* PA1 = A1 */
  #define PUMP_LED_PORT     LD2_GPIO_Port   /* green LED LD2 (PA5) while pumping */
  #define PUMP_LED_PIN      LD2_Pin
#else
/* ---------- STM32F407G-DISC1 ---------- */
  #define BOARD_NAME        "F407G-DISC1"
  #define TFT_SPI           hspi2        /* SPI2: PB13 SCK, PB15 MOSI */
  #define LINK_UART         huart2       /* USART2: PA2 TX, PA3 RX -> ESP32 */
  #define LINK_USART        USART2
  #define APP_TIM           htim6        /* 100 ms tick */
  #define APP_TIM_INSTANCE  TIM6
  #define SOIL_ADC_CHANNEL  ADC_CHANNEL_8   /* PB0 */
  #define WATER_ADC_CHANNEL ADC_CHANNEL_9   /* PB1 */
  #ifdef LD4_Pin
    #define PUMP_LED_PORT   LD4_GPIO_Port   /* green LED LD4 (PD12) while pumping */
    #define PUMP_LED_PIN    LD4_Pin
  #endif
#endif

#endif
