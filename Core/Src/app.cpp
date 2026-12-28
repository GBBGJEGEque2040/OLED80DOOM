/*
 * app.cpp
 *
 *  Created on: 28 gru 2026
 *      Author: grzeg
 */


#include "app.hpp"

#include "input_uart.hpp"
#include "main.h"
#include "oled_driver.h"
#include "raycaster.hpp"

namespace
{
const uint32_t kFixedStepMs = 20U;
const float kFixedStepSeconds = 0.020f;
uint8_t frameBuffers[2][1024];
uint8_t drawBuffer = 0U;
uint32_t previousTick = 0U;
uint32_t accumulatedMs = 0U;
}

extern "C" void App_Init(void)
{
    OLED_Init();
    Raycaster_Init();
    InputUART_Init();
    previousTick = HAL_GetTick();
    accumulatedMs = 0U;
    drawBuffer = 0U;
}

extern "C" void App_Loop(void)
{
    InputUART_Update();
    const uint32_t now = HAL_GetTick();
    const uint32_t elapsed = now - previousTick;
    previousTick = now;

    int8_t turn = 0;
    uint8_t keys = 0U;
    InputUART_GetState(&turn, &keys, now);
    accumulatedMs += elapsed;

    uint8_t updates = 0U;
    while ((accumulatedMs >= kFixedStepMs) && (updates < 5U))
    {
        Raycaster_Update(kFixedStepSeconds, updates == 0U ? turn : 0, keys);
        accumulatedMs -= kFixedStepMs;
        ++updates;
    }
    if (updates == 5U)
    {
        accumulatedMs %= kFixedStepMs;
    }

    if (!OLED_IsBusy())
    {
        Raycaster_Render(frameBuffers[drawBuffer]);
        OLED_SendFrame_DMA(frameBuffers[drawBuffer]);
        drawBuffer ^= 1U;
    }
}
