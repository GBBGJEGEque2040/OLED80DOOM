/*
 * input_uart.hpp
 *
 *  Created on: 28 gru 2026
 *      Author: grzeg
 */

#ifndef INC_INPUT_UART_HPP_
#define INC_INPUT_UART_HPP_

#include "main.h"

#include <stdint.h>

enum
{
    INPUT_KEY_FORWARD = 1U << 0,
    INPUT_KEY_BACKWARD = 1U << 1,
    INPUT_KEY_STRAFE_LEFT = 1U << 2,
    INPUT_KEY_STRAFE_RIGHT = 1U << 3,
    INPUT_KEY_FIRE = 1U << 4,
    INPUT_KEY_RESTART = 1U << 5
};

extern volatile uint32_t rxByteCount;
extern volatile uint32_t rxErrorCount;

void InputUART_Init(void);
void InputUART_Update(void);
void InputUART_GetState(int8_t *turn, uint8_t *keys, uint32_t now);
bool InputUART_HasError(void);

#ifdef __cplusplus
extern "C" {
#endif
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart);
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart);
#ifdef __cplusplus
}
#endif

#endif /* INC_INPUT_UART_HPP_ */
