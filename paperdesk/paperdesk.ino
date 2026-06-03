/*
 * PaperDesk v4.2 — AZDelivery LOLIN32 Lite + WeAct e-Paper 4.2"
 * Ported from ESP8266 to ESP32 with LiPo battery monitoring
 * Features: Web UI, native Deep Sleep, Focus Mode, Telegram Bot, Battery %
 * http://paperdesk.local
 *
 * LOLIN32 Lite pinout e-Paper 4.2":
 *   CLK  -> GPIO18 (VSPI_SCK)
 *   DIN  -> GPIO23 (VSPI_MOSI)
 *   CS   -> GPIO5
 *   DC   -> GPIO17
 *   RST  -> GPIO16
 *   BUSY -> GPIO4
 *
 * Battery:
 *   GPIO35 — internal ADC with resistor divider (100K/100K on the board)
 *
 * Buttons (optional):
 *   NEXT -> GPIO33  DONE -> GPIO32  PAGE -> GPIO25  REFRESH -> GPIO26
 *
 * --- Changelog --------------------------------------------------------------
 *   v4.2 (2026-05-31) - Wake from deep sleep by pressing REFRESH (ext0 with
 *                       pull-up held: no more spurious wakeups).
 *   v4.1 (2026-05-31) - Battery optimization: Telegram polling 2s/5s instead
 *                       of 200ms (removed the continuous TLS handshakes),
 *                       active-window keep-alive, idle 30s -> 20s.
 *   v4.0              - Base: Web UI, Deep Sleep, Focus Mode, Telegram Bot.
 */

// --- Firmware version -------------------------------------------------------
// Increment on EVERY change (even small) and update the changelog above.
#define FW_VERSION "4.2"

#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <GxEPD2_BW.h>
#include <time.h>
#include <esp_sleep.h>
#include <esp_wifi.h>
#include <driver/rtc_io.h>   // RTC pull-up for the button wake in deep sleep

#include "config.h"
#include "task_manager.h"
#include "telegram.h"
#include "buttons.h"
#include "display_render.h"
#include "web_server.h"

// --- Config -----------------------------------------------------------------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// --- RTC memory (survives deep sleep) ---------------------------------------
RTC_DATA_ATTR static uint32_t rtcIP      = 0;  // cached IP -> skip DHCP on wake
RTC_DATA_ATTR static uint32_t rtcGW      = 0;  // Gateway
RTC_DATA_ATTR static uint32_t rtcSN      = 0;  // Subnet
RTC_DATA_ATTR static time_t   rtcLastNtp = 0;  // last NTP sync -> skip if < 6h

// E-Paper pins - LOLIN32 Lite (VSPI)
#define EPD_BUSY  4
#define EPD_RST   16
#define EPD_DC    17
#define EPD_CS    5

