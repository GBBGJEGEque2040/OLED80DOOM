#!/usr/bin/env python3
"""Send keyboard and mouse input frames to the STM32 raycaster over USART2."""

import sys
import threading
import time

try:
    import serial
    from serial.tools import list_ports
    from pynput import keyboard, mouse
except ImportError as exc:
    print("Missing dependency. Install with: py -m pip install pyserial pynput")
    raise SystemExit(1) from exc


BAUD_RATE = 115200
SEND_RATE = 60.0
KEY_FORWARD = 1 << 0
KEY_BACKWARD = 1 << 1
KEY_LEFT = 1 << 2
KEY_RIGHT = 1 << 3
KEY_FIRE = 1 << 4
KEY_RESTART = 1 << 5


class ControllerState:
    def __init__(self):
        self.lock = threading.Lock()
        self.keys = 0
        self.mouse_dx = 0
        self.left_button = False
        self.capturing = True
        self.last_mouse_x = None

    def toggle_capture(self):
        with self.lock:
            self.capturing = not self.capturing
            self.keys = 0
            self.left_button = False
            self.mouse_dx = 0
            self.last_mouse_x = None
            state = "active" if self.capturing else "paused"
        print("Input capture {}".format(state))

    def set_key(self, key, pressed):
        key_bits = {
            "w": KEY_FORWARD,
            "s": KEY_BACKWARD,
            "a": KEY_LEFT,
            "d": KEY_RIGHT,
            "r": KEY_RESTART,
        }
        try:
            char = key.char.lower()
        except AttributeError:
            if key == keyboard.Key.space:
                bit = KEY_FIRE
            else:
                return
        else:
            bit = key_bits.get(char)
            if bit is None:
                return
        with self.lock:
            if not self.capturing:
                return
            if pressed:
                self.keys |= bit
            else:
                self.keys &= ~bit

    def on_mouse_move(self, x, y):
        del y
        with self.lock:
            if not self.capturing:
                self.last_mouse_x = None
                return
            if self.last_mouse_x is not None:
                self.mouse_dx += int(x - self.last_mouse_x)
            self.last_mouse_x = x

    def set_mouse_button(self, button, pressed):
        if button != mouse.Button.left:
            return
        with self.lock:
            self.left_button = pressed if self.capturing else False

    def frame(self):
        with self.lock:
            dx = max(-127, min(127, self.mouse_dx))
            self.mouse_dx -= dx
            keys = self.keys
            if self.left_button:
                keys |= KEY_FIRE
            return dx, keys


def choose_port():
    ports = list(list_ports.comports())
    if not ports:
        raise RuntimeError("No serial ports found. Connect the Nucleo board and try again.")

    if len(sys.argv) > 1:
        return sys.argv[1]

    likely = [
        port for port in ports
        if "stlink" in "{} {} {}".format(port.device, port.description, port.hwid).lower()
        or "st-link" in "{} {} {}".format(port.device, port.description, port.hwid).lower()
    ]
    if len(likely) == 1:
        print("Detected ST-LINK virtual COM port: {} ({})".format(
            likely[0].device, likely[0].description
        ))
        answer = input("Use this port? [Y/n] ").strip().lower()
        if answer in ("", "y", "yes"):
            return likely[0].device

    print("Available serial ports:")
    for index, port in enumerate(ports, 1):
        print("  {}. {} - {}".format(index, port.device, port.description))
    while True:
        choice = input("Select port number or enter COM name: ").strip()
        if choice.upper().startswith("COM"):
            return choice
        try:
            index = int(choice) - 1
            if 0 <= index < len(ports):
                return ports[index].device
        except ValueError:
            pass
        print("Invalid selection.")


def main():
    port_name = choose_port()
    state = ControllerState()
    try:
        connection = serial.Serial(port_name, BAUD_RATE, timeout=0, write_timeout=0.2)
    except serial.SerialException as exc:
        print("Could not open {}: {}".format(port_name, exc))
        return 1

    mouse_listener = mouse.Listener(
        on_move=state.on_mouse_move,
        on_click=lambda x, y, button, pressed: state.set_mouse_button(button, pressed),
    )
    esc_held = False

    def handle_press(key):
        nonlocal esc_held
        if key == keyboard.Key.esc:
            if not esc_held:
                state.toggle_capture()
                esc_held = True
            return
        state.set_key(key, True)

    def handle_release(key):
        nonlocal esc_held
        if key == keyboard.Key.esc:
            esc_held = False
            return
        state.set_key(key, False)

    key_listener = keyboard.Listener(on_press=handle_press, on_release=handle_release)
    key_listener.start()
    mouse_listener.start()
    print("Sending input to {} at {} baud. ESC pauses/resumes; Ctrl+C exits.".format(
        port_name, BAUD_RATE
    ))

    period = 1.0 / SEND_RATE
    deadline = time.perf_counter()
    try:
        while key_listener.is_alive() and mouse_listener.is_alive():
            dx, keys = state.frame()
            frame = bytes((0xAA, dx & 0xFF, keys & 0xFF))
            try:
                connection.write(frame)
            except serial.SerialException as exc:
                print("Serial write failed: {}".format(exc))
                return 1
            deadline += period
            delay = deadline - time.perf_counter()
            if delay > 0:
                time.sleep(delay)
            else:
                deadline = time.perf_counter()
    except KeyboardInterrupt:
        pass
    finally:
        key_listener.stop()
        mouse_listener.stop()
        connection.close()
        print("Controller stopped.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())