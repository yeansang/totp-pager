# ESP32 TOTP Pager

[한국어 (Korean)](README.ko.md)


This project is a hardware-based **Time-based One-Time Password (TOTP) generator (pager)** utilizing an ESP32 device and an ST7789 TFT LCD display. It connects to Wi-Fi to synchronize time via NTP and generates and displays secure 2-Factor Authentication (2FA) codes for configured accounts. It is expected to work on any device equipped with an ESP32 by default, but Lilygo's T-Display is recommended.
[T-Display](https://lilygo.cc/en-us/products/t-display)

![alt text](sample_image.webp)

## Key Features

- **Wi-Fi and Time Synchronization**: Connects to a Wi-Fi network on startup and synchronizes accurate time using Google's NTP server (`time.google.com`).
- **TOTP Code Generation**: Generates and displays a 6-digit 2FA code that refreshes every 30 seconds using the HMAC-SHA1 algorithm and a Base32 secret key based on the RFC 6238 standard.
- **Multi-Account Support**: Manage multiple TOTP accounts. Easily cycle through the saved list of accounts with a short button press.
- **Deep Sleep & Power Management**: To save battery life, a long press (more than 1 second) on the physical button puts the ESP32 chip into Deep Sleep mode. Once in sleep mode, the device can only be awakened via a hardware external interrupt (Ext0).

## Hardware Requirements

- **MCU**: ESP32
- **Display**: ST7789 TFT LCD (SPI)
  - MOSI: GPIO 19
  - SCLK: GPIO 18
  - CS: GPIO 5
  - DC: GPIO 16
  - RST: GPIO 23
  - Backlight (BL): GPIO 4
- **Button Connections**:
  - Button 0 (Cycle accounts, Wake up and Deep Sleep): GPIO 0 (Active Low)
  - Button 1 (Previous account and Deep Sleep): GPIO 35 (Active Low)

## How to Build and Run

1. **Prepare Configuration File**: Copy the `main/config.example.h` file to the same directory and name it `config.h`.

   ```bash
   cp main/config.example.h main/config.h
   ```

2. **Modify Environment Settings**: Open the copied `main/config.h` file and modify the following values with your actual Wi-Fi information and TOTP accounts:
   ```c
   #define WIFI_SSID "your_wifi_ssid"
   #define WIFI_PASS "your_wifi_password"

   static const totp_account_t totp_accounts[] = {
       {"GitHub", "JBSWY3DPEHPK3PXP"},
       {"Google", "ONSWG4TFOQ======"},
       // Add as many accounts as needed (max 12 characters recommended for name)
   };
   ```
   _Note: The secret key must be encoded in Base32._

3. **Build and Flash**: Build the project in the ESP-IDF environment (v5.0 or higher recommended) and flash it to the ESP32 board.

   ```bash
   idf.py build flash monitor
   ```

## Project Structure

- `main.c`: Main program entry point and system initialization logic (Wi-Fi, NTP, SPI, LCD driver), display renderer functions, button control, and deep sleep features.
- `config.h`: (User creation required) Secret header file containing the Wi-Fi AP to connect to and the account information structure.
- `font8x16.h`: 8x16 pixel dot matrix font for screen output. Numbers are magnified 4x internally.
- `CMakeLists.txt`: CMake build configuration.

## License

Copyright 2026 YSahn

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the “Software”), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
