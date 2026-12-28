/*
 * raycaster.hpp
 *
 *  Created on: 28 gru 2026
 *      Author: grzeg
 */

#ifndef INC_RAYCASTER_HPP_
#define INC_RAYCASTER_HPP_

#include <stdint.h>

void Raycaster_Init(void);
void Raycaster_Update(float deltaSeconds, int8_t turn, uint8_t keys);
void Raycaster_Render(uint8_t *framebuffer);

#endif /* INC_RAYCASTER_HPP_ */
