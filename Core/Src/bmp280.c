#include "bmp280.h"
#include "main.h"
#include "i2c.h"
#include <stdint.h>

#define BMP_REG_ID       0xD0U
#define BMP_REG_CALIB    0x88U
#define BMP_REG_CTRL     0xF4U
#define BMP_REG_DATA     0xF7U
#define BMP_CHIP_ID      0x58U

double temperature_c = 0.0;
double pressure_hpa = 0.0;

static uint16_t addr = 0x76U << 1;
static bool ok = false;

/* calibration parameters */
static uint16_t dig_T1;
static int16_t  dig_T2, dig_T3;
static uint16_t dig_P1;
static int16_t  dig_P2, dig_P3, dig_P4, dig_P5, dig_P6, dig_P7, dig_P8, dig_P9;

static bool tryAddress(uint16_t a)
{
    uint8_t id = 0;
    if (HAL_I2C_Mem_Read(&hi2c1, a, BMP_REG_ID, I2C_MEMADD_SIZE_8BIT, &id, 1U, 20U) != HAL_OK) return false;
    return id == BMP_CHIP_ID;
}

bool BMP280_Init(void)
{
    ok = false;
    if (tryAddress(0x76U << 1))      addr = 0x76U << 1;   /* SDO -> GND */
    else if (tryAddress(0x77U << 1)) addr = 0x77U << 1;   /* SDO -> VCC */
    else return false;

    uint8_t c[24] = {0};
    if (HAL_I2C_Mem_Read(&hi2c1, addr, BMP_REG_CALIB, I2C_MEMADD_SIZE_8BIT, c, 24U, 100U) != HAL_OK) return false;
    dig_T1 = (uint16_t)(c[1]  << 8 | c[0]);
    dig_T2 = (int16_t) (c[3]  << 8 | c[2]);
    dig_T3 = (int16_t) (c[5]  << 8 | c[4]);
    dig_P1 = (uint16_t)(c[7]  << 8 | c[6]);
    dig_P2 = (int16_t) (c[9]  << 8 | c[8]);
    dig_P3 = (int16_t) (c[11] << 8 | c[10]);
    dig_P4 = (int16_t) (c[13] << 8 | c[12]);
    dig_P5 = (int16_t) (c[15] << 8 | c[14]);
    dig_P6 = (int16_t) (c[17] << 8 | c[16]);
    dig_P7 = (int16_t) (c[19] << 8 | c[18]);
    dig_P8 = (int16_t) (c[21] << 8 | c[20]);
    dig_P9 = (int16_t) (c[23] << 8 | c[22]);

    uint8_t ctrl_meas = 0x27U;   /* normal mode, 1x pressure, 1x temperature */
    if (HAL_I2C_Mem_Write(&hi2c1, addr, BMP_REG_CTRL, I2C_MEMADD_SIZE_8BIT, &ctrl_meas, 1U, 100U) != HAL_OK) return false;

    ok = true;
    return true;
}

bool BMP280_Read(void)
{
    uint8_t d[6] = {0};
    if (HAL_I2C_Mem_Read(&hi2c1, addr, BMP_REG_DATA, I2C_MEMADD_SIZE_8BIT, d, 6U, 50U) != HAL_OK) {
        ok = false;
        return false;
    }
    int32_t adc_P = (d[0] << 12) | (d[1] << 4) | (d[2] >> 4);
    int32_t adc_T = (d[3] << 12) | (d[4] << 4) | (d[5] >> 4);

    /* raw -> real temperature */
    double var1  = (adc_T / 16384.0 - dig_T1 / 1024.0) * dig_T2;
    double delta = adc_T / 131072.0 - dig_T1 / 8192.0;
    double var2  = delta * delta * dig_T3;
    temperature_c = (var1 + var2) / 5120.0;

    /* raw -> real pressure (temperature compensated) */
    int32_t t_fine = (int32_t)(var1 + var2);
    double t = t_fine / 2.0 - 64000.0;
    double offset = dig_P6 * t * t / 32768.0 + 2.0 * dig_P5 * t;
    offset = offset / 4.0 + dig_P4 * 65536.0;
    double scale = (dig_P3 * t * t / 524288.0 + dig_P2 * t) / 524288.0;
    scale = (1.0 + scale / 32768.0) * dig_P1;

    if (scale != 0.0) {
        double p = (1048576.0 - adc_P - offset / 4096.0) * 6250.0 / scale;
        double correction = dig_P9 * p * p / 2147483648.0 + dig_P8 * p / 32768.0 + dig_P7;
        pressure_hpa = (p + correction / 16.0) / 100.0;
    }
    return true;
}

bool BMP280_IsOk(void) { return ok; }
