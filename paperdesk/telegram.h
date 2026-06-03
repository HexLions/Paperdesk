// telegram.h — PaperDesk Telegram bot (ESP32)
// Push notifications + commands + persistent reply keyboard + per-task inline keyboard
#pragma once
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <WiFi.h>
#include "task_manager.h"
#include "config.h"

// ── Persistent state ──────────────────────────────────────────────────────────
static int  lastTgDay     = -1;
static int  lastTgSlot    = -1;
static long lastUpdateId  = 0;
static bool tgNeedsRedraw = false;
static bool tgHadActivity = false;  // true when an update arrives → keeps the active window alive
// tgFirstPoll removed: offset=lastUpdateId+1 already filters out old messages
static int  tgFocusIdx     = 0;   // focus index used by the inline buttons
static int  tgPendingState = 0;   // 0=idle 1=add 2=addH 3=addL 4=edit 5=due 6=cat
static int  tgPendingId    = -1;  // task ID pending for edit/due/cat

// Persistent reply keyboard: 6 buttons in 3 rows × 2 columns
static const char REPLY_KEYBOARD[] PROGMEM =
  "{\"keyboard\":["
  "[{\"text\":\"\xF0\x9F\x93\x8B List\"},{\"text\":\"\xF0\x9F\x8E\xAF Focus\"}],"
  "[{\"text\":\"\xE2\x9E\x95 Add\"},{\"text\":\"\xF0\x9F\x94\x84 Refresh\"}],"
  "[{\"text\":\"\xF0\x9F\xA7\xB9 Clear\"},{\"text\":\"\xE2\x9D\x93 Help\"}]"
  "],\"resize_keyboard\":true,\"is_persistent\":true}";

// ── State file I/O ──────────────────────────────────────────────────────────
void initTelegramState() {
  if (!LittleFS.exists("/tg.json")) return;
  File f = LittleFS.open("/tg.json", "r");
  if (!f) return;
  StaticJsonDocument<128> d;
  deserializeJson(d, f); f.close();
  lastTgDay    = d["day"]  | -1;
  lastTgSlot   = d["slot"] | -1;
  lastUpdateId = d["last"] | 0L;
}

void saveTelegramState() {
  File f = LittleFS.open("/tg.json", "w");
  if (!f) return;
  f.printf("{\"day\":%d,\"slot\":%d,\"last\":%ld}",
    lastTgDay, lastTgSlot, lastUpdateId);
  f.close();
}

// ── Helpers ─────────────────────────────────────────────────────────────────
String htmlEscape(const char* s) {
  String out;
  while (*s) {
    char c = *s++;
    if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '&') out += "&amp;";
    else out += c;
  }
  return out;
}

// JSON-escape to embed text into a hand-built JSON body
String jsonEscape(const char* s) {
  String out;
  while (*s) {
    char c = *s++;
    if (c == '"')       out += "\\\"";
    else if (c == '\\') out += "\\\\";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else if ((unsigned char)c < 0x20) { char b[8]; snprintf(b,8,"\\u%04x",c); out+=b; }
    else out += c;
  }
  return out;
}

// ── Send message with optional inline keyboard (default: reply keyboard) ────
bool telegramSend(const char* text, const char* inlineKb = nullptr, bool forceReply = false) {
  if (!cfg.tgBotToken[0] || !cfg.tgChatId[0]) return false;
  if (WiFi.status() != WL_CONNECTED) return false;

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;

  String url = "https://api.telegram.org/bot";
  url += cfg.tgBotToken;
  url += "/sendMessage";

  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");

  String body = "{\"chat_id\":\"";
  body += cfg.tgChatId;
  body += "\",\"parse_mode\":\"HTML\",\"text\":\"";
  body += jsonEscape(text);
  body += "\",\"reply_markup\":";
  if (forceReply)                   body += "{\"force_reply\":true,\"selective\":false}";
  else if (inlineKb && inlineKb[0]) body += inlineKb;
  else                              body += FPSTR(REPLY_KEYBOARD);
  body += "}";

  int code = http.POST(body);
  http.end();
  Serial.printf("[TG] send code=%d\n", code);
  return code == 200;
}

