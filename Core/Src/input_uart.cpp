/*
 * input_uart.cpp
 *
 *  Created on: 28 gru 2026
 *      Author: grzeg
 */


#include "input_uart.hpp"

#include "main.h"

extern UART_HandleTypeDef huart2;

volatile uint32_t rxByteCount = 0U;
volatile uint32_t rxErrorCount = 0U;

namespace
{
uint8_t receivedByte = 0U;
uint8_t receiveState = 0U;
int8_t pendingTurn = 0;
uint8_t pendingKeys = 0U;
uint32_t lastFrameTick = 0U;
volatile uint8_t receiveError = 0U;
}

void InputUART_Init(void)
{
    receiveState = 0U;
    pendingTurn = 0;
    pendingKeys = 0U;
    lastFrameTick = HAL_GetTick();
    rxByteCount = 0U;
    rxErrorCount = 0U;
    receiveError = 0U;
    if (HAL_UART_Receive_IT(&huart2, &receivedByte, 1U) != HAL_OK)
    {
        receiveError = 1U;
    }
}

void InputUART_Update(void)
{
    if (huart2.RxState == HAL_UART_STATE_READY)
    {
        __HAL_UART_CLEAR_OREFLAG(&huart2);
        __HAL_UART_CLEAR_FEFLAG(&huart2);
        __HAL_UART_CLEAR_NEFLAG(&huart2);
        __HAL_UART_CLEAR_PEFLAG(&huart2);
        if (HAL_UART_Receive_IT(&huart2, &receivedByte, 1U) != HAL_OK)
        {
            receiveError = 1U;
        }
    }
}

void InputUART_GetState(int8_t *turn, uint8_t *keys, uint32_t now)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if ((now - lastFrameTick) > 200U)
    {
        pendingTurn = 0;
        pendingKeys = 0U;
    }
    if (turn != 0)
    {
        *turn = pendingTurn;
    }
    if (keys != 0)
    {
        *keys = pendingKeys;
    }
    if (primask == 0U)
    {
        __enable_irq();
    }
}

bool InputUART_HasError(void)
{
    return receiveError != 0U;
}

extern "C" void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart != &huart2)
    {
        return;
    }

    ++rxByteCount;
    const uint8_t byte = receivedByte;
    if (receiveState == 0U)
    {
        if (byte == 0xAAU)
        {
            receiveState = 1U;
        }
    }
    else if (receiveState == 1U)
    {
        pendingTurn = static_cast<int8_t>(byte);
        receiveState = 2U;
    }
    else
    {
        if (byte == 0xAAU)
        {
            receiveState = 1U;
        }
        else
        {
            pendingKeys = static_cast<uint8_t>(byte & 0x3FU);
            lastFrameTick = HAL_GetTick();
            receiveState = 0U;
        }
    }

    if (HAL_UART_Receive_IT(&huart2, &receivedByte, 1U) != HAL_OK)
    {
        receiveError = 1U;
    }
}

extern "C" void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart2)
    {
        ++rxErrorCount;
        __HAL_UART_CLEAR_OREFLAG(&huart2);
        __HAL_UART_CLEAR_FEFLAG(&huart2);
        __HAL_UART_CLEAR_NEFLAG(&huart2);
        __HAL_UART_CLEAR_PEFLAG(&huart2);
        receiveState = 0U;
        pendingTurn = 0;
        pendingKeys = 0U;
        lastFrameTick = HAL_GetTick();
        if (HAL_UART_Receive_IT(&huart2, &receivedByte, 1U) != HAL_OK)
        {
            receiveError = 1U;
        }
    }
}
