#include "plant.h"
#include "main.h"
#include "adc.h"
#include "board.h"            /* ADC channels and pump LED per board */

#define SENSOR_READ_MS     500U              /* live readings for the screen */

volatile int32_t soil_adc_raw = -1;
volatile int32_t water_adc_raw = -1;

static bool checkRequested = false;
static uint32_t lastHourlyCheck = 0, lastRead = 0;
static bool pumpRunning = false;
static uint32_t pumpStarted = 0;
static bool watered = false;
static uint32_t lastWatered = 0;

static bool buzzerOn = false, buzzerEnabled = true;
static uint32_t buzzerUntil = 0;

static int32_t readAdc(uint32_t channel)
{
    ADC_ChannelConfTypeDef c = {0};
    c.Channel = channel;
    c.Rank = 1;
    c.SamplingTime = ADC_SAMPLETIME_84CYCLES;
    if (HAL_ADC_ConfigChannel(&hadc1, &c) != HAL_OK) return -1;
    if (HAL_ADC_Start(&hadc1) != HAL_OK) return -1;
    int32_t v = -1;
    if (HAL_ADC_PollForConversion(&hadc1, 5) == HAL_OK) v = (int32_t)HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);
    return v;
}

static void pump(bool on)
{
    pumpRunning = on;
    HAL_GPIO_WritePin(PUMP_EN_GPIO_Port, PUMP_EN_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
#ifdef PUMP_LED_PIN
    HAL_GPIO_WritePin(PUMP_LED_PORT, PUMP_LED_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);   /* green LED while pumping */
#endif
}

void Buzzer_Beep(uint32_t ms)
{
    if (!buzzerEnabled) return;
    buzzerOn = true;
    buzzerUntil = HAL_GetTick() + ms;
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_SET);
}

void Buzzer_SetEnabled(bool on)
{
    buzzerEnabled = on;
    if (!on) { buzzerOn = false; HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET); }
}
bool Buzzer_Enabled(void) { return buzzerEnabled; }

void Plant_Init(uint32_t now)
{
    pump(false);
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET);
    lastHourlyCheck = now;
    soil_adc_raw = readAdc(SOIL_ADC_CHANNEL);
    water_adc_raw = readAdc(WATER_ADC_CHANNEL);
}

void Plant_RequestCheck(void) { checkRequested = true; }

bool Plant_SoilDry(void)     { return soil_adc_raw > SOIL_DRY_ADC_THRESHOLD && soil_adc_raw <= 4095; }
bool Plant_WaterOk(void)     { return water_adc_raw >= WATER_MIN_ADC && water_adc_raw <= 4095; }
bool Plant_PumpRunning(void) { return pumpRunning; }
bool Plant_LastWateredAt(uint32_t *tick) { if (watered) *tick = lastWatered; return watered; }

PlantEvent Plant_Update(uint32_t now)
{
    PlantEvent ev = PLANT_EV_NONE;

    /* buzzer timeout */
    if (buzzerOn && (int32_t)(HAL_GetTick() - buzzerUntil) >= 0) {   /* buzzer uses SysTick */
        buzzerOn = false;
        HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET);
    }

    /* live sensor readings (faster while the pump runs) */
    if (now - lastRead >= (pumpRunning ? 50U : SENSOR_READ_MS)) {
        lastRead = now;
        water_adc_raw = readAdc(WATER_ADC_CHANNEL);
        if (!pumpRunning) soil_adc_raw = readAdc(SOIL_ADC_CHANNEL);
    }

    /* pump running: stop on time out or when the tank runs empty */
    if (pumpRunning) {
        if (!Plant_WaterOk() || now - pumpStarted >= PUMP_RUN_MS) pump(false);
        return ev;
    }

    /* hourly check or user request */
    bool due = (now - lastHourlyCheck >= SOIL_CHECK_INTERVAL_MS);
    if (due) lastHourlyCheck = now;
    if (!(due || checkRequested)) return ev;
    checkRequested = false;

    soil_adc_raw = readAdc(SOIL_ADC_CHANNEL);
    water_adc_raw = readAdc(WATER_ADC_CHANNEL);
    if (soil_adc_raw < 0 || water_adc_raw < 0) return PLANT_EV_SENSOR_ERROR;

    if (!Plant_SoilDry()) return PLANT_EV_SOIL_OK;

    if (Plant_WaterOk()) {
        pumpStarted = now;
        pump(true);
        watered = true;
        lastWatered = now;
        ev = PLANT_EV_WATERED;
    } else {
        Buzzer_Beep(BUZZER_BEEP_MS);
        ev = PLANT_EV_NO_WATER;
    }
    return ev;
}
