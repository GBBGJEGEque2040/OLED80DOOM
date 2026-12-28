#ifndef OLED_DRIVER_H
#define OLED_DRIVER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

void OLED_Init(void);
bool OLED_IsBusy(void);
void OLED_SendFrame_DMA(const uint8_t* buffer);

#ifdef __cplusplus
}
#endif

#endif