// ── Answer the callback_query (removes the loading spinner) ─────────────────
void telegramAnswerCallback(const char* callbackId, const char* text, bool alert) {
  if (!cfg.tgBotToken[0]) return;
  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;

  String url = "https://api.telegram.org/bot";
  url += cfg.tgBotToken;
  url += "/answerCallbackQuery";

  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");

  String body = "{\"callback_query_id\":\"";
  body += callbackId;
  body += "\",\"text\":\"";
  body += jsonEscape(text);
  body += "\",\"show_alert\":";
  body += (alert ? "true" : "false");
  body += "}";

  http.POST(body);
  http.end();
}

// ── Inline keyboard builders ────────────────────────────────────────────────
// Task list with [✅ #id] [🗑 #id] buttons per row
String buildListKeyboard(JsonArray arr, int maxTasks) {
  String kb = "{\"inline_keyboard\":[";
  bool first = true; int n = 0;
  for (int pass = 0; pass < 3 && n < maxTasks; pass++) {
    for (JsonObject t : arr) {
      if (n >= maxTasks) break;
      if (t["done"].as<bool>()) continue;
      if ((t["pri"] | 0) != pass) continue;
      int id = t["id"] | 0;
      if (!first) kb += ",";
      kb += "[{\"text\":\"\xE2\x9C\x85 #";
      kb += String(id);
      kb += "\",\"callback_data\":\"done:";
      kb += String(id);
      kb += "\"},{\"text\":\"\xF0\x9F\x97\x91 #";
      kb += String(id);
      kb += "\",\"callback_data\":\"del:";
      kb += String(id);
      kb += "\"}]";
      first = false; n++;
    }
  }
  kb += "]}";
  return kb;
}

// Focus: [Done] [Next] [+1d]
String buildFocusKeyboard(int id) {
  String kb = "{\"inline_keyboard\":[[";
  kb += "{\"text\":\"\xE2\x9C\x85 Done\",\"callback_data\":\"done:";
  kb += String(id); kb += "\"},";
  kb += "{\"text\":\"\xE2\x8F\xAD Next\",\"callback_data\":\"next:";
  kb += String(id); kb += "\"},";
  kb += "{\"text\":\"\xF0\x9F\x93\x85 +1d\",\"callback_data\":\"post:";
  kb += String(id); kb += "\"}";
  kb += "]]}";
  return kb;
}

// Notification: [✅ #id] for each urgent task
String buildNotifKeyboard(JsonArray arr, int maxTasks) {
  String kb = "{\"inline_keyboard\":[";
  bool first = true; int n = 0;
  for (JsonObject t : arr) {
    if (n >= maxTasks) break;
    if (t["done"].as<bool>()) continue;
    int days = daysUntilDue(t["due"] | "");
    if (days == 9999 || days > 3) continue;
    int id = t["id"] | 0;
    if (!first) kb += ",";
    kb += "[{\"text\":\"\xE2\x9C\x85 Done #";
    kb += String(id);
    kb += "\",\"callback_data\":\"done:";
    kb += String(id);
    kb += "\"}]";
    first = false; n++;
  }
  kb += "]}";
  return kb;
}

// Postpone a task by N days: update "due"
bool postponeTask(int id, int days) {
  readTasks();
  for (JsonObject t : taskArray()) {
    if ((t["id"] | 0) == id) {
      const char* curDue = t["due"] | "";
      time_t baseT;
      if (curDue[0] && strlen(curDue) >= 10) {
        struct tm due = {};
        char b[5];
        strncpy(b, curDue, 4);   b[4]=0; due.tm_year = atoi(b)-1900;
        strncpy(b, curDue+5, 2); b[2]=0; due.tm_mon  = atoi(b)-1;
        strncpy(b, curDue+8, 2); b[2]=0; due.tm_mday = atoi(b);
        baseT = mktime(&due);
      } else {
        time(&baseT);
      }
      baseT += (time_t)days * 86400L;
      struct tm ti;
      localtime_r(&baseT, &ti);
      char newDue[11];
      snprintf(newDue, 11, "%04d-%02d-%02d", ti.tm_year+1900, ti.tm_mon+1, ti.tm_mday);
      const char* text = t["text"] | "";
      int pri = t["pri"] | 1;
      const char* cat = t["cat"] | "";
      return editTask(id, text, pri, cat, newDue);
    }
  }
  return false;
}

