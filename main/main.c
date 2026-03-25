#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_event.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sleep.h"
#include "esp_sntp.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "mbedtls/md.h"
#include "nvs_flash.h"
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "config.h"
#include "font8x16.h"

static const char *TAG = "TOTP_PAGER";

// Button Pins
#define BUTTON_PIN_0 0
#define BUTTON_PIN_35 35

// ST7789 TFT Driver
#define PIN_NUM_TFT_MISO -1
#define PIN_NUM_TFT_MOSI 19
#define PIN_NUM_TFT_SCLK 18
#define PIN_NUM_TFT_CS 5
#define PIN_NUM_TFT_DC 16
#define PIN_NUM_TFT_RST 23
#define PIN_NUM_TFT_BL 4

#define LCD_HOST SPI2_HOST
#define LCD_PIXEL_CLOCK_HZ (20 * 1000 * 1000)
#define LCD_H_RES 240
#define LCD_V_RES 320

// Event group for WiFi
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0

// ==========================================
// WIFI & NTP
// ==========================================
static void event_handler(void *arg, esp_event_base_t event_base,
                          int32_t event_id, void *event_data) {
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
    esp_wifi_connect();
  } else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_STA_DISCONNECTED) {
    esp_wifi_connect();
    ESP_LOGI(TAG, "retry to connect to the AP");
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
    ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
    xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
  }
}

void wifi_init_sta(void) {
  s_wifi_event_group = xEventGroupCreate();
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_create_default_wifi_sta();

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));

  esp_event_handler_instance_t instance_any_id;
  esp_event_handler_instance_t instance_got_ip;
  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, &instance_any_id));
  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, &instance_got_ip));

  wifi_config_t wifi_config = {
      .sta =
          {
              .ssid = WIFI_SSID,
              .password = WIFI_PASS,
          },
  };
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
  ESP_ERROR_CHECK(esp_wifi_start());

  ESP_LOGI(TAG, "wifi_init_sta finished. Waiting for connection...");
  xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE, pdFALSE,
                      portMAX_DELAY);
}

void initialize_sntp(void) {
  ESP_LOGI(TAG, "Initializing SNTP");
  esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
  esp_sntp_setservername(0, "time.google.com");
  esp_sntp_init();

  time_t now = 0;
  struct tm timeinfo = {0};
  int retry = 0;
  const int retry_count = 15;
  while (sntp_get_sync_status() == SNTP_SYNC_STATUS_RESET &&
         ++retry < retry_count) {
    ESP_LOGI(TAG, "Waiting for system time to be set... (%d/%d)", retry,
             retry_count);
    vTaskDelay(2000 / portTICK_PERIOD_MS);
  }
  time(&now);
  localtime_r(&now, &timeinfo);

  // Set Timezone to KST
  setenv("TZ", "KST-9", 1);
  tzset();
  ESP_LOGI(TAG, "Current time: %s", asctime(&timeinfo));
}

// ==========================================
// TOTP
// ==========================================
int base32_decode(const char *encoded, uint8_t *result, int buf_size) {
  int buffer = 0;
  int bits_left = 0;
  int count = 0;
  for (const char *ptr = encoded; count < buf_size && *ptr; ++ptr) {
    uint8_t ch = *ptr;
    if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '-') {
      continue;
    }
    buffer <<= 5;
    if (ch >= 'A' && ch <= 'Z') {
      buffer |= (ch - 'A');
    } else if (ch >= 'a' && ch <= 'z') {
      buffer |= (ch - 'a');
    } else if (ch >= '2' && ch <= '7') {
      buffer |= (ch - '2' + 26);
    } else if (ch == '=') {
      break; // Padding
    } else {
      return -1; // Invalid character
    }
    bits_left += 5;
    if (bits_left >= 8) {
      result[count++] = buffer >> (bits_left - 8);
      bits_left -= 8;
    }
  }
  return count;
}

