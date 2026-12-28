#include "oled_driver.h"
#include "main.h"

extern SPI_HandleTypeDef hspi1;
static volatile bool dma_busy = false;

static void OLED_WriteCommand(uint8_t cmd) {
    HAL_GPIO_WritePin(OLED_DC_GPIO_Port, OLED_DC_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(OLED_CS_GPIO_Port, OLED_CS_Pin, GPIO_PIN_RESET);
    HAL_SPI_Transmit(&hspi1, &cmd, 1, 10);
    HAL_GPIO_WritePin(OLED_CS_GPIO_Port, OLED_CS_Pin, GPIO_PIN_SET);
}

void OLED_Init(void) {
    // Sprzetowy reset ekranu
    HAL_GPIO_WritePin(OLED_CS_GPIO_Port, OLED_CS_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(OLED_RES_GPIO_Port, OLED_RES_Pin, GPIO_PIN_RESET);
    HAL_Delay(10);
    HAL_GPIO_WritePin(OLED_RES_GPIO_Port, OLED_RES_Pin, GPIO_PIN_SET);
    HAL_Delay(10);

    // Sekwencja startowa SSD1306 (128x64) w trybie adresowania poziomego
    const uint8_t init_cmds[] = {
        0xAE,       // Display OFF
        0x20, 0x00, // Memory Addressing Mode: Horizontal (kluczowe dla DMA!)
        0x21, 0, 127, // Column address range 0-127
        0x22, 0, 7,   // Page address range 0-7
        0x40,       // Start line 0
        0x8D, 0x14, // Charge Pump ON
        0xA1,       // Segment re-map (odbicie poziome)
        0xC8,       // COM output scan direction (odbicie pionowe)
        0xDA, 0x12, // COM pins hardware config
        0x81, 0xCF, // Kontrast
        0xD9, 0xF1, // Pre-charge period
        0xDB, 0x40, // VCOMH deselect level
        0xA4,       // Entire display ON (resume)
        0xA6,       // Normal display (nie odwrócony)
        0xAF        // Display ON
    };

    for (uint8_t i = 0; i < sizeof(init_cmds); i++) {
        OLED_WriteCommand(init_cmds[i]);
    }
}

bool OLED_IsBusy(void) {
    return dma_busy;
}

void OLED_SendFrame_DMA(const uint8_t* buffer) {
    if (dma_busy) return;
    dma_busy = true;

    HAL_GPIO_WritePin(OLED_DC_GPIO_Port, OLED_DC_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(OLED_CS_GPIO_Port, OLED_CS_Pin, GPIO_PIN_RESET);
    HAL_SPI_Transmit_DMA(&hspi1, (uint8_t*)buffer, 1024);
}

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi) {
    if (hspi->Instance == SPI1) {
        HAL_GPIO_WritePin(OLED_CS_GPIO_Port, OLED_CS_Pin, GPIO_PIN_SET);
        dma_busy = false;
    }
}