// ── Command text generators ─────────────────────────────────────────────────
String cmdListText() {
  readTasks();
  JsonArray arr = taskArray();
  String msg = "<b>📋 Active tasks</b>\n\n";
  int count = 0;
  for (int pass = 0; pass < 3; pass++) {
    for (JsonObject t : arr) {
      if (t["done"].as<bool>()) continue;
      int p = t["pri"] | 0;
      if (p != pass) continue;
      const char* emoji = p == 0 ? "🔴" : p == 1 ? "⚪" : "🔵";
      int days = daysUntilDue(t["due"] | "");
      msg += emoji;
      msg += " <b>#";
      msg += String(t["id"] | 0);
      msg += "</b> ";
      msg += htmlEscape(t["text"] | "");
      const char* cat = t["cat"] | "";
      if (cat[0]) { msg += " ["; msg += htmlEscape(cat); msg += "]"; }
      if (days != 9999) {
        msg += " <i>(";
        if (days < 0) { msg += "-"; msg += String(-days); msg += "D"; }
        else if (days == 0) msg += "TODAY";
        else if (days == 1) msg += "TMW";
        else { msg += "+"; msg += String(days); msg += "D"; }
        msg += ")</i>";
      }
      msg += "\n";
      count++;
    }
  }
  if (count == 0) msg += "✅ No active tasks";
  else { msg += "\n<i>Total: "; msg += String(count); msg += "</i>"; }
  return msg;
}

// cmdFocusText + id of the focused task (-1 if none)
String cmdFocusText(int& outId) {
  readTasks();
  JsonArray arr = taskArray();
  JsonObject best;
  bool found = false;
  int cnt = 0;
  // Cycle using tgFocusIdx for "Next"
  for (int pass = 0; pass < 3; pass++) {
    for (JsonObject t : arr) {
      if (t["done"].as<bool>()) continue;
      if ((t["pri"] | 0) != pass) continue;
      if (cnt == tgFocusIdx) { best = t; found = true; }
      cnt++;
    }
  }
  if (!found || cnt == 0) {
    outId = -1;
    return "✅ No tasks, you're free!";
  }
  if (tgFocusIdx >= cnt) { tgFocusIdx = 0; return cmdFocusText(outId); }
  outId = best["id"] | 0;

  String msg = "<b>🎯 FOCUS</b> <i>(";
  msg += String(tgFocusIdx + 1);
  msg += "/";
  msg += String(cnt);
  msg += ")</i>\n\n";
  int pri = best["pri"] | 1;
  const char* emoji = pri == 0 ? "🔴" : pri == 1 ? "⚪" : "🔵";
  msg += emoji;
  msg += " <b>#";
  msg += String(outId);
  msg += "</b> ";
  msg += htmlEscape(best["text"] | "");
  const char* cat = best["cat"] | "";
  if (cat[0]) { msg += "\n["; msg += htmlEscape(cat); msg += "]"; }
  int days = daysUntilDue(best["due"] | "");
  if (days != 9999) {
    msg += "\n";
    if (days < 0) { msg += "⚠️ Overdue by "; msg += String(-days); msg += " days"; }
    else if (days == 0) msg += "⚠️ Due TODAY";
    else if (days == 1) msg += "📅 Tomorrow";
    else { msg += "📅 In "; msg += String(days); msg += " days"; }
  }
  return msg;
}

String cmdStatusText() {
  readTasks();
  int total = 0, done = 0;
  for (JsonObject t : taskArray()) { total++; if (t["done"].as<bool>()) done++; }
  int ac = total - done;
  unsigned long up = millis() / 1000;

  String msg = "<b>🖥 PaperDesk Status</b>\n\n";
  msg += "IP: <code>"; msg += WiFi.localIP().toString(); msg += "</code>\n";
  msg += "RSSI: "; msg += String((int)WiFi.RSSI()); msg += " dBm\n";
  msg += "Heap: "; msg += String(ESP.getFreeHeap() / 1024); msg += " KB\n";
  msg += "Uptime: "; msg += String(up / 3600); msg += "h ";
  msg += String((up % 3600) / 60); msg += "m\n";
  msg += "Task: "; msg += String(ac); msg += "/"; msg += String(total); msg += "\n";
  const char* sn[] = {"Always On", "5 min", "15 min", "30 min"};
  msg += "Sleep: "; msg += sn[cfg.sleepMode]; msg += "\n";
  msg += "Page: "; msg += String(cfg.currentPage); msg += "\n";
  msg += "FW: v"; msg += FW_VERSION;
  return msg;
}

