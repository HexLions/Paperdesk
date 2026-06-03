// buttons.h — 4 physical buttons PaperDesk (ESP32 LOLIN32 Lite)
// Pins remapped for ESP32 — avoid GPIO0 (boot), GPIO2 (LED), GPIO34-39 (input only, no pullup)
#pragma once
#include "config.h"
#include "task_manager.h"

#define BTN_NEXT_PIN    33
#define BTN_DONE_PIN    32
#define BTN_PAGE_PIN    25
#define BTN_REFRESH_PIN 26
#define BTN_DEBOUNCE_MS 300

// Pin that wakes the board from deep sleep (ext0 = a single RTC pin).
// REFRESH (GPIO26) is the safe choice: on wake it only redraws.
// To change it, point this define to another BTN_*_PIN (33/32/25/26 are all RTC).
#define BTN_WAKE_PIN    BTN_REFRESH_PIN

static int currentTaskIdx = 0;
static bool btnNeedsRedraw = false;

static unsigned long lastBtnNext = 0;
static unsigned long lastBtnDone = 0;
static unsigned long lastBtnPage = 0;
static unsigned long lastBtnRefresh = 0;

// Temporary highlight: after 20s the task goes back to non-grey
#define HIGHLIGHT_DURATION_MS 20000
static bool  highlightActive = false;      // whether the highlight is visible
static unsigned long highlightExpire = 0;  // millis() at which to turn off the grey

void initButtons() {
  if (!cfg.buttonsEnabled) return;
  pinMode(BTN_NEXT_PIN, INPUT_PULLUP);
  pinMode(BTN_DONE_PIN, INPUT_PULLUP);
  pinMode(BTN_PAGE_PIN, INPUT_PULLUP);
  pinMode(BTN_REFRESH_PIN, INPUT_PULLUP);
}

int getTaskIdAtIndex(int idx) {
  readTasks();
  int count = 0;
  for (int pass = 0; pass < 3; pass++)
    for (JsonObject t : taskArray()) {
      if (t["done"].as<bool>()) continue;
      if ((t["pri"]|0) != pass) continue;
      if (count == idx) return t["id"] | 0;
      count++;
    }
  return -1;
}

int countActiveTasks() {
  readTasks();
  int n = 0;
  for (JsonObject t : taskArray()) if (!t["done"].as<bool>()) n++;
  return n;
}

// Check if the highlight expired (20s) and redraw to remove the grey
void checkHighlightExpiry() {
  if (highlightActive && millis() >= highlightExpire) {
    highlightActive = false;
    btnNeedsRedraw = true;   // redraw without the grey
  }
}

void checkButtons() {
  if (!cfg.buttonsEnabled) return;
  unsigned long now = millis();

  // NEXT — highlight the task for 20s, then the grey disappears
  if (digitalRead(BTN_NEXT_PIN) == LOW && now - lastBtnNext > BTN_DEBOUNCE_MS) {
    lastBtnNext = now;
    if (isTaskPage(cfg.currentPage)) {
      int total = countActiveTasks();
      if (total > 0) {
        currentTaskIdx = (currentTaskIdx + 1) % total;  // cycle to next task
        highlightActive = true;
        highlightExpire = now + HIGHLIGHT_DURATION_MS;
        btnNeedsRedraw = true;
      }
    }
  }

  // DONE
  if (digitalRead(BTN_DONE_PIN) == LOW && now - lastBtnDone > BTN_DEBOUNCE_MS) {
    lastBtnDone = now;
    if (isTaskPage(cfg.currentPage)) {
      int id = getTaskIdAtIndex(currentTaskIdx);
      if (id > 0) {
        toggleTask(id);
        int total = countActiveTasks();
        if (currentTaskIdx >= total && total > 0) currentTaskIdx = total - 1;
        if (total == 0) currentTaskIdx = 0;
        btnNeedsRedraw = true;
      }
    }
  }

  // PAGE
  if (digitalRead(BTN_PAGE_PIN) == LOW && now - lastBtnPage > BTN_DEBOUNCE_MS) {
    lastBtnPage = now;
    int ac = countActiveTasks();
    int tp = taskPagesNeeded(ac);
    int valid[TOTAL_PAGES];
    int nv = 0;
    for (int i = 0; i < tp; i++) valid[nv++] = i;
    for (int i = 0; i < CUSTOM_PAGES; i++)
      if (cfg.customPages[i] != PAGE_OFF) valid[nv++] = TASK_PAGES + i;
    int cur = -1;
    for (int i = 0; i < nv; i++) if (valid[i] == cfg.currentPage) { cur = i; break; }
    int next = (cur + 1) % nv;
    cfg.currentPage = valid[next];
    currentTaskIdx = 0;
    btnNeedsRedraw = true;
  }

  // REFRESH
  if (digitalRead(BTN_REFRESH_PIN) == LOW && now - lastBtnRefresh > BTN_DEBOUNCE_MS) {
    lastBtnRefresh = now;
    btnNeedsRedraw = true;
  }
}