GxEPD2_BW<GxEPD2_420_GDEY042T81, GxEPD2_420_GDEY042T81::HEIGHT / 4>
  display(GxEPD2_420_GDEY042T81(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

#define TZ_ROME "CET-1CEST,M3.5.0,M10.5.0/3"

struct tm getNow() {
  time_t t; time(&t);
  struct tm ti; localtime_r(&t, &ti);
  return ti;
}

bool connectWiFi() {
  WiFi.mode(WIFI_STA);
  // IP cached in RTC -> skip DHCP, saves ~1s of connection
  if (rtcIP) {
    WiFi.config(IPAddress(rtcIP), IPAddress(rtcGW), IPAddress(rtcSN), IPAddress(rtcGW));
    Serial.print("[WiFi] IP cached, skip DHCP - ");
  }
  // reduced TX power: enough for home use, saves ~10mA on transmit
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int att = 0;
  while (WiFi.status() != WL_CONNECTED && att++ < 40) {
    delay(500); Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    // Save IP for the next wake
    rtcIP = (uint32_t)WiFi.localIP();
    rtcGW = (uint32_t)WiFi.gatewayIP();
    rtcSN = (uint32_t)WiFi.subnetMask();
    Serial.printf("\nIP: %s\n", WiFi.localIP().toString().c_str());
    return true;
  }
  rtcIP = 0;  // invalid cache, next wake will redo DHCP
  WiFi.softAP("PaperDesk", "paperdesk123");
  Serial.println("\nAP: 192.168.4.1");
  return false;
}

// Deep sleep with timer wake-up + (optional) button wake-up.
// Button wake uses ext0 on a SINGLE RTC pin (BTN_WAKE_PIN) with the internal
// pull-up kept active during sleep: this way the pin does not "float" and does
// not cause the spurious wakeups seen in the past.
void goToSleep() {
  Serial.println("[SLEEP] Deep sleep");
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(100);
  if (cfg.sleepMode > 0) {
    esp_sleep_enable_timer_wakeup(cfg.sleepMinutes * 60ULL * 1000000ULL);
    Serial.printf("[SLEEP] Timer wake-up: %d min\n", cfg.sleepMinutes);
    // Button wake - only if buttons are enabled.
    // ext0: wake when BTN_WAKE_PIN goes LOW (pressed).
    if (cfg.buttonsEnabled) {
      gpio_num_t wp = (gpio_num_t)BTN_WAKE_PIN;
      rtc_gpio_pullup_en(wp);
      rtc_gpio_pulldown_dis(wp);
      esp_sleep_enable_ext0_wakeup(wp, 0);
      Serial.printf("[SLEEP] Wake button: GPIO%d\n", (int)wp);
    }
  }
  esp_deep_sleep_start();
}

// --- Setup ------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  Serial.println("\n[BOOT] PaperDesk v" FW_VERSION " - LOLIN32 Lite");

  // -- Immediate power saving --
  btStop();                    // Bluetooth disabled - not needed, saves ~5mA
  setCpuFrequencyMhz(80);      // CPU 80MHz instead of 240MHz - more than enough

  // Filesystem
  if (!LittleFS.begin(true)) { Serial.println("[ERR] LittleFS"); return; }
  initTaskFile();
  loadConfig();
  initTelegramState();

  Serial.printf("[CFG] sleep=%d page=%d tg=%s\n",
    cfg.sleepMode, cfg.currentPage,
    cfg.tgBotToken[0] ? "on" : "off");

  // WiFi
  Serial.print("[WiFi] ");
  connectWiFi();
  // Modem sleep: WiFi sleeps between requests - saves 15-30mA
  // MIN_MODEM is more router-compatible than MAX_MODEM
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM);

  // mDNS
  MDNS.begin("paperdesk");

  // NTP - timezone always applied (RAM reset on deep sleep)
  // Network sync only if never done or > 6h ago: saves ~1s of WiFi each wake
  setenv("TZ", TZ_ROME, 1); tzset();
  time_t now = 0; time(&now);
  if (now < 1000000 || rtcLastNtp == 0 || (now - rtcLastNtp) > 21600) {
    Serial.print("[NTP] sync... ");
    configTzTime(TZ_ROME, "pool.ntp.org", "time.google.com");
    now = 0; int tries = 0;
    while (now < 1000000 && tries++ < 20) { delay(500); time(&now); }
    if (now > 1000000) { rtcLastNtp = now; Serial.println("ok"); }
  } else {
    Serial.println("[NTP] skip (recent sync)");
  }

  // Display
  SPI.begin(18, -1, 23, EPD_CS);
  display.init(115200, true, 2, false);
  display.setRotation(0);
  renderDisplay(display, getNow());

  // Buttons
  initButtons();

  // Web server
  setupWebServer();

  // Telegram scheduled notifications
  checkTelegram(getNow());
  // Telegram commands: process messages received during sleep right away
  checkTelegramCommands();

  Serial.printf("[OK] heap=%u\n", ESP.getFreeHeap());
}

// --- Loop -------------------------------------------------------------------
static unsigned long lastActivity = 0;

void loop() {
  if (lastActivity == 0) lastActivity = millis();

  server.handleClient();

  if (webNeedsRedraw || btnNeedsRedraw || tgNeedsRedraw) {
    lastActivity = millis();
    webNeedsRedraw = false;
    btnNeedsRedraw = false;
    tgNeedsRedraw = false;
    delay(300);
    renderDisplay(display, getNow());
  }

  checkButtons();
  checkHighlightExpiry();

  static unsigned long lastTgCheck = 0;
  if (millis() - lastTgCheck > 60000) {
    lastTgCheck = millis();
    checkTelegram(getNow());
  }

  // Poll Telegram at low frequency: each getUpdates opens a NEW HTTPS connection
  // (TLS handshake) that keeps CPU+radio busy for ~1-2s. At 200ms the handshakes
  // overlapped, keeping the radio always on -> it was the dominant drain.
  // timeout=0 -> the call does not block the loop: web and buttons stay responsive.
  //   Always On  -> 2s (fast response)
  //   Battery    -> 5s (max saving, latency irrelevant with deep sleep)
  static unsigned long lastTgPoll = 0;
  unsigned long tgInterval = (cfg.sleepMode == 0) ? 2000UL : 5000UL;
  if (millis() - lastTgPoll > tgInterval) {
    lastTgPoll = millis();
    checkTelegramCommands();
  }

  // Any interaction (Telegram or web) keeps the active window alive,
  // so we can go to sleep sooner when nothing is happening.
  if (tgHadActivity) { tgHadActivity = false; lastActivity = millis(); }
  if (webActivity)   { webActivity   = false; lastActivity = millis(); }

  // Deep sleep - smart logic:
  //   If idle for 20s -> sleep immediately (nobody is using the device)
  //   Never beyond 1/3 of the sleep period -> guaranteed max window
  if (cfg.sleepMode > 0) {
    unsigned long maxWakeMs  = (unsigned long)cfg.sleepMinutes * 60UL * 1000UL / 3UL;
    bool idle    = (millis() - lastActivity) > 20000UL;
    bool maxTime = millis() > maxWakeMs;
    if (idle || maxTime) goToSleep();
  }

  delay(10);
}
