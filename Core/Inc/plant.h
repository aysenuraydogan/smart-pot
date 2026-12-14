#ifndef PLANT_H
#define PLANT_H

/* Plant care: soil moisture + water level sensors, pump and buzzer.
   Same logic as our BuddyPot_STM32 code (moved from STM32G431 to DISC1):
     - every SOIL_CHECK_INTERVAL_MS, or when the user asks:
       soil dry?  -> water ok?  -> run the pump for PUMP_RUN_MS
                              -> water low? -> buzzer for BUZZER_BEEP_MS
     - the pump stops at once if the water level drops too low.

   DISC1 wiring:
     Soil moisture sensor AOUT -> PB0 (ADC1_IN8)
     Water level sensor  S     -> PB1 (ADC1_IN9)
     Pump driver input         -> PE13 (label PUMP_EN)   never drive the pump directly from a pin
     Active buzzer (+)         -> PE14 (label BUZZER)   */
#include <stdint.h>
#include <stdbool.h>

#define SOIL_DRY_ADC_THRESHOLD  1300                    /* soil ADC above this = dry */
#define WATER_MIN_ADC           300                     /* water ADC below this = tank empty */
#define SOIL_CHECK_INTERVAL_MS  (60U * 60U * 1000U)     /* automatic check every hour */
#define PUMP_RUN_MS             1000U                   /* pump time per watering */
#define BUZZER_BEEP_MS          3000U                   /* low water alarm length */

typedef enum {
    PLANT_EV_NONE,
    PLANT_EV_WATERED,        /* soil was dry, pump ran */
    PLANT_EV_NO_WATER,       /* soil was dry but the tank is empty (buzzer) */
    PLANT_EV_SOIL_OK,        /* check done, soil is wet enough */
    PLANT_EV_SENSOR_ERROR    /* ADC read failed */
} PlantEvent;

extern volatile int32_t soil_adc_raw;    /* last soil reading (0..4095), -1 = none */
extern volatile int32_t water_adc_raw;   /* last water reading (0..4095), -1 = none */

void       Plant_Init(uint32_t now);
PlantEvent Plant_Update(uint32_t now);   /* call every loop */
void       Plant_RequestCheck(void);     /* same as the old test button */

bool Plant_SoilDry(void);
bool Plant_WaterOk(void);
bool Plant_PumpRunning(void);
bool Plant_LastWateredAt(uint32_t *tick);

/* Buzzer, also used for pomodoro beeps */
void Buzzer_Beep(uint32_t ms);
void Buzzer_SetEnabled(bool on);
bool Buzzer_Enabled(void);

#endif
