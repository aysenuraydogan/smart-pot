#ifndef BMP280_H
#define BMP280_H

/* BMP280 temperature + pressure sensor over I2C1.
   Calculation is the same as our tested bmp280_project code.
   DISC1 wiring: SCL -> PB6, SDA -> PB9, VCC -> 3V, GND -> GND
   (I2C1 is already enabled on the DISC1 default project, PB6/PB9). */
#include <stdbool.h>

extern double temperature_c;   /* last temperature in degrees C */
extern double pressure_hpa;    /* last pressure in hPa */

bool BMP280_Init(void);        /* finds the sensor (0x76 or 0x77), reads calibration, starts normal mode */
bool BMP280_Read(void);        /* updates temperature_c and pressure_hpa; false on I2C error */
bool BMP280_IsOk(void);

#endif
