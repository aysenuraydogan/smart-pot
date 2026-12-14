#ifndef DS_RTC_H
#define DS_RTC_H

/* External RTC module (DS3231 / DS1307, I2C address 0x68).
   Same register decoding as our RTC_project code.
   Shares I2C1 with the BMP280: SCL -> PB6, SDA -> PB9. */
#include <stdint.h>
#include <stdbool.h>

extern volatile uint8_t  rtc_seconds;
extern volatile uint8_t  rtc_minutes;
extern volatile uint8_t  rtc_hours;
extern volatile uint8_t  rtc_day;
extern volatile uint8_t  rtc_month;
extern volatile uint16_t rtc_year;

bool RTC_Init(void);      /* true if the module answers */
bool RTC_Read(void);      /* updates the rtc_* variables */
bool RTC_IsOk(void);
bool RTC_Set(uint8_t hours, uint8_t minutes, uint8_t seconds,
             uint8_t day, uint8_t month, uint16_t year);

#endif
