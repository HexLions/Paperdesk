// web_server.h — PaperDesk v4.0 REST API (ESP32 + Telegram)
#pragma once
#include <WebServer.h>
#include <LittleFS.h>
#include "task_manager.h"
#include "config.h"
#include "telegram.h"
#include "page.h"

WebServer server(80);
static bool webNeedsRedraw = false;
static bool webActivity    = false;  // non-destructive ping: keeps the active window alive without forcing a redraw

void sendJson(int code, const char* json) { server.send(code, "application/json", json); }
void handleRoot() { webActivity = true; server.send_P(200, "text/html", INDEX_HTML); }

// Task API
void handleGetTasks() { webActivity = true; File f=LittleFS.open("/tasks.json","r");if(!f){sendJson(200,"[]");return;}server.streamFile(f,"application/json");f.close(); }
void handleAddTask() {
  if(!server.hasArg("plain")){sendJson(400,"{\"err\":\"no body\"}");return;}
  StaticJsonDocument<256> inp;if(deserializeJson(inp,server.arg("plain"))){sendJson(400,"{\"err\":\"bad\"}");return;}
  const char*text=inp["text"]|"";if(!text[0]){sendJson(400,"{\"err\":\"empty\"}");return;}
  int id=addTask(text,inp["pri"]|1,inp["cat"]|"",inp["due"]|"");
  char buf[32];snprintf(buf,32,"{\"id\":%d}",id);sendJson(201,buf);webNeedsRedraw=true;
}
void handleToggle(){StaticJsonDocument<64> i;if(deserializeJson(i,server.arg("plain"))){sendJson(400,"{\"err\":\"bad\"}");return;}int id=i["id"]|0;if(id<=0||!toggleTask(id)){sendJson(404,"{\"err\":\"nf\"}");return;}sendJson(200,"{\"ok\":true}");webNeedsRedraw=true;}
void handleDelete(){StaticJsonDocument<64> i;if(deserializeJson(i,server.arg("plain"))){sendJson(400,"{\"err\":\"bad\"}");return;}int id=i["id"]|0;if(id<=0||!deleteTask(id)){sendJson(404,"{\"err\":\"nf\"}");return;}sendJson(200,"{\"ok\":true}");webNeedsRedraw=true;}
void handleClear(){int n=clearDone();char b[32];snprintf(b,32,"{\"cleared\":%d}",n);sendJson(200,b);if(n>0)webNeedsRedraw=true;}
void handleEditTask(){
  if(!server.hasArg("plain")){sendJson(400,"{\"err\":\"no body\"}");return;}
  StaticJsonDocument<256> inp;if(deserializeJson(inp,server.arg("plain"))){sendJson(400,"{\"err\":\"bad\"}");return;}
  int id=inp["id"]|0;if(id<=0){sendJson(400,"{\"err\":\"no id\"}");return;}
  const char*text=inp["text"]|"";int pri=inp["pri"]|1;const char*cat=inp["cat"]|"";const char*due=inp["due"]|"";
  if(!editTask(id,text,pri,cat,due)){sendJson(404,"{\"err\":\"nf\"}");return;}
  sendJson(200,"{\"ok\":true}");webNeedsRedraw=true;
}
void handleDeleteAll(){int n=deleteAllTasks();char b[32];snprintf(b,32,"{\"deleted\":%d}",n);sendJson(200,b);if(n>0)webNeedsRedraw=true;}
void handleRefresh(){webNeedsRedraw=true;sendJson(200,"{\"ok\":true}");}

// Status
void handleStatus() {
  webActivity = true;
  readTasks();int total=0,done=0;
  for(JsonObject t:taskArray()){total++;if(t["done"].as<bool>())done++;}
  int ac=total-done;
  unsigned long up=millis()/1000;
  int tp=taskPagesNeeded(ac);
  char buf[512];
  snprintf(buf,sizeof(buf),
    "{\"heap\":%u,\"uptime\":%lu,\"rssi\":%d,\"ip\":\"%s\","
    "\"active\":%d,\"total\":%d,\"sleep\":%d,\"font\":%d,"
    "\"btns\":%s,\"cpage\":%d,\"tpages\":%d,\"cp\":[%d,%d],"
    "\"tg\":%s}",
    ESP.getFreeHeap(),up,(int)WiFi.RSSI(),WiFi.localIP().toString().c_str(),
    ac,total,cfg.sleepMode,cfg.fontId,
    cfg.buttonsEnabled?"true":"false",cfg.currentPage,tp,
    cfg.customPages[0],cfg.customPages[1],
    (cfg.tgBotToken[0] && cfg.tgChatId[0])?"true":"false");
  sendJson(200,buf);
}

// Config GET
void handleGetConfig() {
  webActivity = true;
  char buf[512];
  snprintf(buf,sizeof(buf),
    "{\"sleep\":%d,\"font\":%d,\"btns\":%s,"
    "\"cpage\":%d,\"cp\":[%d,%d],"
    "\"tg_tok\":\"%s\",\"tg_cid\":\"%s\","
    "\"th1\":%d,\"tm1\":%d,\"th2\":%d,\"tm2\":%d}",
    cfg.sleepMode,cfg.fontId,cfg.buttonsEnabled?"true":"false",
    cfg.currentPage,cfg.customPages[0],cfg.customPages[1],
    cfg.tgBotToken,cfg.tgChatId,
    cfg.tgHour1,cfg.tgMin1,cfg.tgHour2,cfg.tgMin2);
  sendJson(200,buf);
}