uint32_t generate_totp(const char *secret_b32, time_t current_time) {
  uint8_t secret_bytes[64];
  int secret_len =
      base32_decode(secret_b32, secret_bytes, sizeof(secret_bytes));
  if (secret_len <= 0)
    return 0;

  uint64_t time_step = current_time / 30;
  uint8_t time_bytes[8];
  for (int i = 7; i >= 0; i--) {
    time_bytes[i] = time_step & 0xFF;
    time_step >>= 8;
  }

  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA1), 1);
  mbedtls_md_hmac_starts(&ctx, secret_bytes, secret_len);
  mbedtls_md_hmac_update(&ctx, time_bytes, 8);

  uint8_t hash[20];
  mbedtls_md_hmac_finish(&ctx, hash);
  mbedtls_md_free(&ctx);

  int offset = hash[19] & 0x0f;
  uint32_t binary =
      ((hash[offset] & 0x7f) << 24) | ((hash[offset + 1] & 0xff) << 16) |
      ((hash[offset + 2] & 0xff) << 8) | (hash[offset + 3] & 0xff);

  return binary % 1000000;
}

static volatile int current_totp_index = 0;
static volatile bool force_redraw = false;

static void button_task(void *arg) {
  gpio_config_t btn_conf = {
      .pin_bit_mask = (1ULL << BUTTON_PIN_0) | (1ULL << BUTTON_PIN_35),
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  gpio_config(&btn_conf);

  int press_time_0 = 0;
  int press_time_35 = 0;
  bool is_pressed_0 = false;
  bool is_pressed_35 = false;

  while (1) {
    bool state_0 = (gpio_get_level(BUTTON_PIN_0) == 0); // active low
    bool state_35 = (gpio_get_level(BUTTON_PIN_35) == 0);

    // Button 0
    if (state_0) {
      if (!is_pressed_0) {
        is_pressed_0 = true;
        press_time_0 = 0;
      }
      press_time_0 += 10;
      if (press_time_0 == 1000) {
        ESP_LOGI(TAG, "Button 0 Long Press. Entering Sleep.");
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_deep_sleep_start();
      }
    } else {
      if (is_pressed_0) {
        if (press_time_0 > 50 && press_time_0 < 1000) {
          current_totp_index = (current_totp_index + 1) % NUM_TOTP_ACCOUNTS;
          force_redraw = true;
        }
        is_pressed_0 = false;
      }
    }

    // Button 35
    if (state_35) {
      if (!is_pressed_35) {
        is_pressed_35 = true;
        press_time_35 = 0;
      }
      press_time_35 += 10;
      if (press_time_35 == 1000) {
        ESP_LOGI(TAG, "Button 35 Long Press. Entering Sleep.");
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_deep_sleep_start();
      }
    } else {
      if (is_pressed_35) {
        if (press_time_35 > 50 && press_time_35 < 1000) {
          current_totp_index =
              (current_totp_index + NUM_TOTP_ACCOUNTS - 1) % NUM_TOTP_ACCOUNTS;
          force_redraw = true;
        }
        is_pressed_35 = false;
      }
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// ==========================================
// RENDERER
// ==========================================
// 8x16 font scaled by 4 -> 32x64 digits
#define SCALE_FACTOR 4
#define CHAR_WIDTH (8 * SCALE_FACTOR)   // 32
#define CHAR_HEIGHT (16 * SCALE_FACTOR) // 64
#define CHAR_SPACING 8                  // 숫자 사이 간격 (8 픽셀)

// Landscape 방향이므로 가로/세로 길이를 바꾼 논리 해상도를 사용합니다.
#define LOGICAL_WIDTH LCD_V_RES
#define LOGICAL_HEIGHT LCD_H_RES

#define TOTP_Y_OFFSET (((LOGICAL_HEIGHT - CHAR_HEIGHT) / 2) + 10)
#define TOTP_X_OFFSET                                                          \
  ((LOGICAL_WIDTH - (6 * CHAR_WIDTH + 5 * CHAR_SPACING)) / 2)

void lcd_draw_ui(esp_lcd_panel_handle_t panel_handle, uint32_t totp_code,
                 const char *name, uint16_t *text_buffer) {
  uint16_t bg_color = 0x0000;

  // 1. Draw Account Name
  int scale_n = 2;
  int char_w_n = 8 * scale_n;
  int char_h_n = 16 * scale_n;
  int max_name_len = 12; // max characters to wipe
  int name_w = max_name_len * char_w_n;
  int name_h = char_h_n;
  uint16_t fg_n = 0x07FF; // Cyan color for the name

  for (int i = 0; i < name_w * name_h; i++) {
    text_buffer[i] = bg_color;
  }

  int len = strlen(name);
  if (len > max_name_len)
    len = max_name_len;
  int start_x_off = (name_w - len * char_w_n) / 2;

  for (int i = 0; i < len; i++) {
    int char_idx = name[i];
    if (char_idx < 0 || char_idx > 127)
      char_idx = 32;
    const uint8_t *glyph = font8x16[char_idx];
    int x_off = start_x_off + i * char_w_n;
    for (int y = 0; y < char_h_n; y++) {
      uint8_t row = glyph[y / scale_n];
      for (int x = 0; x < char_w_n; x++) {
        if (row & (1 << (x / scale_n))) {
          text_buffer[y * name_w + (x_off + x)] = fg_n;
        }
      }
    }
  }

  int nx_pos = (LOGICAL_WIDTH - name_w) / 2;
  int ny_pos = TOTP_Y_OFFSET - char_h_n - 10;
  esp_lcd_panel_draw_bitmap(panel_handle, nx_pos, ny_pos, nx_pos + name_w,
                            ny_pos + name_h, text_buffer);

  // Wait for DMA transfer of Name to finish before drawing TOTP over same
  // buffer
  vTaskDelay(pdMS_TO_TICKS(30));

  // 2. Draw TOTP Code
  char buf[10];
  snprintf(buf, sizeof(buf), "%06lu", (unsigned long)totp_code);
  uint16_t fg_t = 0xFFFF; // White

  int t_w = 6 * CHAR_WIDTH + 5 * CHAR_SPACING;
  int t_h = CHAR_HEIGHT;

  for (int i = 0; i < t_w * t_h; i++) {
    text_buffer[i] = bg_color;
  }

  for (int i = 0; i < 6; i++) {
    int char_idx = buf[i];
    if (char_idx < 0 || char_idx > 127)
      char_idx = 32;
    const uint8_t *glyph = font8x16[char_idx];
    int char_x_offset = i * (CHAR_WIDTH + CHAR_SPACING);

    for (int y = 0; y < CHAR_HEIGHT; y++) {
      uint8_t row = glyph[y / SCALE_FACTOR];
      for (int x = 0; x < CHAR_WIDTH; x++) {
        if (row & (1 << (x / SCALE_FACTOR))) {
          text_buffer[y * t_w + (char_x_offset + x)] = fg_t;
        }
      }
    }
  }

  esp_lcd_panel_draw_bitmap(panel_handle, TOTP_X_OFFSET, TOTP_Y_OFFSET,
                            TOTP_X_OFFSET + t_w, TOTP_Y_OFFSET + t_h,
                            text_buffer);
}

void app_main(void) {
  // Initialize NVS
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
      ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ret = nvs_flash_init();
  }
  ESP_ERROR_CHECK(ret);

  ESP_LOGI(TAG, "Turn on LCD backlight");
  gpio_config_t bk_gpio_config = {.mode = GPIO_MODE_OUTPUT,
                                  .pin_bit_mask = 1ULL << PIN_NUM_TFT_BL};
  ESP_ERROR_CHECK(gpio_config(&bk_gpio_config));
  gpio_set_level(PIN_NUM_TFT_BL, 1);

  ESP_LOGI(TAG, "Initialize SPI bus");
  spi_bus_config_t buscfg = {
      .sclk_io_num = PIN_NUM_TFT_SCLK,
      .mosi_io_num = PIN_NUM_TFT_MOSI,
      .miso_io_num = PIN_NUM_TFT_MISO,
      .quadwp_io_num = -1,
      .quadhd_io_num = -1,
      .max_transfer_sz = LCD_H_RES * 80 * sizeof(uint16_t),
  };
  ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &buscfg, SPI_DMA_CH_AUTO));

  esp_lcd_panel_io_handle_t io_handle = NULL;
  esp_lcd_panel_io_spi_config_t io_config = {
      .dc_gpio_num = PIN_NUM_TFT_DC,
      .cs_gpio_num = PIN_NUM_TFT_CS,
      .pclk_hz = LCD_PIXEL_CLOCK_HZ,
      .lcd_cmd_bits = 8,
      .lcd_param_bits = 8,
      .spi_mode = 0,
      .trans_queue_depth = 10,
      .on_color_trans_done = NULL,
      .user_ctx = NULL,
  };
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST,
                                           &io_config, &io_handle));

  esp_lcd_panel_handle_t panel_handle = NULL;
  esp_lcd_panel_dev_config_t panel_config = {
      .reset_gpio_num = PIN_NUM_TFT_RST,
      .rgb_endian = LCD_RGB_ENDIAN_RGB,
      .bits_per_pixel = 16,
  };
  ESP_ERROR_CHECK(
      esp_lcd_new_panel_st7789(io_handle, &panel_config, &panel_handle));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));
  ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_handle, true));

  // 90도 회전을 위해 X/Y 축 스왑 및 미러링 적용
  ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel_handle, true));
  ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel_handle, false, true));

  ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_handle, true));

  // Clear Screen to Black
  size_t line_size = LOGICAL_WIDTH * 20 * sizeof(uint16_t);
  uint16_t *clear_buf = (uint16_t *)heap_caps_malloc(line_size, MALLOC_CAP_DMA);
  memset(clear_buf, 0, line_size);
  for (int y = 0; y < LOGICAL_HEIGHT; y += 20) {
    esp_lcd_panel_draw_bitmap(panel_handle, 0, y, LOGICAL_WIDTH, y + 20,
                              clear_buf);
  }
  heap_caps_free(clear_buf);

  wifi_init_sta();
  initialize_sntp();

  // 비동기 DMA 전송 시 버퍼 덮어쓰기를 막기 위한 전체 문자열 통합 버퍼 (232 x
  // 64 = 29696 bytes)
  int text_total_width = 6 * CHAR_WIDTH + 5 * CHAR_SPACING;
  size_t char_buf_size = text_total_width * CHAR_HEIGHT * sizeof(uint16_t);
  uint16_t *char_buf =
      (uint16_t *)heap_caps_malloc(char_buf_size, MALLOC_CAP_DMA);

  // Configure Ext0 Wakeup on Pin 0 (Pin 35 is not RTC-capable on ESP32-S3 for
  // wakeup)
  esp_sleep_enable_ext0_wakeup(BUTTON_PIN_0, 0);

  // Start Button Debounce Task
  xTaskCreate(button_task, "button_task", 4096, NULL, 5, NULL);

  uint32_t last_displayed_totp = 0xFFFFFFFF;
  int last_displayed_index = -1;

  while (1) {
    time_t now;
    time(&now);

    int idx = current_totp_index;
    uint32_t current_totp = generate_totp(totp_accounts[idx].secret, now);

    if (current_totp != last_displayed_totp || idx != last_displayed_index ||
        force_redraw) {
      force_redraw = false;
      ESP_LOGI(TAG, "Display Update: %s -> %06lu", totp_accounts[idx].name,
               (unsigned long)current_totp);
      lcd_draw_ui(panel_handle, current_totp, totp_accounts[idx].name,
                  char_buf);
      last_displayed_totp = current_totp;
      last_displayed_index = idx;
    }

    vTaskDelay(pdMS_TO_TICKS(200));
  }
}
