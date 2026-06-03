// task_manager.h — PaperDesk task engine (ESP32)
#pragma once
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>

#define JSON_SIZE 2048  // ESP32 has more RAM: bumped from 1536 to 2048
static StaticJsonDocument<JSON_SIZE> _doc;

// ── File I/O ─────────────────────────────────────────────────────────────────

bool readTasks() {
  _doc.clear();
  File f = LittleFS.open("/tasks.json", "r");
  if (!f) { _doc.to<JsonArray>(); return false; }
  auto err = deserializeJson(_doc, f);
  f.close();
  if (err) { _doc.to<JsonArray>(); return false; }
  return true;
}

bool writeTasks() {
  File f = LittleFS.open("/tasks.json", "w");
  if (!f) return false;
  serializeJson(_doc, f);
  f.close();
  return true;
}

JsonArray taskArray() { return _doc.as<JsonArray>(); }

void initTaskFile() {
  if (!LittleFS.exists("/tasks.json")) {
    File f = LittleFS.open("/tasks.json", "w");
    if (f) { f.print("[]"); f.close(); }
  }
}

// ── Helpers ──────────────────────────────────────────────────────────────────

int daysUntilDue(const char* d) {
  if (!d || strlen(d) < 10) return 9999;
  time_t now; time(&now);
  struct tm ti; localtime_r(&now, &ti);
  struct tm today = {}; today.tm_year = ti.tm_year; today.tm_mon = ti.tm_mon; today.tm_mday = ti.tm_mday;
  struct tm due = {};
  char b[5];
  strncpy(b, d, 4);     b[4]=0; due.tm_year = atoi(b)-1900;
  strncpy(b, d+5, 2);   b[2]=0; due.tm_mon  = atoi(b)-1;
  strncpy(b, d+8, 2);   b[2]=0; due.tm_mday = atoi(b);
  return (int)((mktime(&due) - mktime(&today)) / 86400);
}

int addTask(const char* text, int priority, const char* cat, const char* due) {
  readTasks();
  JsonArray arr = taskArray();
  int maxId = 0;
  for (JsonObject t : arr) { int i = t["id"]|0; if (i > maxId) maxId = i; }
  JsonObject n = arr.createNestedObject();
  n["id"] = maxId + 1;
  n["text"] = text;
  n["done"] = false;
  n["pri"] = priority;
  if (cat && cat[0]) n["cat"] = cat;
  if (due && due[0]) n["due"] = due;
  writeTasks();
  return maxId + 1;
}

bool toggleTask(int id) {
  readTasks();
  for (JsonObject t : taskArray()) {
    if ((t["id"]|0) == id) { t["done"] = !t["done"].as<bool>(); writeTasks(); return true; }
  }
  return false;
}

bool deleteTask(int id) {
  readTasks();
  JsonArray arr = taskArray();
  File f = LittleFS.open("/tasks.json", "w");
  if (!f) return false;
  bool found = false, first = true;
  f.print('[');
  for (JsonObject t : arr) {
    if ((t["id"]|0) == id) { found = true; continue; }
    if (!first) f.print(',');
    serializeJson(t, f);
    first = false;
  }
  f.print(']');
  f.close();
  return found;
}

int clearDone() {
  readTasks();
  JsonArray arr = taskArray();
  File f = LittleFS.open("/tasks.json", "w");
  if (!f) return 0;
  int n = 0; bool first = true;
  f.print('[');
  for (JsonObject t : arr) {
    if (t["done"].as<bool>()) { n++; continue; }
    if (!first) f.print(',');
    serializeJson(t, f);
    first = false;
  }
  f.print(']');
  f.close();
  return n;
}

bool editTask(int id, const char* text, int pri, const char* cat, const char* due) {
  readTasks();
  for (JsonObject t : taskArray()) {
    if ((t["id"]|0) == id) {
      if (text && text[0]) t["text"] = text;
      t["pri"] = pri;
      if (cat) { if (cat[0]) t["cat"] = cat; else t.remove("cat"); }
      if (due) { if (due[0]) t["due"] = due; else t.remove("due"); }
      writeTasks();
      return true;
    }
  }
  return false;
}

int deleteAllTasks() {
  readTasks();
  int n = taskArray().size();
  File f = LittleFS.open("/tasks.json", "w");
  if (!f) return 0;
  f.print("[]");
  f.close();
  return n;
}