String cmdHelpText() {
  String msg = "<b>\xF0\x9F\x93\x96 PaperDesk Commands</b>\n\n";  // 📖
  msg += "Use the buttons below or type:\n\n";
  msg += "<b>Add task</b>\n";
  msg += "\xE2\x9E\x95 Add — the bot asks for the text (interactive)\n";  // ➕
  msg += "/add — normal task (interactive)\n";
  msg += "/addh — high priority (interactive)\n";
  msg += "/addl — low priority (interactive)\n";
  msg += "<i>Or: /add &lt;text&gt; all on one line</i>\n\n";
  msg += "<b>Manage tasks</b>\n";
  msg += "/done &lt;id&gt; — toggle done\n";
  msg += "/del &lt;id&gt; — delete task\n";
  msg += "/edit &lt;id&gt; — edit text (interactive)\n";
  msg += "/due &lt;id&gt; — set due date (interactive)\n";
  msg += "/cat &lt;id&gt; — set category (interactive)\n\n";
  msg += "<b>Navigation</b>\n";
  msg += "/list — active tasks (with \xE2\x9C\x85 \xF0\x9F\x97\x91 buttons)\n";   // ✅ 🗑
  msg += "/focus — top priority task (with \xE2\x8F\xAD \xF0\x9F\x93\x85)\n";    // ⏭ 📅
  msg += "/status — board info\n";
  msg += "/refresh — refresh display\n";
  msg += "/clear — remove completed\n";
  msg += "/page &lt;n&gt; — change page (0-4)\n\n";
  msg += "<i>During interactive input, any button cancels the operation.</i>";
  return msg;
}

// ── Senders: send message + appropriate keyboard ────────────────────────────
void sendList() {
  readTasks();
  JsonArray arr = taskArray();
  String text = cmdListText();
  // Count active tasks to decide whether to include the keyboard
  int ac = 0; for (JsonObject t : arr) if (!t["done"].as<bool>()) ac++;
  if (ac > 0) {
    String kb = buildListKeyboard(arr, 10);
    telegramSend(text.c_str(), kb.c_str());
  } else {
    telegramSend(text.c_str());
  }
}

void sendFocus() {
  int id = -1;
  String text = cmdFocusText(id);
  if (id > 0) {
    String kb = buildFocusKeyboard(id);
    telegramSend(text.c_str(), kb.c_str());
  } else {
    telegramSend(text.c_str());
  }
}

