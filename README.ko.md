# ESP32 TOTP Pager

[English](README.md)


이 프로젝트는 ESP32 디바이스와 ST7789 TFT LCD 디스플레이를 활용한 하드웨어
기반의 **Time-based One-Time Password (TOTP) 생성기(페이저)**입니다. Wi-Fi에
연결하여 NTP로 시간을 동기화하고, 설정된 계정들의 안전한 2단계 인증(2FA) 코드를
생성하고 화면에 표시합니다. 기본적으로 esp32를 탑재한 모든 기기에서 동작
할것으로 예상되지만, Lilygo사의 T-Display를 추천합니다.
[T-Display](https://lilygo.cc/en-us/products/t-display)

![alt text](sample_image.webp)

## 주요 기능

- **Wi-Fi 및 시간 동기화**: 시작 시 Wi-Fi 네트워크에 연결하고 구글 NTP
  서버(`time.google.com`)를 사용하여 정확한 시간을 동기화합니다.
- **TOTP 코드 생성**: RFC 6238 표준 기반의 HMAC-SHA1 알고리즘과 Base32 비밀키를
  사용하여 30초 주기로 6자리 2FA 코드를 갱신하여 표시합니다.
- **멀티 계정 지원**: 복수의 TOTP 계정을 관리할 수 있습니다. 짧게 버튼을 눌러
  저장된 계정 목록을 손쉽게 순환할 수 있습니다.
- **딥 슬립 & 전원 관리**: 배터리 수명을 절약하기 위해 물리 버튼을 길게(1초
  이상) 누르면 ESP32 칩이 딥 슬립(Deep Sleep) 모드로 진입합니다. 휴면 상태에서는
  하드웨어 외부 인터럽트(Ext0)를 통해서만 디바이스를 다시 깨울 수 있습니다.

## 하드웨어 요구사항

- **MCU**: ESP32
- **디스플레이**: ST7789 TFT LCD (SPI)
  - MOSI: GPIO 19
  - SCLK: GPIO 18
  - CS: GPIO 5
  - DC: GPIO 16
  - RST: GPIO 23
  - Backlight (BL): GPIO 4
- **버튼 연결**:
  - 버튼 0 (계정 순환, 깨우기 및 딥 슬립): GPIO 0 (Active Low)
  - 버튼 1 (이전 계정 전환 및 딥 슬립): GPIO 35 (Active Low)

## 빌드 및 실행 방법

1. **설정 파일 준비**: `main/config.example.h` 파일을 같은 디렉터리에 `config.h`
   이름으로 복사합니다.

   ```bash
   cp main/config.example.h main/config.h
   ```

2. **환경 설정 변경**: 복사한 `main/config.h` 파일을 열어 다음 값을 실제 Wi-Fi
   정보와 TOTP 계정으로 수정합니다:
   ```c
   #define WIFI_SSID "your_wifi_ssid"
   #define WIFI_PASS "your_wifi_password"

   static const totp_account_t totp_accounts[] = {
       {"GitHub", "JBSWY3DPEHPK3PXP"},
       {"Google", "ONSWG4TFOQ======"},
       // 필요한 만큼 배열에 계정 추가 (최대 12자리의 이름 권장)
   };
   ```
   _참고: Base32로 인코딩된 비밀키를 입력해야 합니다._

3. **빌드 및 플래시**: ESP-IDF 환경(v5.0 이상 권장)에서 프로젝트를 빌드하고
   ESP32 보드에 업로드합니다.

   ```bash
   idf.py build flash monitor
   ```

## 프로젝트 구조

- `main.c`: 메인 프로그램 진입점 및 시스템 초기화 로직 (Wi-Fi, NTP, SPI, LCD
  구동)과 디스플레이 렌더러 함수, 버튼 제어 및 딥 슬립 기능 포함.
- `config.h`: (사용자 생성 필요) 접속할 Wi-Fi AP 및 계정 정보 구조를 담은 시크릿
  헤더 파일.
- `font8x16.h`: 화면 출력을 위한 8x16 픽셀 도트 매트릭스 폰트. 숫자는 로직
  내부에서 4배 크기 확대 적용.
- `CMakeLists.txt`: CMake 빌드 설정.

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
