#include "ds_rtc.h"
#include "main.h"
#include "i2c.h"

#define RTC_ADDR  (0x68U << 1)

volatile uint8_t  rtc_seconds = 255;
volatile uint8_t  rtc_minutes = 255;
volatile uint8_t  rtc_hours   = 255;
volatile uint8_t  rtc_day     = 0;
volatile uint8_t  rtc_month   = 0;
volatile uint16_t rtc_year    = 0;

static bool ok = false;

static uint8_t toBcd(uint8_t v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

/* day of week, Monday = 1 ... Sunday = 7 */
static uint8_t weekday(uint16_t y, uint8_t m, uint8_t d)
{
    static const uint8_t t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y--;
    uint8_t w = (uint8_t)((y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7);   /* 0 = Sunday */
    return w == 0 ? 7 : w;
}

bool RTC_Init(void)
{
    ok = (HAL_I2C_IsDeviceReady(&hi2c1, RTC_ADDR, 3U, 50U) == HAL_OK);
    if (ok) RTC_Read();
    return ok;
}

bool RTC_Read(void)
{
    uint8_t raw_time[7] = {0};
    if (HAL_I2C_Mem_Read(&hi2c1, RTC_ADDR, 0x00, I2C_MEMADD_SIZE_8BIT, raw_time, 7U, 50U) != HAL_OK) {
        ok = false;
        return false;
    }
    ok = true;
    rtc_seconds = ((raw_time[0] >> 4) & 0x07) * 10 + (raw_time[0] & 0x0F);
    rtc_minutes = (raw_time[1] >> 4) * 10 + (raw_time[1] & 0x0F);
    rtc_day     = ((raw_time[4] >> 4) & 0x03) * 10 + (raw_time[4] & 0x0F);
    rtc_month   = ((raw_time[5] >> 4) & 0x01) * 10 + (raw_time[5] & 0x0F);
    rtc_year    = 2000 + (raw_time[6] >> 4) * 10 + (raw_time[6] & 0x0F);

    uint8_t hour_reg = raw_time[2];
    if ((hour_reg & 0x40) == 0) {                     /* 24 hour mode */
        rtc_hours = ((hour_reg >> 4) & 0x03) * 10 + (hour_reg & 0x0F);
    } else {                                          /* 12 hour mode */
        uint8_t hour12 = ((hour_reg >> 4) & 0x01) * 10 + (hour_reg & 0x0F);
        uint8_t is_pm = (hour_reg & 0x20) != 0;
        rtc_hours = (hour12 % 12) + (is_pm ? 12 : 0);
    }
    return true;
}

bool RTC_IsOk(void) { return ok; }

bool RTC_Set(uint8_t hours, uint8_t minutes, uint8_t seconds,
             uint8_t day, uint8_t month, uint16_t year)
{
    /* seconds, minutes, hours (24h), weekday (Mon=1), day, month, year */
    uint8_t set_time[7] = {
        toBcd(seconds), toBcd(minutes), toBcd(hours),
        weekday(year, month, day),
        toBcd(day), toBcd(month), toBcd((uint8_t)(year % 100))
    };
    if (HAL_I2C_Mem_Write(&hi2c1, RTC_ADDR, 0x00, I2C_MEMADD_SIZE_8BIT, set_time, 7U, 100U) != HAL_OK)
        return false;
    return RTC_Read();
}