// ── Text command dispatcher ─────────────────────────────────────────────────
void processMessage(long chatIdNum, const char* text) {
  // Auth
  char chatIdStr[24];
  snprintf(chatIdStr, 24, "%ld", chatIdNum);
  if (strcmp(chatIdStr, cfg.tgChatId) != 0) {
    Serial.printf("[TG] unauthorized chat: %s\n", chatIdStr);
    return;
  }
  if (!text || !text[0]) return;

  String raw = text;

  // ── Pending-state handling (multi-step commands with force_reply) ────────
  if (tgPendingState != 0) {
    // If a command or a keyboard button arrives → cancel the pending state
    bool isCmd = (raw[0] == '/') ||
                 raw.startsWith("\xF0\x9F\x93\x8B") ||  // 📋
                 raw.startsWith("\xF0\x9F\x8E\xAF") ||  // 🎯
                 raw.startsWith("\xE2\x9E\x95")     ||  // ➕
                 raw.startsWith("\xF0\x9F\x94\x84") ||  // 🔄
                 raw.startsWith("\xF0\x9F\xA7\xB9") ||  // 🧹
                 raw.startsWith("\xE2\x9D\x93");        // ❓
    if (isCmd) {
      tgPendingState = 0; tgPendingId = -1;
      telegramSend("\xE2\x9A\xA0\xEF\xB8\x8F Operation cancelled.");  // ⚠️
      // fall-through: process the command normally
    } else {
      // Free text → it's the answer to the prompt
      String input = raw; input.trim();
      if (input.length() == 0) {
        telegramSend("Empty text, try again:", nullptr, true);
        return;
      }
      int prevState = tgPendingState;
      int prevId    = tgPendingId;
      tgPendingState = 0; tgPendingId = -1;

      if (prevState == 1 || prevState == 2 || prevState == 3) {
        // ADD: 1=normal 2=high 3=low
        int pri = (prevState == 2) ? 0 : (prevState == 3) ? 2 : 1;
        int id  = addTask(input.c_str(), pri, "", "");
        tgNeedsRedraw = true;
        const char* priLabel = (prevState == 2) ? " \xF0\x9F\x94\xB4" : (prevState == 3) ? " \xF0\x9F\x94\xB5" : "";
        String r = "\xE2\x9C\x85 Task #"; r += id; r += priLabel;  // ✅
        r += " added\n<i>"; r += htmlEscape(input.c_str()); r += "</i>";
        telegramSend(r.c_str());

      } else if (prevState == 4) {
        // EDIT text
        readTasks(); bool ok = false;
        for (JsonObject t : taskArray()) {
          if ((t["id"] | 0) == prevId) {
            ok = editTask(prevId, input.c_str(), t["pri"] | 1, t["cat"] | "", t["due"] | "");
            break;
          }
        }
        if (ok) {
          tgNeedsRedraw = true;
          String r = "\xE2\x9C\x8F\xEF\xB8\x8F Task #"; r += prevId; r += " edited";  // ✏️
          telegramSend(r.c_str());
        } else {
          String r = "\xE2\x9D\x8C Task #"; r += prevId; r += " not found";  // ❌
          telegramSend(r.c_str());
        }

      } else if (prevState == 5) {
        // DUE date
        readTasks(); bool ok = false;
        for (JsonObject t : taskArray()) {
          if ((t["id"] | 0) == prevId) {
            ok = editTask(prevId, t["text"] | "", t["pri"] | 1, t["cat"] | "", input.c_str());
            break;
          }
        }
        if (ok) {
          tgNeedsRedraw = true;
          String r = "\xF0\x9F\x93\x85 Task #"; r += prevId; r += " \xE2\x86\x92 "; r += input;  // 📅 →
          telegramSend(r.c_str());
        } else {
          String r = "\xE2\x9D\x8C Task #"; r += prevId; r += " not found";
          telegramSend(r.c_str());
        }

      } else if (prevState == 6) {
        // CATEGORY
        readTasks(); bool ok = false;
        for (JsonObject t : taskArray()) {
          if ((t["id"] | 0) == prevId) {
            ok = editTask(prevId, t["text"] | "", t["pri"] | 1, input.c_str(), t["due"] | "");
            break;
          }
        }
        if (ok) {
          tgNeedsRedraw = true;
          String r = "\xF0\x9F\x8F\xB7 Task #"; r += prevId; r += " \xE2\x86\x92 ["; r += input; r += "]";  // 🏷 →
          telegramSend(r.c_str());
        } else {
          String r = "\xE2\x9D\x8C Task #"; r += prevId; r += " not found";
          telegramSend(r.c_str());
        }
      }
      return;  // always return after handling the pending state
    }
  }

  // ── Parse command or emoji shortcut ─────────────────────────────────────
  String cmd, args;
  if      (raw.startsWith("\xF0\x9F\x93\x8B")) { cmd = "/list"; }    // 📋
  else if (raw.startsWith("\xF0\x9F\x8E\xAF")) { cmd = "/focus"; }   // 🎯
  else if (raw.startsWith("\xE2\x9E\x95"))     { cmd = "/add"; }     // ➕
  else if (raw.startsWith("\xF0\x9F\x96\xA5")) { cmd = "/status"; }  // 🖥
  else if (raw.startsWith("\xF0\x9F\x94\x84")) { cmd = "/refresh"; } // 🔄
  else if (raw.startsWith("\xF0\x9F\xA7\xB9")) { cmd = "/clear"; }   // 🧹
  else if (raw.startsWith("\xE2\x9D\x93"))     { cmd = "/help"; }    // ❓
  else if (raw[0] == '/') {
    int sp = raw.indexOf(' ');
    cmd = (sp < 0) ? raw : raw.substring(0, sp);
    args = (sp < 0) ? String("") : raw.substring(sp + 1);
    args.trim();
    int at = cmd.indexOf('@');
    if (at > 0) cmd = cmd.substring(0, at);
  }
  else return;  // not a command message

  cmd.toLowerCase();
  Serial.printf("[TG] cmd=%s args=%s\n", cmd.c_str(), args.c_str());

  // ── Command execution ────────────────────────────────────────────────────
  if (cmd == "/start" || cmd == "/help") {
    telegramSend(cmdHelpText().c_str());
  }
  else if (cmd == "/list")   { sendList(); }
  else if (cmd == "/focus")  { tgFocusIdx = 0; sendFocus(); }
  else if (cmd == "/status") { telegramSend(cmdStatusText().c_str()); }
  else if (cmd == "/refresh") {
    tgNeedsRedraw = true;
    telegramSend("\xF0\x9F\x94\x84 Display refreshing");
  }
  else if (cmd == "/clear") {
    int n = clearDone();
    if (n > 0) tgNeedsRedraw = true;
    String r = "\xF0\x9F\xA7\xB9 "; r += n; r += " completed tasks removed";
    telegramSend(r.c_str());
  }

  // /add /addh /addl — with no args: ask for the text with force_reply
  else if (cmd == "/add" || cmd == "/addh" || cmd == "/addl") {
    if (args.length() == 0) {
      tgPendingState = (cmd == "/addh") ? 2 : (cmd == "/addl") ? 3 : 1;
      const char* priLabel = (cmd == "/addh") ? "\xF0\x9F\x94\xB4 high priority"
                           : (cmd == "/addl") ? "\xF0\x9F\x94\xB5 low priority"
                           : "\xE2\x9A\xAA normal";
      String prompt = "\xF0\x9F\x93\x9D <b>New task</b> (";  // 📝
      prompt += priLabel; prompt += ")\n\nSend the task text:";
      telegramSend(prompt.c_str(), nullptr, true);
      return;
    }
    int pri = (cmd == "/addh") ? 0 : (cmd == "/addl") ? 2 : 1;
    int id = addTask(args.c_str(), pri, "", "");
    tgNeedsRedraw = true;
    String r = "\xE2\x9C\x85 Task #"; r += id; r += " added";
    telegramSend(r.c_str());
  }

  else if (cmd == "/done") {
    int id = args.toInt();
    if (id <= 0 || !toggleTask(id)) {
      String r = "\xE2\x9D\x8C Task #"; r += id; r += " not found";
      telegramSend(r.c_str()); return;
    }
    tgNeedsRedraw = true;
    String r = "\xE2\x9C\x85 Task #"; r += id; r += " toggled";
    telegramSend(r.c_str());
  }
  else if (cmd == "/del") {
    int id = args.toInt();
    if (id <= 0 || !deleteTask(id)) {
      String r = "\xE2\x9D\x8C Task #"; r += id; r += " not found";
      telegramSend(r.c_str()); return;
    }
    tgNeedsRedraw = true;
    String r = "\xF0\x9F\x97\x91 Task #"; r += id; r += " deleted";
    telegramSend(r.c_str());
  }
  else if (cmd == "/page") {
    int p = args.toInt();
    if (p < 0 || p >= TOTAL_PAGES) {
      String r = "\xE2\x9D\x8C Invalid page (0-"; r += TOTAL_PAGES-1; r += ")";
      telegramSend(r.c_str()); return;
    }
    cfg.currentPage = p; saveConfig(); tgNeedsRedraw = true;
    String r = "\xF0\x9F\x93\x84 Page: "; r += p;
    telegramSend(r.c_str());
  }

  // /edit — ID only: ask for the new text with force_reply
  else if (cmd == "/edit") {
    if (args.length() == 0) { telegramSend("\xE2\x9D\x8C Usage: /edit &lt;id&gt;"); return; }
    int sp2 = args.indexOf(' ');
    if (sp2 <= 0) {
      int id = args.toInt();
      if (id <= 0) { telegramSend("\xE2\x9D\x8C Invalid ID"); return; }
      tgPendingState = 4; tgPendingId = id;
      String prompt = "\xE2\x9C\x8F\xEF\xB8\x8F <b>Edit task #";  // ✏️
      prompt += id; prompt += "</b>\n\nSend the new text:";
      telegramSend(prompt.c_str(), nullptr, true);
      return;
    }
    int id = args.substring(0, sp2).toInt();
    String newText = args.substring(sp2 + 1);
    readTasks(); bool ok = false;
    for (JsonObject t : taskArray()) {
      if ((t["id"] | 0) == id) {
        ok = editTask(id, newText.c_str(), t["pri"] | 1, t["cat"] | "", t["due"] | "");
        break;
      }
    }
    if (ok) { tgNeedsRedraw = true; String r = "\xE2\x9C\x8F\xEF\xB8\x8F Task #"; r += id; r += " edited"; telegramSend(r.c_str()); }
    else { String r = "\xE2\x9D\x8C Task #"; r += id; r += " not found"; telegramSend(r.c_str()); }
  }

  // /due — ID only: ask for the date with force_reply
  else if (cmd == "/due") {
    if (args.length() == 0) { telegramSend("\xE2\x9D\x8C Usage: /due &lt;id&gt;"); return; }
    int sp2 = args.indexOf(' ');
    if (sp2 <= 0) {
      int id = args.toInt();
      if (id <= 0) { telegramSend("\xE2\x9D\x8C Invalid ID"); return; }
      tgPendingState = 5; tgPendingId = id;
      String prompt = "\xF0\x9F\x93\x85 <b>Due date for task #";  // 📅
      prompt += id; prompt += "</b>\n\nSend the date in YYYY-MM-DD format\n<i>e.g.: 2026-05-01</i>";
      telegramSend(prompt.c_str(), nullptr, true);
      return;
    }
    int id = args.substring(0, sp2).toInt();
    String due = args.substring(sp2 + 1); due.trim();
    readTasks(); bool ok = false;
    for (JsonObject t : taskArray()) {
      if ((t["id"] | 0) == id) {
        ok = editTask(id, t["text"] | "", t["pri"] | 1, t["cat"] | "", due.c_str());
        break;
      }
    }
    if (ok) { tgNeedsRedraw = true; String r = "\xF0\x9F\x93\x85 Task #"; r += id; r += " \xE2\x86\x92 "; r += due; telegramSend(r.c_str()); }
    else { String r = "\xE2\x9D\x8C Task #"; r += id; r += " not found"; telegramSend(r.c_str()); }
  }

  // /cat — ID only: ask for the category with force_reply
  else if (cmd == "/cat") {
    if (args.length() == 0) { telegramSend("\xE2\x9D\x8C Usage: /cat &lt;id&gt;"); return; }
    int sp2 = args.indexOf(' ');
    if (sp2 <= 0) {
      int id = args.toInt();
      if (id <= 0) { telegramSend("\xE2\x9D\x8C Invalid ID"); return; }
      tgPendingState = 6; tgPendingId = id;
      String prompt = "\xF0\x9F\x8F\xB7 <b>Category for task #";  // 🏷
      prompt += id; prompt += "</b>\n\nSend the category name:";
      telegramSend(prompt.c_str(), nullptr, true);
      return;
    }
    int id = args.substring(0, sp2).toInt();
    String cat = args.substring(sp2 + 1); cat.trim();
    readTasks(); bool ok = false;
    for (JsonObject t : taskArray()) {
      if ((t["id"] | 0) == id) {
        ok = editTask(id, t["text"] | "", t["pri"] | 1, cat.c_str(), t["due"] | "");
        break;
      }
    }
    if (ok) { tgNeedsRedraw = true; String r = "\xF0\x9F\x8F\xB7 Task #"; r += id; r += " \xE2\x86\x92 ["; r += cat; r += "]"; telegramSend(r.c_str()); }
    else { String r = "\xE2\x9D\x8C Task #"; r += id; r += " not found"; telegramSend(r.c_str()); }
  }

  else {
    telegramSend("\xE2\x9D\x93 Unknown command. /help for the list.");
  }
}

