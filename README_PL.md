# OLED80DOOM
▶ **[Watch Gameplay Demo on YouTube](https://youtu.be/uYosi9pUMB4)**

[English](README.md)

**Bare-metalowa gra raycastingowa 3D na STM32G474RE.** Renderuje widok
pierwszoosobowego labiryntu na ekranie OLED 128x64, a sterowanie z klawiatury
i myszy odbiera z komputera przez wirtualny port COM ST-LINK.

Firmware działa jako pętla główna na STM32Cube HAL, bez systemu RTOS.
Renderowanie i obsługa wejścia korzystają ze statycznych, stałorozmiarowych
buforów i struktur; logika aplikacji nie alokuje dynamicznie pamięci.

## Informacje o projekcie

| Element | Implementacja |
|---|---|
| Mikrokontroler | STM32G474RE, Cortex-M4F, konfiguracja 170 MHz |
| Firmware | Aplikacja Embedded C++14 oraz startowe moduły C/STM32Cube HAL |
| Ekran | Monochromatyczny OLED 128x64 zgodny z SSD1306, SPI |
| Transfer obrazu | SPI1 TX przez DMA1 Channel 1 |
| Wejście z PC | USART2 przez ST-LINK VCP, 115200 baud, 8-N-1 |
| Kontroler PC | Python 3, `pyserial`, `pynput` |
| Harmonogram | Pętla główna z krokiem symulacji 20 ms |
| Konfiguracja projektu | STM32CubeMX 6.18.1, STM32CubeG4 1.6.3 |
| Toolchain Debug | GNU Tools for STM32 14.3.rel1 |

## Połączenia sprzętowe

### NUCLEO-G474RE do OLED SPI 128x64

| Sygnał OLED | Sygnał NUCLEO-G474RE | Uwagi |
|---|---|---|
| VCC | 3V3 | Sprawdź wymagania zasilania konkretnego modułu |
| GND | GND | Wspólna masa |
| CLK / SCK | PA5 / SPI1_SCK | Zegar SPI |
| DIN / MOSI | PA7 / SPI1_MOSI | Dane ekranu; MISO nie jest używane |
| CS | PB4 | Linia chip-select skonfigurowana jako GPIO |
| D/C | PA8 | Wybór komenda/dane |
| RES / RST | PA9 | Reset ekranu |

Firmware inicjalizuje kontroler zgodny z SSD1306 w trybie adresowania poziomego
dla rozdzielczości 128x64. W użytym dwukolorowym panelu żółto-niebieskim górne
16 wierszy pikseli stanowi fizyczny żółty obszar. Sam framebuffer jest
monochromatyczny i nie obsługuje dowolnego koloru każdego piksela.

### NUCLEO-G474RE do PC przez ST-LINK VCP

| Kierunek UART | Sygnał MCU | Połączenie |
|---|---|---|
| PC do MCU | PA3 / USART2_RX | Nadajnik ST-LINK VCP |
| MCU do PC | PA2 / USART2_TX | Odbiornik ST-LINK VCP; kontroler go nie używa |
| Format szeregowy | 115200 baud, 8 bitów danych, bez parzystości, 1 bit stopu | Bez kontroli przepływu |

Podłącz płytkę NUCLEO do komputera przez złącze USB ST-LINK. Nie jest potrzebny
zewnętrzny konwerter USB-UART. Numer portu COM jest przydzielany przez Windows
i może być inny niż `COM4`.

Firmware używa bezpośrednio USART2 na PA2/PA3. Integracja BSP COM/VCP z CubeMX
jest wyłączona, ponieważ pakiet BSP dla tej płytki mapuje COM1 na LPUART1 na
tych samych pinach i nadpisywałby konfigurację funkcji alternatywnej USART2.

## Architektura firmware

```text
main.c
  └─ inicjalizacja HAL, zegara, GPIO, DMA, SPI1, CORDIC i USART2
      └─ app.cpp                 pętla główna, krok stały, harmonogram klatek
          ├─ input_uart.cpp      odbiór bajt po bajcie i parser UART
          ├─ raycaster.cpp       świat, symulacja, renderer DDA i HUD
          └─ oled_driver.c       komendy SSD1306 i transfer klatki przez DMA

pc_controller.py                wysyłanie wejścia HID z PC przez UART
```

- **Pętla bare-metal:** `App_Loop()` odczytuje tick HAL, obsługuje watchdog
  odbioru UART, wykonuje symulację ze stałym krokiem 20 ms (maksymalnie pięć
  kroków nadrabiających) i renderuje, gdy poprzedni transfer DMA się zakończył.
- **Deterministyczne użycie pamięci:** bufory obrazu, bufor głębokości dla
  kolumn, mapa, przeciwnicy i stan parsera mają stały rozmiar. Logika gry
  i renderowania nie wywołuje `new` ani `malloc`.
- **Podwójne buforowanie obrazu:** dwa bufory po 1024 bajty są używane
  naprzemiennie: CPU renderuje do jednego, a SPI1 DMA wysyła drugi. Callback
  zakończenia SPI zwalnia flagę zajętości ekranu; pętla główna nie blokuje się
  na transferze całej klatki.
- **UART na przerwaniach:** USART2 odbiera po jednym bajcie przez
  `HAL_UART_Receive_IT`. Parser synchronizuje się na bajcie startu, resetuje po
  błędzie UART, czyści flagi ORE/FE/NE/PE i uzbraja odbiór ponownie. Watchdog
  w pętli głównej ponawia odbiór, jeśli HAL zgłasza `RxState == READY`.
- **Diagnostyka błędów:** `rxByteCount` i `rxErrorCount` są dostępne w
  debuggerze. Nie są obecnie wyświetlane na HUD.

### Moduły źródłowe

| Plik | Odpowiedzialność |
|---|---|
| `Core/Src/main.c` | Start, zegar systemowy i inicjalizacja peryferiów |
| `Core/Src/app.cpp` | Cykl życia aplikacji, stały krok i przekazywanie buforów |
| `Core/Src/input_uart.cpp` | Callbacki UART, parser ramek i stan sterowania |
| `Core/Src/raycaster.cpp` | Mapa, ruch, przeciwnicy, walka, renderowanie i HUD |
| `Core/Src/oled_driver.c` | Reset/komendy OLED i transfer całej klatki przez SPI DMA |
| `Core/Src/stm32g4xx_hal_msp.c` | Zegary peryferiów, GPIO, DMA i konfiguracja NVIC |
| `Core/Src/stm32g4xx_it.c` | Handlery przerwań przekazujące obsługę do STM32 HAL |
| `Core/Inc/*.h`, `Core/Inc/*.hpp` | Interfejsy aplikacji i konfiguracja HAL/płytki |
| `OLED80DOOM.ioc` | Konfiguracja pinów, zegarów i peryferiów w STM32CubeMX |
| `pc_controller.py` | Odczyt HID i wysyłanie ramek szeregowych z PC |

## Raycasting i renderowanie

- Świat jest mapą kafelkową 16x16. Dla każdej ze 128 kolumn ekranu wykonywany
  jest jeden promień z przejściem po siatce algorytmem **DDA**, ograniczonym do
  48 kroków mapy.
- Odległości, kąty i ruch wykorzystują obliczenia zmiennoprzecinkowe na
  jednostce Cortex-M4F FPU. Wygenerowana konfiguracja Debug używa ABI
  hard-float dla Cortex-M4.
- Wzór Bayera 4x4 przybliża cieniowanie na jednobitowym framebufferze.
- Bufor Z o 128 elementach dla kolumn zapobiega rysowaniu sprite'ów przeciwników
  przez bliższe ściany.
- Sprite'y przeciwników są generowane proceduralnie z małych sylwetek i efektów
  pikselowych. Przygotowanie ataku, trafienie, animacja śmierci i ekrany końcowe
  nie wymagają dodatkowych promieni ani dynamicznej alokacji pamięci.
- Żółty pasek OLED jest używany do jednoliniowego HUD-u HP/AMMO/KILL. Pozostałe
  48 wierszy pokazuje widok gry w niebieskim obszarze dwukolorowego panelu.

Peryferium CORDIC jest konfigurowane i inicjalizowane w konfiguracji
peryferiów wygenerowanej przez CubeMX, ale obecny raycaster używa funkcji
matematycznych biblioteki C. Wykorzystanie CORDIC pozostaje możliwą
optymalizacją.

## Protokół wejściowy UART

Komputer wysyła stałą ramkę trzybajtową z częstotliwością około 60 ramek/s:

| Bajt | Znaczenie |
|---|---|
| `0` | Bajt startu: `0xAA` |
| `1` | Podpisana zmiana pozioma myszy (`int8`, kodowanie uzupełnień do dwóch) |
| `2` | Maska klawiszy; zdefiniowane są bity 0–5 |

| Bit | Akcja |
|---:|---|
| 0 | Ruch do przodu |
| 1 | Ruch do tyłu |
| 2 | Ruch w lewo |
| 3 | Ruch w prawo |
| 4 | Strzał |
| 5 | Restart |

Protokół nie zawiera sumy kontrolnej, numeru sekwencyjnego ani osobnego bajtu
końcowego. Odbiornik używa znacznika startu do odzyskiwania synchronizacji
i zeruje nieaktualny stan ruchu/strzału, jeśli przez ponad 200 ms nie otrzyma
kompletnej ramki.

## Kompilacja i uruchomienie

### Firmware

1. Zainstaluj STM32CubeIDE z pakietem STM32CubeG4 (plik `.ioc` zapisano
   z wersją 1.6.3).
2. Zaimportuj katalog projektu (zawiera pliki `.project` i `.cproject`) albo
   otwórz `OLED80DOOM.ioc` w STM32CubeIDE/CubeMX.
3. Podłącz OLED zgodnie z tabelą i płytkę NUCLEO przez USB ST-LINK.
4. Wybierz konfigurację `Debug` i zbuduj projekt `OLED80DOOM`.
5. Uruchom debugowanie albo wgraj firmware przez ST-LINK.

### Kontroler PC

Zainstaluj zależności Pythona:

```bash
py -m pip install pyserial pynput
```

Uruchom kontroler, zmieniając `COM4`, jeśli płytka ma inny port:

```bash
py pc_controller.py COM4
```

Jeśli port nie zostanie podany, skrypt wyświetli dostępne porty i może
zaproponować wykryty port wirtualny ST-LINK.

| Sterowanie | Akcja |
|---|---|
| `W` / `S` | Ruch do przodu / tyłu |
| `A` / `D` | Ruch w lewo / prawo |
| Ruch myszą | Obrót |
| Spacja lub lewy przycisk myszy | Strzał |
| `R` | Restart |
| `ESC` | Wstrzymanie/wznowienie przechwytywania wejścia PC |
| `Ctrl+C` | Zatrzymanie kontrolera |

## Napotkane problemy i rozwiązania

1. **Odbiór UART zatrzymywał się po błędzie ramki/przepełnieniu.** Samo
   wyczyszczenie flag nie wystarczało, jeśli odbiór przerwaniowy nie był już
   uzbrojony. Callback błędu resetuje teraz parser, czyści ORE/FE/NE/PE
   i natychmiast uzbraja odbiór ponownie; `InputUART_Update()` zapewnia
   dodatkową ścieżkę odzyskiwania w pętli głównej.
2. **USART2 i BSP płytki konkurowały o PA2/PA3.** `BSP_COM_Init(COM1)` mapował
   COM1 na LPUART1 z AF12 na PA2/PA3, podczas gdy aplikacja wymaga USART2 z AF7
   na tych samych pinach ST-LINK VCP. Usunięto kolidującą inicjalizację BSP COM
   i wyłączono integrację VCP w konfiguracji CubeMX; USART2 jest inicjalizowany
   bezpośrednio, a jego IRQ jest włączone.
3. **Jednobitowy ekran ograniczał szczegółowość grafiki.** Renderer używa
   ditheringu Bayera, sprite'ów z testem głębokości i stałego żółtego obszaru
   nagłówka panelu zamiast zakładać kolorowy framebuffer.
4. **Sterowanie musi wracać do stanu neutralnego po zatrzymaniu kontrolera.**
   Stan wejścia wygasa po 200 ms bez kompletnej ramki, aby klawisze ruchu
   i strzału nie pozostały aktywne.

## Podsumowanie do CV

- Opracowanie gry raycastingowej 3D w Embedded C++14 na STM32G474RE,
  z pętlą bare-metal o stałym kroku i deterministycznym użyciem pamięci.
- Implementacja renderera 128x64: DDA, dithering Bayera, bufor głębokości
  sprite'ów oraz podwójne buforowanie klatek z transferem SPI DMA.
- Budowa nieblokującego toru wejściowego UART 115200 baud na przerwaniach,
  z protokołem binarnym, odzyskiwaniem po błędach i kontrolerem Python HID.
- Wykorzystanie obliczeń zmiennoprzecinkowych Cortex-M4F FPU oraz
  zaprojektowanie stanów ataku, obrażeń i animacji śmierci dla ekranu 1-bit.

## Aktualne ograniczenia

- Protokół wejściowy celowo jest mały i nie zawiera CRC ani numeru sekwencyjnego.
- Kod inicjalizuje CORDIC, ale raycaster nie używa go jeszcze do obliczeń.
- Jednobitowy ekran i stałe dwukolorowe obszary panelu ograniczają kolory
  i układ tekstu; projekt nie używa kolorowego framebufferu.