// Config POST
void handleSetConfig() {
  if(!server.hasArg("plain")){sendJson(400,"{\"err\":\"no body\"}");return;}
  StaticJsonDocument<512> inp;if(deserializeJson(inp,server.arg("plain"))){sendJson(400,"{\"err\":\"bad\"}");return;}
  if(inp.containsKey("sleep")){cfg.sleepMode=inp["sleep"]|0;cfg.sleepMinutes=sleepModeMinutes(cfg.sleepMode);}
  if(inp.containsKey("font")){int nf=inp["font"]|0;if(nf!=cfg.fontId){cfg.fontId=nf;webNeedsRedraw=true;}}
  if(inp.containsKey("btns"))cfg.buttonsEnabled=inp["btns"]|false;
  if(inp.containsKey("cp")){JsonArray ca=inp["cp"].as<JsonArray>();for(int i=0;i<CUSTOM_PAGES&&i<(int)ca.size();i++)cfg.customPages[i]=ca[i]|PAGE_OFF;webNeedsRedraw=true;}
  // Telegram
  if(inp.containsKey("tg_tok")){const char*t=inp["tg_tok"]|"";strncpy(cfg.tgBotToken,t,sizeof(cfg.tgBotToken)-1);cfg.tgBotToken[sizeof(cfg.tgBotToken)-1]='\0';}
  if(inp.containsKey("tg_cid")){const char*c=inp["tg_cid"]|"";strncpy(cfg.tgChatId,c,sizeof(cfg.tgChatId)-1);cfg.tgChatId[sizeof(cfg.tgChatId)-1]='\0';}
  if(inp.containsKey("th1"))cfg.tgHour1=inp["th1"]|-1;
  if(inp.containsKey("tm1"))cfg.tgMin1=inp["tm1"]|0;
  if(inp.containsKey("th2"))cfg.tgHour2=inp["th2"]|-1;
  if(inp.containsKey("tm2"))cfg.tgMin2=inp["tm2"]|0;
  saveConfig();sendJson(200,"{\"ok\":true}");
}

void handleSetPage() {
  StaticJsonDocument<64> inp;if(deserializeJson(inp,server.arg("plain"))){sendJson(400,"{\"err\":\"bad\"}");return;}
  int p=inp["page"]|0;
  if(p>=0&&p<TOTAL_PAGES){cfg.currentPage=p;saveConfig();webNeedsRedraw=true;sendJson(200,"{\"ok\":true}");}
  else sendJson(400,"{\"err\":\"invalid\"}");
}

// Test Telegram
void handleTelegramTest(){
  if(!cfg.tgBotToken[0]||!cfg.tgChatId[0]){sendJson(400,"{\"err\":\"no bot token or chat id\"}");return;}
  bool ok=telegramSend("✅ <b>PaperDesk Test</b>\nTelegram notifications are working!");
  sendJson(ok?200:500,ok?"{\"ok\":true}":"{\"err\":\"fail\"}");
}

// PWA
static const char MANIFEST[] PROGMEM = R"json({"name":"PaperDesk","short_name":"PaperDesk","start_url":"/","display":"standalone","background_color":"#0a0a0a","theme_color":"#0a0a0a","icons":[{"src":"/icon.svg","sizes":"any","type":"image/svg+xml"},{"src":"/icon.svg","sizes":"192x192","type":"image/svg+xml","purpose":"any"},{"src":"/icon.svg","sizes":"512x512","type":"image/svg+xml","purpose":"any maskable"}]})json";
static const char SW_JS[] PROGMEM = R"js(self.addEventListener('fetch',e=>e.respondWith(fetch(e.request).catch(()=>caches.match(e.request))));self.addEventListener('install',()=>self.skipWaiting());self.addEventListener('activate',()=>self.clients.claim());)js";
static const char ICON_SVG[] PROGMEM = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 512 512'><rect width='512' height='512' rx='64' fill='#0a0a0a'/><text x='256' y='320' text-anchor='middle' font-size='240' fill='white' font-family='Courier New,monospace' font-weight='bold'>PD</text></svg>";

void setupWebServer() {
  server.on("/",HTTP_GET,handleRoot);
  server.on("/manifest.json",HTTP_GET,[](){ server.send_P(200,"application/manifest+json",MANIFEST); });
  server.on("/sw.js",HTTP_GET,[](){ server.send_P(200,"application/javascript",SW_JS); });
  server.on("/icon.svg",HTTP_GET,[](){ server.send_P(200,"image/svg+xml",ICON_SVG); });
  server.on("/api/tasks",HTTP_GET,handleGetTasks);
  server.on("/api/tasks",HTTP_POST,handleAddTask);
  server.on("/api/tasks/toggle",HTTP_POST,handleToggle);
  server.on("/api/tasks/delete",HTTP_POST,handleDelete);
  server.on("/api/tasks/clear",HTTP_POST,handleClear);
  server.on("/api/tasks/edit",HTTP_POST,handleEditTask);
  server.on("/api/tasks/deleteall",HTTP_POST,handleDeleteAll);
  server.on("/api/status",HTTP_GET,handleStatus);
  server.on("/api/refresh",HTTP_POST,handleRefresh);
  server.on("/api/config",HTTP_GET,handleGetConfig);
  server.on("/api/config",HTTP_POST,handleSetConfig);
  server.on("/api/page",HTTP_POST,handleSetPage);
  server.on("/api/telegram/test",HTTP_POST,handleTelegramTest);
  server.begin();
}