// ── callback_query dispatcher (inline buttons) ──────────────────────────────
void processCallback(long chatIdNum, const char* callbackId, const char* data) {
  char chatIdStr[24];
  snprintf(chatIdStr, 24, "%ld", chatIdNum);
  if (strcmp(chatIdStr, cfg.tgChatId) != 0) {
    telegramAnswerCallback(callbackId, "Unauthorized", true);
    return;
  }
  if (!data || !data[0]) { telegramAnswerCallback(callbackId, "", false); return; }

  Serial.printf("[TG] cb=%s\n", data);

  // Parse "action:id"
  String d = data;
  int colon = d.indexOf(':');
  if (colon <= 0) { telegramAnswerCallback(callbackId, "Invalid format", false); return; }
  String action = d.substring(0, colon);
  int id = d.substring(colon + 1).toInt();

  if (action == "done") {
    if (toggleTask(id)) {
      tgNeedsRedraw = true;
      String a = "✅ Task #"; a += String(id); a += " completed";
      telegramAnswerCallback(callbackId, a.c_str(), false);
    } else {
      telegramAnswerCallback(callbackId, "❌ Not found", true);
    }
  }
  else if (action == "del") {
    if (deleteTask(id)) {
      tgNeedsRedraw = true;
      String a = "🗑 Task #"; a += String(id); a += " deleted";
      telegramAnswerCallback(callbackId, a.c_str(), false);
    } else {
      telegramAnswerCallback(callbackId, "❌ Not found", true);
    }
  }
  else if (action == "next") {
    tgFocusIdx++;
    telegramAnswerCallback(callbackId, "⏭ Next task", false);
    sendFocus();
  }
  else if (action == "post") {
    if (postponeTask(id, 1)) {
      tgNeedsRedraw = true;
      String a = "📅 Task #"; a += String(id); a += " postponed +1d";
      telegramAnswerCallback(callbackId, a.c_str(), false);
    } else {
      telegramAnswerCallback(callbackId, "❌ Not found", true);
    }
  }
  else {
    telegramAnswerCallback(callbackId, "Unknown action", false);
  }
}

