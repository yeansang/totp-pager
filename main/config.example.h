#pragma once

// ==========================================
// CONFIGURATION
// ==========================================
// Replace these with actual values before compiling for your environment
#define WIFI_SSID "your_wifi_ssid"
#define WIFI_PASS "your_wifi_password"

typedef struct {
  const char *name;
  const char *secret;
} totp_account_t;

static const totp_account_t totp_accounts[] = {
    {"account1", "SECRET1"},
    {"account2", "SECRET2"},
    {"account3", "SECRET3"}
};

#define NUM_TOTP_ACCOUNTS (sizeof(totp_accounts) / sizeof(totp_accounts[0]))
