// display_render.h — PaperDesk multi-page (ESP32)
// OPTIMIZED: only 2 fonts (Pixel + MonoBold) to save flash
#pragma once
#include <GxEPD2_BW.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include "task_manager.h"
#include "config.h"

// Font: 0=Pixel (built-in), 1=MonoBold
struct FontSet { const GFXfont* b9; const GFXfont* b12; };
static const FontSet FONTS[] = {
  {nullptr, nullptr},                              // 0: Pixel (built-in)
  {&FreeMonoBold9pt7b, nullptr},                   // 1: Mono Bold
};
#define NUM_FONTS 2

extern int currentTaskIdx;
extern bool highlightActive;

template<typename D> void setBodyFont(D& d, bool lg) {
  int f=cfg.fontId;if(f<0||f>=NUM_FONTS)f=0;
  if(f==0){d.setFont(nullptr);d.setTextSize(lg?2:1);}
  else{const GFXfont*g=lg?FONTS[f].b12:FONTS[f].b9;if(!g)g=FONTS[f].b9;d.setFont(g);d.setTextSize(1);}
}
int baseOff(bool lg){return cfg.fontId==0?0:lg?18:12;}

// ── Header ───────────────────────────────────────────────────────────────────
template<typename D>
void drawHeader(D& d, const struct tm& ti, int W) {
  d.fillRect(0,0,W,24,GxEPD_BLACK);
  d.setFont(nullptr);d.setTextSize(2);d.setTextColor(GxEPD_WHITE);
  d.setCursor(5,4);d.print("PAPERDESK");

  const char*gg[]={"SUN","MON","TUE","WED","THU","FRI","SAT"};
  const char*mm[]={"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
  char ds[12];snprintf(ds,12,"%s %02d %s",gg[ti.tm_wday],ti.tm_mday,mm[ti.tm_mon]);
  d.setTextSize(2);
  d.setCursor(W-strlen(ds)*12-5,4);d.print(ds);
}

// ── Footer ───────────────────────────────────────────────────────────────────
template<typename D>
void drawFooter(D& d, int W, int H, int activeCount) {
  int FY=H-16;
  d.fillRect(0,FY,W,16,GxEPD_BLACK);
  d.setFont(nullptr);d.setTextSize(1);d.setTextColor(GxEPD_WHITE);
  int tp=taskPagesNeeded(activeCount),totalP=tp;
  for(int i=0;i<CUSTOM_PAGES;i++) if(cfg.customPages[i]!=PAGE_OFF) totalP++;
  int dotStartX=W/2-(totalP*10)/2, di=0;
  for(int i=0;i<tp;i++){int x=dotStartX+di*10;if(i==cfg.currentPage)d.fillCircle(x,FY+8,3,GxEPD_WHITE);else d.drawCircle(x,FY+8,2,GxEPD_WHITE);di++;}
  for(int i=0;i<CUSTOM_PAGES;i++){if(cfg.customPages[i]==PAGE_OFF)continue;int x=dotStartX+di*10,pg=TASK_PAGES+i;if(pg==cfg.currentPage)d.fillCircle(x,FY+8,3,GxEPD_WHITE);else d.drawCircle(x,FY+8,2,GxEPD_WHITE);di++;}
  char ip[16];WiFi.localIP().toString().toCharArray(ip,16);
  d.setCursor(W-strlen(ip)*6-5,FY+4);d.print(ip);
}

// ── Task list ────────────────────────────────────────────────────────────────
template<typename D>
void renderTaskPage(D& display, const struct tm& ti, int pageIdx) {
  readTasks();JsonArray arr=taskArray();
  int ac=0;for(JsonObject t:arr)if(!t["done"].as<bool>())ac++;
  const int W=400,H=300,M=5,LY=30;
  const int LH=cfg.fontId==0?32:36;
  const int FY=H-20,LB=FY-4,MX=(LB-LY)/LH;
  int skipCount=pageIdx*MX;
  display.setFullWindow();display.firstPage();
  do{
    display.fillScreen(GxEPD_WHITE);display.setTextWrap(false);
    drawHeader(display,ti,W);
    display.drawFastHLine(0,25,W,GxEPD_BLACK);display.drawFastHLine(0,27,W,GxEPD_BLACK);
    if(pageIdx>0){display.setFont(nullptr);display.setTextSize(1);display.setTextColor(GxEPD_BLACK);char pl[12];snprintf(pl,12,"PAG %d/%d",pageIdx+1,taskPagesNeeded(ac));display.setCursor(W-strlen(pl)*6-5,29);display.print(pl);}
    int y=LY,sh=0,skipped=0;
    for(int pass=0;pass<3&&sh<MX;pass++){
      for(JsonObject t:arr){
        if(sh>=MX||y+LH>LB)break;if(t["done"].as<bool>())continue;
        int p=t["pri"]|0;if(p!=pass)continue;
        if(skipped<skipCount){skipped++;continue;}
        const char*due=t["due"]|"";const char*cat=t["cat"]|"";const char*txt=t["text"]|"";
        int days=daysUntilDue(due);
        // Global index of this task (for highlight)
        int globalIdx=skipped+sh;
        // Highlight the selected task with a grey background (only if active)
        if(globalIdx==currentTaskIdx && highlightActive){
          for(int fy=y;fy<y+LH&&fy<LB;fy++)
            for(int fx=0;fx<W;fx+=2)display.drawPixel(fx,fy,GxEPD_BLACK);
        }
        if(p==0){display.fillRect(0,y+2,4,LH-8,GxEPD_BLACK);display.fillRect(5,y+2,2,LH-8,GxEPD_BLACK);}
        else if(p==2){for(int dd=y+2;dd<y+LH-6;dd+=5)display.fillRect(1,dd,2,3,GxEPD_BLACK);}
        else display.fillRect(1,y+2,2,LH-8,GxEPD_BLACK);
        char dS[8]="";int dW=0;
        if(days!=9999){if(days<0)snprintf(dS,8,"-%dD!",-days);else if(days==0)snprintf(dS,8,"TODAY");else if(days==1)snprintf(dS,8,"TMW");else snprintf(dS,8,"%dD",days);dW=strlen(dS)*12+8;}
        setBodyFont(display,true);display.setTextColor(GxEPD_BLACK);
        int bl=baseOff(true);char lbl[48];strncpy(lbl,txt,47);lbl[47]=0;
        int16_t x1,y1;uint16_t tw,th;int maxPx=W-10-M-dW-8;
        display.getTextBounds(lbl,0,0,&x1,&y1,&tw,&th);
        while((int)tw>maxPx&&strlen(lbl)>3){lbl[strlen(lbl)-1]=0;lbl[strlen(lbl)-1]='~';display.getTextBounds(lbl,0,0,&x1,&y1,&tw,&th);}
        display.setCursor(10,y+4+bl);display.print(lbl);
        if(cat[0]){display.setFont(nullptr);display.setTextSize(1);int cy=cfg.fontId==0?y+22:y+26;if(cy+8<y+LH){display.setCursor(10,cy);display.print('[');for(int i=0;cat[i];i++)display.print((char)toupper(cat[i]));display.print(']');}}
        if(dW>0){display.setFont(nullptr);display.setTextSize(2);int bx=W-dW-M+2,by2=y+3,bh=14;
          if(days<=0){display.fillRect(bx-2,by2,dW-2,bh,GxEPD_BLACK);display.setTextColor(GxEPD_WHITE);display.setCursor(bx,by2);display.print(dS);display.setTextColor(GxEPD_BLACK);}
          else if(days==1){display.drawRect(bx-2,by2,dW-2,bh,GxEPD_BLACK);display.setCursor(bx,by2);display.print(dS);}
          else{display.setCursor(bx,by2);display.print(dS);}}
        if(sh<MX-1){int sy=y+LH-2;if(sy<LB)for(int x=0;x<W;x+=5)display.drawPixel(x,sy,GxEPD_BLACK);}
        y+=LH;sh++;
      }
    }
    if(ac==0&&pageIdx==0){display.setFont(nullptr);display.setTextSize(2);display.setCursor(10,LY+50);display.print("ALL CLEAR.");display.setTextSize(1);display.setCursor(10,LY+78);display.print("http://paperdesk.local");}
    drawFooter(display,W,H,ac);
  }while(display.nextPage());
}

// ── Focus ────────────────────────────────────────────────────────────────────
template<typename D>
void renderFocus(D& display, const struct tm& ti) {
  readTasks();JsonArray arr=taskArray();
  JsonObject best;int cnt=0;
  for(int pass=0;pass<3;pass++)for(JsonObject t:arr){if(t["done"].as<bool>())continue;if((t["pri"]|0)!=pass)continue;if(cnt==currentTaskIdx)best=t;cnt++;}
  if(currentTaskIdx>=cnt&&cnt>0)currentTaskIdx=0;
  const int W=400,H=300;
  display.setFullWindow();display.firstPage();
  do{
    display.fillScreen(GxEPD_WHITE);display.setTextWrap(false);drawHeader(display,ti,W);
    display.setFont(nullptr);display.setTextSize(1);display.setTextColor(GxEPD_BLACK);
    char nav[24];if(cnt>0)snprintf(nav,24,"[FOCUS] %d/%d",currentTaskIdx+1,cnt);else snprintf(nav,24,"[FOCUS]");
    display.setCursor(5,28);display.print(nav);
    if(best.isNull()){display.setFont(nullptr);display.setTextSize(2);display.setCursor(W/2-60,H/2-8);display.print("ALL CLEAR.");}
    else{
      const char*txt=best["text"]|"";const char*cat=best["cat"]|"";int pri=best["pri"]|1;int days=daysUntilDue(best["due"]|"");
      if(pri==0)display.fillRect(0,40,8,H-60,GxEPD_BLACK);
      setBodyFont(display,true);int bl=baseOff(true),lh=cfg.fontId==0?20:22;
      int ty=70+bl,maxW=W-40,len=strlen(txt),pos=0,lines=0;
      while(pos<len&&lines<4){int end=pos+1;while(end<=len){char tmp[64];int tl=end-pos;if(tl>63)tl=63;strncpy(tmp,txt+pos,tl);tmp[tl]=0;int16_t x1,y1;uint16_t tw,th;display.getTextBounds(tmp,0,0,&x1,&y1,&tw,&th);if((int)tw>maxW){end--;break;}end++;}if(end<=pos)end=pos+1;if(end>len)end=len;if(end<len){int sp=end;while(sp>pos&&txt[sp]!=' ')sp--;if(sp>pos)end=sp;}char line[64];int ll=end-pos;if(ll>63)ll=63;strncpy(line,txt+pos,ll);line[ll]=0;display.setCursor(20,ty);display.print(line);ty+=lh+6;lines++;pos=end;if(pos<len&&txt[pos]==' ')pos++;}
      if(cat[0]){setBodyFont(display,false);display.setCursor(20,ty+baseOff(false)+4);display.print('[');for(int i=0;cat[i];i++)display.print((char)toupper(cat[i]));display.print(']');}
      if(days!=9999){char dS[16];if(days<0)snprintf(dS,16,"%dD LATE",-days);else if(days==0)snprintf(dS,16,"TODAY");else if(days==1)snprintf(dS,16,"TOMORROW");else snprintf(dS,16,"IN %dD",days);display.setFont(nullptr);display.setTextSize(2);int bw=strlen(dS)*12+12,bx=W-bw-5,by=H-44;if(days<=0){display.fillRect(bx,by,bw,22,GxEPD_BLACK);display.setTextColor(GxEPD_WHITE);display.setCursor(bx+6,by+3);display.print(dS);display.setTextColor(GxEPD_BLACK);}else{display.drawRect(bx,by,bw,22,GxEPD_BLACK);display.setCursor(bx+6,by+3);display.print(dS);}}
    }
    int ac=0;for(JsonObject t2:arr)if(!t2["done"].as<bool>())ac++;
    drawFooter(display,W,H,ac);
  }while(display.nextPage());
}

// ── Clock ────────────────────────────────────────────────────────────────────
template<typename D>
void renderClock(D& display, const struct tm& ti) {
  const int W=400,H=300;
  readTasks();int ac=0;for(JsonObject t:taskArray())if(!t["done"].as<bool>())ac++;
  display.setFullWindow();display.firstPage();
  do{
    display.fillScreen(GxEPD_WHITE);display.setTextWrap(false);drawHeader(display,ti,W);
    char ts[6];snprintf(ts,6,"%02d:%02d",ti.tm_hour,ti.tm_min);
    display.setFont(nullptr);display.setTextSize(5);display.setTextColor(GxEPD_BLACK);
    display.setCursor(W/2-75,H/2-30);display.print(ts);
    const char*gg[]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
    const char*mm[]={"January","February","March","April","May","June","July","August","September","October","November","December"};
    char ds[40];snprintf(ds,40,"%s %d %s %d",gg[ti.tm_wday],ti.tm_mday,mm[ti.tm_mon],ti.tm_year+1900);
    display.setTextSize(1);display.setCursor(W/2-strlen(ds)*3,H/2+30);display.print(ds);
    if(ac>0){char tc[24];snprintf(tc,24,"%d active tasks",ac);display.setCursor(W/2-strlen(tc)*3,H/2+50);display.print(tc);}
    drawFooter(display,W,H,ac);
  }while(display.nextPage());
}

// ── Status ───────────────────────────────────────────────────────────────────
template<typename D>
void renderStatus(D& display, const struct tm& ti) {
  const int W=400,H=300;
  readTasks();int total=0,done=0;
  for(JsonObject t:taskArray()){total++;if(t["done"].as<bool>())done++;}
  int ac=total-done;unsigned long up=millis()/1000;
  display.setFullWindow();display.firstPage();
  do{
    display.fillScreen(GxEPD_WHITE);display.setTextWrap(false);drawHeader(display,ti,W);
    display.drawFastHLine(0,25,W,GxEPD_BLACK);display.drawFastHLine(0,27,W,GxEPD_BLACK);
    display.setFont(nullptr);display.setTextSize(2);display.setTextColor(GxEPD_BLACK);
    int y=44;const int lh=26;char buf[40];
    display.setCursor(10,y);display.print("WIFI");display.setCursor(120,y);display.print(WiFi.SSID().substring(0,16));y+=lh;
    display.setCursor(10,y);display.print("IP");display.setCursor(120,y);display.print(WiFi.localIP().toString());y+=lh;
    snprintf(buf,40,"%d dBm",(int)WiFi.RSSI());display.setCursor(10,y);display.print("RSSI");display.setCursor(120,y);display.print(buf);y+=lh;
    snprintf(buf,40,"%u KB",ESP.getFreeHeap()/1024);display.setCursor(10,y);display.print("HEAP");display.setCursor(120,y);display.print(buf);y+=lh;
    snprintf(buf,40,"%luh %lum",(unsigned long)(up/3600),(unsigned long)((up%3600)/60));display.setCursor(10,y);display.print("UPTIME");display.setCursor(120,y);display.print(buf);y+=lh;
    snprintf(buf,40,"%d / %d",ac,total);display.setCursor(10,y);display.print("TASKS");display.setCursor(120,y);display.print(buf);y+=lh;
    const char*sn[]={"Always On","5 min","15 min","30 min"};display.setCursor(10,y);display.print("SLEEP");display.setCursor(120,y);display.print(sn[cfg.sleepMode]);y+=lh;
    display.setCursor(10,y);display.print("FW");display.setCursor(120,y);display.print("v" FW_VERSION);
    drawFooter(display,W,H,ac);
  }while(display.nextPage());
}

// ── Dispatcher ───────────────────────────────────────────────────────────────
template<typename D>
void renderDisplay(D& display, const struct tm& ti) {
  int pg=cfg.currentPage;readTasks();int ac=0;
  for(JsonObject t:taskArray())if(!t["done"].as<bool>())ac++;
  int tp=taskPagesNeeded(ac);
  if(pg<TASK_PAGES){if(pg>=tp){cfg.currentPage=0;pg=0;}renderTaskPage(display,ti,pg);}
  else{int ci=pg-TASK_PAGES;if(ci>=CUSTOM_PAGES){cfg.currentPage=0;renderTaskPage(display,ti,0);return;}
    switch(cfg.customPages[ci]){case PAGE_FOCUS:renderFocus(display,ti);break;case PAGE_CLOCK:renderClock(display,ti);break;case PAGE_STATUS:renderStatus(display,ti);break;default:renderTaskPage(display,ti,0);break;}}
  Serial.printf("[EPD] pg=%d heap=%u\n",pg,ESP.getFreeHeap());
}