// ── getUpdates polling (handles both message and callback_query) ────────────
void checkTelegramCommands() {
  if (!cfg.tgBotToken[0] || !cfg.tgChatId[0]) return;
  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;

  String url = "https://api.telegram.org/bot";
  url += cfg.tgBotToken;
  url += "/getUpdates?offset=";
  url += String(lastUpdateId + 1);
  url += "&timeout=0&limit=5&allowed_updates=[\"message\",\"callback_query\"]";
  // timeout=0: immediate response. Poll spacing is handled by the loop.

  http.begin(client, url);
  http.setTimeout(8000);
  int code = http.GET();
  if (code != 200) { Serial.printf("[TG] upd err=%d\n", code); http.end(); return; }

  DynamicJsonDocument doc(12288);
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) { Serial.printf("[TG] json err: %s\n", err.c_str()); return; }
  if (!doc["ok"].as<bool>()) return;

  JsonArray results = doc["result"].as<JsonArray>();
  bool anyNew = false;

  for (JsonObject u : results) {
    long uid = u["update_id"] | 0L;
    if (uid > lastUpdateId) { lastUpdateId = uid; anyNew = true; }

    JsonObject msg = u["message"];
    if (!msg.isNull()) {
      long chatId = msg["chat"]["id"] | 0L;
      const char* text = msg["text"] | "";
      processMessage(chatId, text);
      continue;
    }
    JsonObject cb = u["callback_query"];
    if (!cb.isNull()) {
      long chatId = cb["message"]["chat"]["id"] | 0L;
      const char* cbId = cb["id"] | "";
      const char* cbData = cb["data"] | "";
      processCallback(chatId, cbId, cbData);
    }
  }

  if (anyNew) { saveTelegramState(); tgHadActivity = true; }
}

