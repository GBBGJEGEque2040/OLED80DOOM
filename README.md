# OLED80DOOM
▶ **[Watch Gameplay Demo on YouTube](https://youtu.be/uYosi9pUMB4)**

[Polski](README_PL.md)

**A bare-metal, retro 3D raycasting game for the STM32G474RE.** It renders a
first-person maze on a 128x64 OLED while a desktop Python controller streams
keyboard and mouse input over the NUCLEO board's ST-LINK virtual COM port.

The firmware runs as a superloop application on STM32Cube HAL, with no RTOS.
Rendering and input use fixed-size buffers and state; the application does not
allocate memory dynamically.

## Project at a glance

| Item | Implementation |
|---|---|
| MCU | STM32G474RE, Cortex-M4F, configured for 170 MHz |
| Firmware | Embedded C++14 application with STM32Cube HAL/C startup |
| Display | SSD1306-compatible 128x64 monochrome SPI OLED |
| Display transfer | SPI1 TX using DMA1 Channel 1 |
| PC input | USART2 through the ST-LINK VCP, 115200 baud, 8-N-1 |
| PC controller | Python 3, `pyserial`, `pynput` |
| Scheduler | Superloop with a 20 ms fixed simulation step |
| Project configuration | STM32CubeMX 6.18.1, STM32CubeG4 1.6.3 |
| Debug toolchain | GNU Tools for STM32 14.3.rel1 |

## Hardware connections

### NUCLEO-G474RE to 128x64 SPI OLED

| OLED signal | NUCLEO-G474RE signal | Notes |
|---|---|---|
| VCC | 3V3 | Check the exact breakout board's supply requirements |
| GND | GND | Common ground |
| CLK / SCK | PA5 / SPI1_SCK | SPI clock |
| DIN / MOSI | PA7 / SPI1_MOSI | Display data; MISO is not used |
| CS | PB4 | GPIO chip select |
| D/C | PA8 | Command/data select |
| RES / RST | PA9 | Display reset |

The firmware initializes an SSD1306-compatible controller in 128x64
horizontal-addressing mode. On the yellow/blue panel used by this project, the
top 16 pixel rows form the physical yellow region; the framebuffer itself is
monochrome and does not provide arbitrary per-pixel colors.

### NUCLEO-G474RE to PC over ST-LINK VCP

| UART direction | MCU signal | Connection |
|---|---|---|
| PC to MCU | PA3 / USART2_RX | ST-LINK VCP transmit |
| MCU to PC | PA2 / USART2_TX | ST-LINK VCP receive; not used by the controller |
| Serial format | 115200 baud, 8 data bits, no parity, 1 stop bit | No hardware flow control |

Connect the NUCLEO board to the PC using its ST-LINK USB connector. No external
USB-to-UART adapter is needed. The COM port number is assigned by Windows and
may differ from `COM4`.

The firmware uses USART2 directly on PA2/PA3. The CubeMX NUCLEO VCP/BSP COM
initialization is disabled because this board package maps COM1 to LPUART1 on
the same pins and would overwrite USART2's alternate-function configuration.

## Firmware architecture

```text
main.c
  └─ HAL, clock, GPIO, DMA, SPI1, CORDIC and USART2 initialization
      └─ app.cpp                 superloop, fixed-step update, frame scheduling
          ├─ input_uart.cpp      byte-wise UART interrupt receiver and parser
          ├─ raycaster.cpp       world, simulation, DDA renderer and HUD
          └─ oled_driver.c       SSD1306 commands and SPI DMA frame transfer

pc_controller.py                desktop keyboard/mouse-to-UART sender
```

- **Bare-metal superloop:** `App_Loop()` polls the HAL tick, services the UART
  recovery watchdog, runs the game at a 20 ms fixed step (up to five catch-up
  steps), and renders when the previous display DMA transfer has completed.
- **Deterministic memory use:** framebuffers, the per-column depth buffer, map,
  enemies, and parser state are fixed-size objects. The game and rendering
  paths do not call `new` or `malloc`.
- **Double-buffered display output:** two 1024-byte framebuffers alternate
  between CPU rendering and SPI1 DMA transmission. The SPI completion callback
  releases the display busy flag; the main loop does not wait for each frame
  with a blocking transfer.
- **Interrupt-driven UART:** USART2 receives one byte at a time through
  `HAL_UART_Receive_IT`. The parser resynchronizes on the start byte, resets on
  UART errors, clears ORE/FE/NE/PE flags, and rearms reception. A main-loop
  watchdog rearms reception if the HAL reports `RxState == READY`.
- **Error visibility:** `rxByteCount` and `rxErrorCount` are available in the
  debugger. They are intentionally not drawn on the current HUD.

### Source modules

| File | Responsibility |
|---|---|
| `Core/Src/main.c` | Startup, system clock and peripheral initialization |
| `Core/Src/app.cpp` | Application lifecycle, fixed-step loop and framebuffer handoff |
| `Core/Src/input_uart.cpp` | UART receive callbacks, framing and input state |
| `Core/Src/raycaster.cpp` | Map, movement, enemies, combat, rendering and HUD |
| `Core/Src/oled_driver.c` | OLED reset/commands and full-frame SPI DMA transfer |
| `Core/Src/stm32g4xx_hal_msp.c` | Peripheral clocks, GPIO alternate functions, DMA and NVIC setup |
| `Core/Src/stm32g4xx_it.c` | Interrupt handlers forwarding to STM32 HAL |
| `Core/Inc/*.h`, `Core/Inc/*.hpp` | Application interfaces and board/HAL configuration |
| `OLED80DOOM.ioc` | STM32CubeMX peripheral, pin and clock configuration |
| `pc_controller.py` | PC-side HID input and serial framing |

## Raycasting and rendering

- The world is a 16x16 tile map. One ray is cast for each of the 128 display
  columns using a grid-stepping **DDA** traversal, bounded to 48 map steps.
- Distances, angles, and movement use floating-point math on the
  Cortex-M4F's single-precision FPU. The generated Debug build is configured
  for the Cortex-M4 hard-float ABI.
- A 4x4 Bayer pattern approximates shading on the 1-bit framebuffer.
- A 128-entry per-column Z-buffer prevents enemy sprites from drawing through
  nearer walls.
- Enemy sprites use small procedural silhouettes and fixed-size pixel effects;
  attack wind-up, hit feedback, death animation, and end screens do not require
  additional raycasts or dynamic allocation.
- The OLED's yellow top band is used for a single-line HP/AMMO/KILL HUD. The
  remaining 48 rows display the blue-region game view on the two-tone panel.

The CORDIC peripheral is configured and initialized by CubeMX-generated
peripheral setup, but the current raycaster uses the C math library for its
trigonometric operations; CORDIC acceleration is a possible future
optimization.

## UART input protocol

The PC sends a fixed three-byte frame at approximately 60 frames per second:

| Byte | Meaning |
|---|---|
| `0` | Start marker: `0xAA` |
| `1` | Signed mouse horizontal delta (`int8`, two's-complement representation) |
| `2` | Key bitmask; bits 0 through 5 are defined |

| Bit | Action |
|---:|---|
| 0 | Move forward |
| 1 | Move backward |
| 2 | Strafe left |
| 3 | Strafe right |
| 4 | Fire |
| 5 | Restart |

The protocol has no checksum, sequence number, or explicit end marker. The
receiver uses the start marker to recover frame alignment and clears stale
movement/fire state if no complete frame arrives for more than 200 ms.

## Build and run

### Firmware

1. Install STM32CubeIDE with the STM32CubeG4 firmware package (the project
   `.ioc` was saved with version 1.6.3).
2. Import the project folder (the `.project` and `.cproject` files are included)
   or open `OLED80DOOM.ioc` in STM32CubeIDE/CubeMX.
3. Connect the OLED using the pinout above and connect the NUCLEO board through
   its ST-LINK USB connector.
4. Select the `Debug` configuration and build the `OLED80DOOM` project.
5. Start a debug session or program the board through ST-LINK.

### PC controller

Install Python dependencies:

```bash
py -m pip install pyserial pynput
```

Run the controller, replacing `COM4` with the board's port if necessary:

```bash
py pc_controller.py COM4
```

If no port is supplied, the script lists available serial ports and can offer a
detected ST-LINK virtual COM port.

| Control | Action |
|---|---|
| `W` / `S` | Move forward / backward |
| `A` / `D` | Strafe left / right |
| Mouse movement | Turn |
| Space or left mouse button | Fire |
| `R` | Restart |
| `ESC` | Pause/resume PC input capture |
| `Ctrl+C` | Stop the controller |

## Engineering challenges and resolutions

1. **UART stopped receiving after a framing/overrun error.** Clearing the error
   flags alone was insufficient if the interrupt receive was no longer armed.
   The error callback now resets the parser, clears ORE/FE/NE/PE and immediately
   rearms reception; `InputUART_Update()` provides a main-loop recovery path.
2. **USART2 and the board BSP competed for PA2/PA3.** `BSP_COM_Init(COM1)` maps
   COM1 to LPUART1 with AF12 on PA2/PA3, while the application needs USART2
   with AF7 on those same ST-LINK VCP pins. The conflicting BSP COM init was
   removed and the CubeMX VCP integration was disabled; USART2 is initialized
   directly and its IRQ is enabled.
3. **A 1-bit display constrained visual detail.** The renderer uses Bayer
   dithering, depth-tested procedural sprites, and the panel's fixed yellow
   header region rather than assuming a full-color framebuffer.
4. **Input must recover cleanly when the PC controller pauses or disconnects.**
   Input state expires after 200 ms without a complete frame, preventing
   movement and fire keys from remaining latched.

## Portfolio / CV highlights

- Developed a bare-metal C++14 raycasting game for the STM32G474RE, using a
  fixed-step superloop and deterministic static memory.
- Implemented a 128x64 rendering pipeline with grid DDA, Bayer dithering,
  per-column sprite depth testing, and double-buffered SPI DMA output.
- Built an interrupt-driven 115200-baud UART input path with binary framing,
  error recovery, and a Python keyboard/mouse controller.
- Used Cortex-M4F floating-point math for real-time 3D projection and designed
  enemy attack, damage-feedback, and death-animation states for a 1-bit display.

## Current limitations

- The input protocol is intentionally small and has no CRC or sequence number.
- The code initializes the CORDIC peripheral but does not yet use it for the
  raycaster's math.
- The 1-bit display and fixed two-tone panel regions limit color and text
  layout; the project does not use a color framebuffer.
