#include "st7735.h"
#include "main.h"
#include "spi.h"
#include "board.h"

#define CS_LOW()   HAL_GPIO_WritePin(TFT_CS_GPIO_Port,  TFT_CS_Pin,  GPIO_PIN_RESET)
#define CS_HIGH()  HAL_GPIO_WritePin(TFT_CS_GPIO_Port,  TFT_CS_Pin,  GPIO_PIN_SET)
#define DC_CMD()   HAL_GPIO_WritePin(TFT_DC_GPIO_Port,  TFT_DC_Pin,  GPIO_PIN_RESET)
#define DC_DATA()  HAL_GPIO_WritePin(TFT_DC_GPIO_Port,  TFT_DC_Pin,  GPIO_PIN_SET)
#define RST_LOW()  HAL_GPIO_WritePin(TFT_RST_GPIO_Port, TFT_RST_Pin, GPIO_PIN_RESET)
#define RST_HIGH() HAL_GPIO_WritePin(TFT_RST_GPIO_Port, TFT_RST_Pin, GPIO_PIN_SET)

static void cmd(uint8_t c, const uint8_t *data, uint16_t n)
{
    CS_LOW();
    DC_CMD();
    HAL_SPI_Transmit(&TFT_SPI, &c, 1, HAL_MAX_DELAY);
    if (n) {
        DC_DATA();
        HAL_SPI_Transmit(&TFT_SPI, (uint8_t *)data, n, HAL_MAX_DELAY);
    }
    CS_HIGH();
}

void ST7735_Init(void)
{
    CS_HIGH();
    RST_HIGH(); HAL_Delay(5);
    RST_LOW();  HAL_Delay(10);
    RST_HIGH(); HAL_Delay(120);

    cmd(0x01, 0, 0); HAL_Delay(150);   /* Software reset */
    cmd(0x11, 0, 0); HAL_Delay(255);   /* Sleep out */

    static const uint8_t frm[]   = {0x01, 0x2C, 0x2D};
    static const uint8_t frm3[]  = {0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D};
    static const uint8_t inv[]   = {0x07};
    static const uint8_t pw1[]   = {0xA2, 0x02, 0x84};
    static const uint8_t pw2[]   = {0xC5};
    static const uint8_t pw3[]   = {0x0A, 0x00};
    static const uint8_t pw4[]   = {0x8A, 0x2A};
    static const uint8_t pw5[]   = {0x8A, 0xEE};
    static const uint8_t vm[]    = {0x0E};
    static const uint8_t madctl[]= {ST7735_MADCTL};
    static const uint8_t colmod[]= {0x05};             /* 16-bit color */
    static const uint8_t gp[] = {0x02,0x1C,0x07,0x12,0x37,0x32,0x29,0x2D,
                                 0x29,0x25,0x2B,0x39,0x00,0x01,0x03,0x10};
    static const uint8_t gn[] = {0x03,0x1D,0x07,0x06,0x2E,0x2C,0x29,0x2D,
                                 0x2E,0x2E,0x37,0x3F,0x00,0x00,0x02,0x10};

    cmd(0xB1, frm, 3);
    cmd(0xB2, frm, 3);
    cmd(0xB3, frm3, 6);
    cmd(0xB4, inv, 1);
    cmd(0xC0, pw1, 3);
    cmd(0xC1, pw2, 1);
    cmd(0xC2, pw3, 2);
    cmd(0xC3, pw4, 2);
    cmd(0xC4, pw5, 2);
    cmd(0xC5, vm, 1);
    cmd(0x20, 0, 0);                   /* Inversion off */
    cmd(0x36, madctl, 1);
    cmd(0x3A, colmod, 1);
    cmd(0xE0, gp, 16);
    cmd(0xE1, gn, 16);
    cmd(0x13, 0, 0); HAL_Delay(10);    /* Normal display */
    cmd(0x29, 0, 0); HAL_Delay(100);   /* Display on */
}

void ST7735_PushFramebuffer(const uint16_t *fb)
{
    uint8_t ca[4] = {0, ST7735_XOFF, 0, ST7735_XOFF + ST7735_WIDTH - 1};
    uint8_t ra[4] = {0, ST7735_YOFF, 0, ST7735_YOFF + ST7735_HEIGHT - 1};
    cmd(0x2A, ca, 4);
    cmd(0x2B, ra, 4);

    uint8_t ramwr = 0x2C;
    CS_LOW();
    DC_CMD();
    HAL_SPI_Transmit(&TFT_SPI, &ramwr, 1, HAL_MAX_DELAY);
    DC_DATA();
    HAL_SPI_Transmit(&TFT_SPI, (uint8_t *)fb, ST7735_WIDTH * ST7735_HEIGHT * 2, HAL_MAX_DELAY);
    CS_HIGH();
}