// ── Scheduled notification (now with "Done" inline keyboard for urgent tasks) ─
void checkTelegram(const struct tm& ti) {
  if (!cfg.tgBotToken[0] || !cfg.tgChatId[0]) return;

  int slot = 0;
  if (cfg.tgHour1 >= 0 && ti.tm_hour == cfg.tgHour1 && ti.tm_min >= cfg.tgMin1 && ti.tm_min <= cfg.tgMin1 + 2) slot = 1;
  if (cfg.tgHour2 >= 0 && ti.tm_hour == cfg.tgHour2 && ti.tm_min >= cfg.tgMin2 && ti.tm_min <= cfg.tgMin2 + 2) slot = 2;
  if (!slot) return;
  if (lastTgDay == ti.tm_mday && lastTgSlot == slot) return;

  readTasks();
  JsonArray arr = taskArray();

  String msg = "<b>📋 PaperDesk</b>\n\n";
  int count = 0;
  for (JsonObject t : arr) {
    if (t["done"].as<bool>()) continue;
    int days = daysUntilDue(t["due"] | "");
    if (days == 9999 || days > 3) continue;
    const char* emoji = days <= 0 ? "🔴" : days == 1 ? "🟡" : "🟠";
    const char* suf = days < 0 ? "OVERDUE" : days == 0 ? "TODAY" : days == 1 ? "TMW" : "";
    msg += emoji;
    msg += " <b>#";
    msg += String(t["id"] | 0);
    msg += "</b> ";
    msg += htmlEscape(t["text"] | "");
    if (suf[0]) { msg += " ["; msg += suf; msg += "]"; }
    if (days >= 2) { msg += " ["; msg += String(days); msg += "D]"; }
    msg += "\n";
    count++;
  }

  if (count > 0) {
    String kb = buildNotifKeyboard(arr, 10);
    telegramSend(msg.c_str(), kb.c_str());
  } else {
    msg += "✅ No urgent tasks";
    telegramSend(msg.c_str());
  }

  lastTgDay  = ti.tm_mday;
  lastTgSlot = slot;
  saveTelegramState();
}