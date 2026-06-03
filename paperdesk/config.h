// config.h — PaperDesk configuration (ESP32 + Telegram)
#pragma once
#include <LittleFS.h>
#include <ArduinoJson.h>

#define PAGE_OFF    0
#define PAGE_LIST   1
#define PAGE_FOCUS  2
#define PAGE_CLOCK  3
#define PAGE_STATUS 4

#define TASK_PAGES    3
#define CUSTOM_PAGES  2
#define TOTAL_PAGES   5
#define TASKS_PER_PAGE 6

int sleepModeMinutes(int m) {
  switch(m) { case 1:return 5; case 2:return 15; case 3:return 30; default:return 0; }
}

struct PdConfig {
  int  sleepMode;
  int  sleepMinutes;
  int  fontId;
  bool buttonsEnabled;
  int  customPages[CUSTOM_PAGES];
  int  currentPage;
  char tgBotToken[64];
  char tgChatId[16];
  int  tgHour1, tgMin1;
  int  tgHour2, tgMin2;
};

static PdConfig cfg = {
  0, 0, 0, false,    // sleepMode=0 → Always On (sleep disabled)
  {PAGE_CLOCK, PAGE_STATUS},
  0,
  "", "", 9, 0, 18, 0
};

int taskPagesNeeded(int activeCount) {
  if (activeCount <= 0) return 1;
  int pages = (activeCount + TASKS_PER_PAGE - 1) / TASKS_PER_PAGE;
  if (pages > TASK_PAGES) pages = TASK_PAGES;
  return pages;
}

int totalPagesActive(int activeCount) {
  int tp = taskPagesNeeded(activeCount);
  for (int i = 0; i < CUSTOM_PAGES; i++)
    if (cfg.customPages[i] != PAGE_OFF) tp++;
  return tp;
}

bool isTaskPage(int page) { return page < TASK_PAGES; }

int customPageType(int page) {
  if (page < TASK_PAGES) return PAGE_LIST;
  int ci = page - TASK_PAGES;
  if (ci < 0 || ci >= CUSTOM_PAGES) return PAGE_OFF;
  return cfg.customPages[ci];
}

void loadConfig() {
  if (!LittleFS.exists("/config.json")) return;
  File f = LittleFS.open("/config.json", "r");
  if (!f) return;
  StaticJsonDocument<512> d;
  if (deserializeJson(d, f)) { f.close(); return; }
  f.close();
  cfg.sleepMode = d["sleep"] | 0;
  cfg.sleepMinutes = sleepModeMinutes(cfg.sleepMode);
  cfg.fontId = d["font"] | 0;
  if (cfg.fontId >= 2) cfg.fontId = 0;  // clamp to the 2 available fonts (0=Pixel, 1=MonoBold)
  cfg.buttonsEnabled = d["btns"] | false;
  cfg.currentPage = d["cpage"] | 0;
  if (d.containsKey("cp")) {
    JsonArray ca = d["cp"].as<JsonArray>();
    for (int i = 0; i < CUSTOM_PAGES && i < (int)ca.size(); i++)
      cfg.customPages[i] = ca[i] | PAGE_OFF;
  }
  const char* tok = d["tg_tok"] | "";
  strncpy(cfg.tgBotToken, tok, sizeof(cfg.tgBotToken)-1);
  cfg.tgBotToken[sizeof(cfg.tgBotToken)-1] = '\0';
  const char* cid = d["tg_cid"] | "";
  strncpy(cfg.tgChatId, cid, sizeof(cfg.tgChatId)-1);
  cfg.tgChatId[sizeof(cfg.tgChatId)-1] = '\0';
  cfg.tgHour1 = d["th1"] | 9;   cfg.tgMin1 = d["tm1"] | 0;
  cfg.tgHour2 = d["th2"] | 18;  cfg.tgMin2 = d["tm2"] | 0;
}

void saveConfig() {
  File f = LittleFS.open("/config.json", "w");
  if (!f) return;
  StaticJsonDocument<512> d;
  d["sleep"] = cfg.sleepMode;
  d["font"] = cfg.fontId;
  d["btns"] = cfg.buttonsEnabled;
  d["cpage"] = cfg.currentPage;
  JsonArray ca = d.createNestedArray("cp");
  for (int i = 0; i < CUSTOM_PAGES; i++) ca.add(cfg.customPages[i]);
  d["tg_tok"] = cfg.tgBotToken;
  d["tg_cid"] = cfg.tgChatId;
  d["th1"] = cfg.tgHour1; d["tm1"] = cfg.tgMin1;
  d["th2"] = cfg.tgHour2; d["tm2"] = cfg.tgMin2;
  serializeJson(d, f);
  f.close();
}
