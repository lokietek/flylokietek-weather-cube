// Kod powstal przy pomocy AI (Muse); testy na sprzecie: FlyLokietek.
// FlyLokietek Weather Cube v1.9.0-test - HG Smart Weather Clock (ESP-12F)
// Display: ST7789 240x240, CLK=GPIO14 MOSI=GPIO13 DC=GPIO0 RST=GPIO2
//          CS tied to GND -> SPI mode 3, backlight GPIO5 active LOW.
// Data: OpenWeatherMap (current + 5-day forecast), key entered in portal.
// Setup: AP "FlyLokietek-Weather" -> http://192.168.4.1
// OTA:   http://<device-ip>/update   HA REST: http://<device-ip>/api
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>
#include <WiFiClientSecure.h>
#include <ESP8266HTTPClient.h>
#include <EEPROM.h>
#include <SPI.h>
#include <time.h>
#include <math.h>
#include "glcdfont.h"
#include "btclogo.h"
#include "logos.h"
#include "icons.h"
#include "avatar.h"
#include "moon.h"
#define FW_VERSION "v1.9.0-test"

#define PIN_DC 0
#define PIN_RST 2
#define PIN_BL 5
#define PIN_BUZZER 12
#define PIN_WS2812 4
#define PIN_BUTTON 16
#define WS2812_COUNT 8

// ---------- display ----------
static void cmd(uint8_t c){digitalWrite(PIN_DC,LOW);SPI.transfer(c);}
static void dat(uint8_t d){digitalWrite(PIN_DC,HIGH);SPI.transfer(d);}
static void dat16(uint16_t d){dat(d>>8);dat(d&0xFF);}
static void tftInit(){
  pinMode(PIN_DC,OUTPUT);pinMode(PIN_RST,OUTPUT);pinMode(PIN_BL,OUTPUT);
  digitalWrite(PIN_BL,HIGH);
  SPI.begin();
  SPI.beginTransaction(SPISettings(40000000,MSBFIRST,SPI_MODE3));
  digitalWrite(PIN_RST,HIGH);delay(10);
  digitalWrite(PIN_RST,LOW);delay(20);
  digitalWrite(PIN_RST,HIGH);delay(120);
  cmd(0x01);delay(150);
  cmd(0x11);delay(120);
  cmd(0x3A);dat(0x55);
  cmd(0x36);dat(0x00);
  cmd(0x21);
  cmd(0x13);
  cmd(0x29);delay(20);
  analogWrite(PIN_BL,0);
}
static uint16_t curBg=0x0000;
static bool hcMode=false;
static uint16_t hcCol=0xFFFF;
static const uint16_t hcPalette[6]={0xFFFF,0x07E0,0x001F,0xF800,0x07FF,0xFFE0};
// bialy, zielony, niebieski, czerwony, cyjan, zolty
static void fillRect(int x,int y,int w,int h,uint16_t col){
  if(hcMode){
    if(col==0x2104)col=0x0000;
    else if(col!=0x0000)col=hcCol;
  }
  if(x<0){w+=x;x=0;} if(y<0){h+=y;y=0;}
  if(x+w>240)w=240-x; if(y+h>240)h=240-y;
  if(w<=0||h<=0)return;
  cmd(0x2A);dat16(x);dat16(x+w-1);
  cmd(0x2B);dat16(y);dat16(y+h-1);
  cmd(0x2C);digitalWrite(PIN_DC,HIGH);
  static uint8_t buf[512];
  for(int i=0;i<256;i++){buf[2*i]=col>>8;buf[2*i+1]=col&0xFF;}
  long total=(long)w*h;
  while(total>0){
    int chunk=total>256?256:(int)total;
    SPI.writeBytes(buf,chunk*2);
    total-=chunk;
  }
}
static void fillCircle(int cx,int cy,int r,uint16_t col){
  for(int y=-r;y<=r;y++){int w=sqrt(r*r-y*y);fillRect(cx-w,cy+y,2*w+1,1,col);}
}
static void drawLine(int x0,int y0,int x1,int y1,uint16_t col,int th=2){
  int steps=max(abs(x1-x0),abs(y1-y0)); if(!steps)steps=1;
  for(int i=0;i<=steps;i++)
    fillRect(x0+(x1-x0)*i/steps-th/2,y0+(y1-y0)*i/steps-th/2,th,th,col);
}
#define C_BLACK 0x0000
#define C_WHITE 0xFFFF
#define C_RED   0xF800
#define C_GREEN 0x07E0
#define C_BLUE  0x001F
#define C_CYAN  0x07FF
#define C_YELLOW 0xFFE0
#define C_ORANGE 0xFD20
#define C_GRAY  0x8410
#define C_LGRAY 0xC618
#define C_DARK  0x2104
#define C_NAVY  0x000F
#define C_GRAPHITE 0x18A2
#define C_AMBER_BG 0x10A1
#define C_AMBER 0xFD20

static void drawChar(int x,int y,char ch,uint16_t col,int scale){
  if(hcMode&&col!=0x0000)col=hcCol;
  if(ch<32||ch>127)ch='?';
  int w=5*scale,h=8*scale;
  if(x<0||y<0||x+w>240||y+h>240){ // fallback for clipped text
    for(int i=0;i<5;i++){
      uint8_t line=pgm_read_byte(&glcd_font[ch*5+i]);
      for(int j=0;j<8;j++) if(line&(1<<j))
        fillRect(x+i*scale,y+j*scale,scale,scale,col);
    }
    return;
  }
  cmd(0x2A);dat16(x);dat16(x+w-1);
  cmd(0x2B);dat16(y);dat16(y+h-1);
  cmd(0x2C);digitalWrite(PIN_DC,HIGH);
  static uint8_t buf[512];
  int n=0;
  for(int j=0;j<8;j++){
    for(int sy=0;sy<scale;sy++){
      for(int i=0;i<5;i++){
        uint8_t line=pgm_read_byte(&glcd_font[ch*5+i]);
        uint16_t bgc=hcMode?(col==0x0000?hcCol:0x0000):curBg;
        uint16_t c=(line&(1<<j))?col:bgc;
        for(int sx=0;sx<scale;sx++){
          buf[n++]=c>>8;buf[n++]=c&0xFF;
          if(n>=512){SPI.writeBytes(buf,n);n=0;}
        }
      }
    }
  }
  if(n)SPI.writeBytes(buf,n);
}
static int textW(const char*s,int scale){
  int n=0;for(;*s;s++)if(((uint8_t)*s&0xC0)!=0x80)n++;
  return n*6*scale-scale;
}
// Polish diacritics: base letter + overlay (acute/dot/ogonek/stroke)
static void drawPolish(int x,int y,uint16_t cp,uint16_t col,int scale){
  char base='?';int dia=0; // 1=acute 2=dot 3=ogonek 4=stroke
  switch(cp){
    case 0x0104:base='A';dia=3;break; case 0x0105:base='a';dia=3;break;
    case 0x0106:base='C';dia=1;break; case 0x0107:base='c';dia=1;break;
    case 0x0118:base='E';dia=3;break; case 0x0119:base='e';dia=3;break;
    case 0x0141:base='L';dia=4;break; case 0x0142:base='l';dia=4;break;
    case 0x0143:base='N';dia=1;break; case 0x0144:base='n';dia=1;break;
    case 0x00D3:base='O';dia=1;break; case 0x00F3:base='o';dia=1;break;
    case 0x015A:base='S';dia=1;break; case 0x015B:base='s';dia=1;break;
    case 0x0179:base='Z';dia=1;break; case 0x017A:base='z';dia=1;break;
    case 0x017B:base='Z';dia=2;break; case 0x017C:base='z';dia=2;break;
  }
  drawChar(x,y,base,col,scale);
  if(dia==1){ // acute above
    fillRect(x+3*scale,y-scale,scale,scale,col);
    fillRect(x+4*scale,y-2*scale,scale,scale,col);
  }else if(dia==2){ // dot above
    fillRect(x+2*scale,y-2*scale,scale,scale,col);
  }else if(dia==3){ // ogonek below right
    fillRect(x+3*scale,y+8*scale,scale,scale,col);
    fillRect(x+4*scale,y+9*scale,scale,scale,col);
  }else if(dia==4){ // stroke through L
    drawLine(x,y+5*scale,x+4*scale,y+3*scale,col,scale);
  }
}
static void drawText(int x,int y,const char*s,uint16_t col,int scale){
  while(*s){
    uint8_t c=(uint8_t)*s;
    if(c<0x80){drawChar(x,y,c,col,scale);s++;}
    else if((c&0xE0)==0xC0&&s[1]){
      uint16_t cp=((c&0x1F)<<6)|((uint8_t)s[1]&0x3F);
      drawPolish(x,y,cp,col,scale);s+=2;
    }else s++;
    x+=6*scale;
  }
}
static void drawCenter(int y,const char*s,uint16_t col,int scale){
  drawText((240-textW(s,scale))/2,y,s,col,scale);
}

// ---------- weather icons (cx,cy center, r ~ radius) ----------
static void iconSun(int cx,int cy,int r){

  for(int a=0;a<12;a++){
    float t=a*PI/6;
    drawLine(cx+cos(t)*(r+3),cy+sin(t)*(r+3),cx+cos(t)*(r+11),cy+sin(t)*(r+11),0xFFE0,4);
  }
  fillCircle(cx,cy,r,0xFFE0);          // bright yellow
  fillCircle(cx,cy,r*3/4,0xFFF3);      // pale core

}
static void iconSunset(int cx,int cy,int r){

  int horizon=cy+r/3;
  for(int y=-r;y<=r;y++){
    if(cy+y>horizon)break;
    int w=(int)sqrt((double)(r*r-y*y));
    for(int x=-w;x<=w;x++){
      double d=sqrt((double)(x*x+y*y))/r;
      int g=(int)(200-140*d);                       // orange, darker at edge
      int n=((x*73+y*149)&31)-16;                  // granulation texture
      g+=n; if(g<40)g=40; if(g>255)g=255;
      uint16_t c=(31<<11)|((g>>2)<<5)|2;
      fillRect(cx+x,cy+y,1,1,c);
    }
  }
  fillRect(cx-r-8,horizon,2*r+17,3,0xFD20);         // horizon line

}
static void iconCloud(int cx,int cy,int r,uint16_t col){
  fillCircle(cx-r/2,cy,r*2/3,col);
  fillCircle(cx+r/3,cy-r/3,r*3/4,col);
  fillRect(cx-r,cy,2*r,r*2/3,col);
  fillCircle(cx-r*2/3,cy+r*2/3,r/3,col);
  fillCircle(cx,cy+r*2/3,r/3,col);
  fillCircle(cx+r*2/3,cy+r*2/3,r/3,col);
}
static void iconMoonPhase(int cx,int cy,int r,double age){ // age 0..29.53
  bool saveHc=hcMode;hcMode=false; // grayscale texture allowed in HC
  double phase=age/29.53058867;            // 0=new, 0.5=full
  double k=cos(2*PI*phase);                // terminator position
  for(int y=-r;y<=r;y++){
    int w=(int)sqrt((double)(r*r-y*y));
    int xEdge=(int)(k*w);
    for(int x=-w;x<=w;x++){
      bool lit = phase<0.5 ? (x>=xEdge) : (x<=-xEdge);
      int px=(x+r)*63/(2*r), py=(y+r)*63/(2*r);
      int v=pgm_read_byte(&moonPhoto[py*64+px]);
      if(!lit)v=v/8; // dark side barely visible
      uint16_t c;
      if(saveHc){ // tint texture with HC color, keep luminance
        int r5=((hcCol>>11)&31)*v/255, g6=((hcCol>>5)&63)*v/255, b5=(hcCol&31)*v/255;
        c=(r5<<11)|(g6<<5)|b5;
      }else c=((v>>3)<<11)|((v>>2)<<5)|(v>>3);
      fillRect(cx+x,cy+y,1,1,c);
    }
  }

  hcMode=saveHc;
}
static void drawMaskIcon(const uint8_t*bmp,int cx,int cy,uint16_t col){
  for(int y=0;y<72;y++){
    int x=0;
    while(x<72){
      bool on=(pgm_read_byte(&bmp[y*9+x/8])>>(7-x%8))&1;
      int x0=x;
      while(x<72&&(((pgm_read_byte(&bmp[y*9+x/8])>>(7-x%8))&1)==on))x++;
      if(on)fillRect(cx-36+x0,cy-36+y,x-x0,1,col);
    }
  }
}
static void drawIcon(const String&icon,int cx,int cy,int r,double moonAge){
  (void)r;(void)moonAge;
  String c=icon.length()>=2?icon.substring(0,2):"01";
  bool night=icon.length()>=3&&icon[2]=='n';
  const uint8_t*bmp=icon_sun;uint16_t col=C_YELLOW;
  if(c=="01"){bmp=night?icon_mooncloud:icon_sun;col=night?C_WHITE:C_YELLOW;}
  else if(c=="02"){bmp=night?icon_mooncloud:icon_suncloud;col=C_WHITE;}
  else if(c=="03"||c=="04"){bmp=icon_cloud;col=C_WHITE;}
  else if(c=="09"){bmp=night?icon_rainmoon:icon_rain;col=0x87FF;}
  else if(c=="10"){bmp=night?icon_rainmoon:icon_rainsun;col=0x87FF;}
  else if(c=="11"){bmp=night?icon_stormmoon:icon_storm;col=C_YELLOW;}
  else if(c=="13"){bmp=icon_snow;col=C_WHITE;}
  else if(c=="50"){bmp=icon_wind;col=C_GRAY;}
  drawMaskIcon(bmp,cx,cy,col);
}

// ---------- config ----------
struct Config{char ssid[33];char pass[65];uint32_t magic;char city[41];char owmKey[41];uint8_t ledBright;uint8_t alarmH;uint8_t alarmM;uint8_t alarmOn;uint8_t snoozeMin;uint8_t blBright;uint8_t themeMode;uint8_t nightStartH;uint8_t nightStartM;uint8_t nightEndH;uint8_t nightEndM;uint8_t blNight;uint8_t bgDay;uint8_t bgNight;uint8_t highContrast;uint8_t hcColor;uint8_t btcOn;uint8_t ledNight;uint8_t detailedFc;uint8_t extraNight;uint8_t noRotateWx;uint8_t noRotateCrypto;uint8_t noButton;uint8_t optWind;uint8_t optGust;uint8_t limWind;uint8_t limGust;uint8_t maxWind;uint8_t maxGust;};
static Config cfg;
static ESP8266WebServer server(80);
static ESP8266HTTPUpdateServer updater;
static bool apMode=false;

static bool sane(const char*s,int n){
  if(!s[0])return false;
  for(int i=0;i<n&&s[i];i++) if(s[i]<32||s[i]>126)return false;
  return true;
}
static void saveCfg(){
  cfg.magic=0xF10C1E7;
  EEPROM.begin(512);EEPROM.put(0,cfg);EEPROM.commit();
}
static bool loadCfg(){
  EEPROM.begin(512);EEPROM.get(0,cfg);
  { // city may contain UTF-8 Polish chars: check printable/UTF-8 only
    bool ok=cfg.city[0]!=0;
    for(int i=0;i<40&&cfg.city[i];i++){
      uint8_t c=cfg.city[i];
      if(c<32||c==127)ok=false;
    }
    if(!ok)strcpy(cfg.city,"Koszalin,PL");
  }
  if(!sane(cfg.owmKey,40))cfg.owmKey[0]=0;
  if(cfg.ledBright>100)cfg.ledBright=70;
  if(cfg.alarmH>23)cfg.alarmH=7;
  if(cfg.alarmM>59)cfg.alarmM=0;
  if(cfg.alarmOn>1)cfg.alarmOn=0;
  if(cfg.snoozeMin>60)cfg.snoozeMin=10; // 0 = no snooze function
  if(cfg.blBright<5||cfg.blBright>100)cfg.blBright=100;
  if(cfg.themeMode>1)cfg.themeMode=0;
  if(cfg.nightStartH>23){cfg.nightStartH=23;cfg.nightStartM=0;}
  if(cfg.nightStartM>59)cfg.nightStartM=0;
  if(cfg.nightEndH>23){cfg.nightEndH=6;cfg.nightEndM=0;}
  if(cfg.nightEndM>59)cfg.nightEndM=0;
  if(cfg.blNight<1||cfg.blNight>100)cfg.blNight=15;
  if(cfg.bgDay>6)cfg.bgDay=0;
  if(cfg.bgNight>6)cfg.bgNight=2;
  if(cfg.highContrast>1)cfg.highContrast=0;
  if(cfg.hcColor>5)cfg.hcColor=0;
  if(cfg.btcOn>1)cfg.btcOn=0;
  if(cfg.ledNight>1)cfg.ledNight=0;
  if(cfg.detailedFc>1)cfg.detailedFc=0;
  if(cfg.extraNight>1)cfg.extraNight=0;
  if(cfg.noRotateWx>1)cfg.noRotateWx=0;
  if(cfg.noRotateCrypto>1)cfg.noRotateCrypto=0;
  if(cfg.noButton>1)cfg.noButton=0;
  if(cfg.optWind<5||cfg.optWind>150)cfg.optWind=30;
  if(cfg.optGust<5||cfg.optGust>200)cfg.optGust=60;
  if(cfg.limWind<5||cfg.limWind>150)cfg.limWind=45;
  if(cfg.limGust<5||cfg.limGust>200)cfg.limGust=90;
  if(cfg.maxWind<5||cfg.maxWind>150)cfg.maxWind=60;
  if(cfg.maxGust<5||cfg.maxGust>200)cfg.maxGust=120;
  hcMode=cfg.highContrast;hcCol=hcPalette[cfg.hcColor];
  return cfg.magic==0xF10C1E7&&cfg.ssid[0];
}
static String hcOptions(uint8_t sel){
  const char*names[6]={"bialy","zielony","niebieski","czerwony","cyjan","zolty"};
  String o="";
  for(int i=0;i<6;i++)
    o+="<option value="+String(i)+(i==sel?" selected":"")+">"+names[i]+"</option>";
  return o;
}
static String bgOptions(uint8_t sel){
  const char*names[7]={"grafitowe","czarne","bursztyn ciemny","bursztyn jasny","zielone","teal","granatowe"};
  String o="";
  for(int i=0;i<7;i++)
    o+="<option value="+String(i)+(i==sel?" selected":"")+">"+names[i]+"</option>";
  return o;
}
static void handleRoot(){
  String h="<html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>FlyLokietek Weather Cube</title><style>"
    "body{font-family:sans-serif;background:#111;color:#eee;text-align:center;margin:10px;line-height:1.35}"
    "form{max-width:420px;margin:0 auto}"
    "input:not([type=checkbox]):not([type=submit]),select{width:72%;font-size:18px;padding:8px;box-sizing:border-box}"
    "input[type=range]{width:72%}"
    "input[type=time]{width:28%!important}input[type=number]{width:30%!important}"
    "label{display:block;text-align:left;margin:2px 8%}"
    "input[type=checkbox]{width:22px;height:22px;vertical-align:middle}"
    "</style></head><body>"
    "<h2>FlyLokietek Weather Cube</h2><form method=POST action=/save accept-charset=UTF-8>"
    "Wi-Fi SSID<br><input name=ssid value='"+String(cfg.ssid)+"'><br>"
    "Haslo Wi-Fi<br><input name=pass type=password><br>"
    "Miasto (np. Koszalin,PL)<br><input name=city value='"+String(cfg.city)+"'><br>"
    "OpenWeatherMap API key<br><input name=key value='"+String(cfg.owmKey)+"'><br>"
    "Jasnosc LED WS2812: <span id=bv>"+String(cfg.ledBright)+"</span>%<br>"
    "<input type=range name=bright min=0 max=100 value='"+String(cfg.ledBright)+"' oninput='bv.textContent=this.value' onchange='fetch(\"/brightness?value=\"+this.value)'><br>"
    "Jasnosc podswietlenia w dzien: <span id=blv>"+String(cfg.blBright)+"</span>%<br>"
    "<input type=range name=blbright min=5 max=100 value='"+String(cfg.blBright)+"' oninput='blv.textContent=this.value' onchange='fetch(\"/backlight?value=\"+this.value)'><br>"
    "Jasnosc podswietlenia w nocy: <span id=blnv>"+String(cfg.blNight)+"</span>%<br>"
    "<input type=range name=blnight min=1 max=100 value='"+String(cfg.blNight)+"' oninput='blnv.textContent=this.value' onchange='fetch(\"/backlight?night=\"+this.value)'><br>"
    "Budzik <label style='display:inline;margin:0'><input type=checkbox name=alarmOn value=1"+String(cfg.alarmOn?" checked":"")+"> wlaczony</label><br><input type=time name=alarm value='"+String(cfg.alarmH<10?"0":"")+String(cfg.alarmH)+":"+String(cfg.alarmM<10?"0":"")+String(cfg.alarmM)+"'> "
    "<br>"
    "Drzemka (przycisk GPIO16) [min]<br><input type=number name=snooze min=0 max=60 value='"+String(cfg.snoozeMin)+"'><br>"
    "<label><input type=checkbox name=highContrast value=1"+String(cfg.highContrast?" checked":"")+"> wysoki kontrast (czarne tlo)</label><br>"
    "Kolor wysokiego kontrastu: <select name=hcColor>"+hcOptions(cfg.hcColor)+"</select><br>"
    "<label><input type=checkbox name=ledNight value=1"+String(cfg.ledNight?" checked":"")+"> LED werdyktu dziala w trybie nocnym</label><br>"
    "<label><input type=checkbox name=detailedFc value=1"+String(cfg.detailedFc?" checked":"")+"> szczegolowa prognoza na jutro (wykres wiatru)</label><br>"
    "<label><input type=checkbox name=extraNight value=1"+String(cfg.extraNight?" checked":"")+"> tryb extra nocny (tylko zegar w nocy)</label><br>"
    "<label><input type=checkbox name=rotateWx value=1"+String(cfg.noRotateWx?"":" checked")+"> przewijaj ekrany pogodowe</label><br>"
    "<label><input type=checkbox name=rotateCrypto value=1"+String(cfg.noRotateCrypto?"":" checked")+"> przewijaj ekrany trybu krypto info</label><br>"
    "<label><input type=checkbox name=buttonOn value=1"+String(cfg.noButton?"":" checked")+"> przycisk GPIO16 podlaczony</label><br>"
    "Sterowanie z WWW: <a href=/press>klik</a> | <a href=/mode>pogoda/krypto</a> | <a href=/logo>logo</a><br>"
    "Tryb nocny: <select name=themeMode>"
    "<option value=0"+String(cfg.themeMode==0?" selected":"")+">wg godzin</option>"
    "<option value=1"+String(cfg.themeMode==1?" selected":"")+">wg wschodu/zachodu slonca</option></select><br>"
    "Noc od <input type=time name=nightStart value='"+String(cfg.nightStartH<10?"0":"")+String(cfg.nightStartH)+":"+String(cfg.nightStartM<10?"0":"")+String(cfg.nightStartM)+"'> "
    "do <input type=time name=nightEnd value='"+String(cfg.nightEndH<10?"0":"")+String(cfg.nightEndH)+":"+String(cfg.nightEndM<10?"0":"")+String(cfg.nightEndM)+"'><br>"
    "Wiatr optymalny [m/s] staly / porywy<br>"
    "<input type=number step=0.1 min=0.5 max=15 name=optWind value='"+String(cfg.optWind/10.0,1)+"'> "
    "<input type=number step=0.1 min=0.5 max=20 name=optGust value='"+String(cfg.optGust/10.0,1)+"'><br>"
    "Wiatr graniczny [m/s] staly / porywy<br>"
    "<input type=number step=0.1 min=0.5 max=15 name=limWind value='"+String(cfg.limWind/10.0,1)+"'> "
    "<input type=number step=0.1 min=0.5 max=20 name=limGust value='"+String(cfg.limGust/10.0,1)+"'><br>"
    "Wiatr max [m/s] staly / porywy<br>"
    "<input type=number step=0.1 min=0.5 max=15 name=maxWind value='"+String(cfg.maxWind/10.0,1)+"'> "
    "<input type=number step=0.1 min=0.5 max=20 name=maxGust value='"+String(cfg.maxGust/10.0,1)+"'><br>"
    "<input type=submit value='Zapisz i restartuj' style='font-size:22px;padding:16px 40px'></form>"
    "<p><a style='color:#6cf' href=/update>Aktualizacja firmware (OTA)</a> | "
    "<a style='color:#6cf' href=/api>Dane JSON (Home Assistant)</a></p>"
    "<p style='color:#888;font-size:14px'>FlyLokietek Weather Cube " FW_VERSION "<br>"
    "Kod powstal przy pomocy AI (Muse); testy na sprzecie i decyzje projektowe: FlyLokietek</p></body></html>";
  server.send(200,"text/html",h);
}

// Polish diacritics + HTML entities -> ASCII (OWM query + display font)
static String normalizeCity(String v){
  struct{const char*from;char to;} map[]={
    {"&#261;",'a'},{"&#263;",'c'},{"&#281;",'e'},{"&#322;",'l'},{"&#324;",'n'},
    {"&#243;",'o'},{"&#347;",'s'},{"&#378;",'z'},{"&#380;",'z'},
    {"&#260;",'A'},{"&#262;",'C'},{"&#280;",'E'},{"&#321;",'L'},{"&#323;",'N'},
    {"&#211;",'O'},{"&#346;",'S'},{"&#377;",'Z'},{"&#379;",'Z'}};
  for(auto&m:map)v.replace(m.from,String(m.to));
  // UTF-8 two-byte sequences C4/C5/C3 xx
  String out="";
  for(unsigned i=0;i<v.length();i++){
    uint8_t c=v[i];
    if((c==0xC4||c==0xC5||c==0xC3)&&i+1<v.length()){
      uint8_t d=v[i+1]; char r=0;
      if(c==0xC4){ if(d==0x85)r='a'; else if(d==0x87)r='c'; else if(d==0x99)r='e';
                   else if(d==0x84)r='A'; else if(d==0x86)r='C'; else if(d==0x98)r='E'; }
      if(c==0xC5){ if(d==0x82)r='l'; else if(d==0x84)r='n'; else if(d==0x9B)r='s';
                   else if(d==0xBA)r='z'; else if(d==0xBC)r='z';
                   else if(d==0x81)r='L'; else if(d==0x83)r='N'; else if(d==0x9A)r='S';
                   else if(d==0xB9)r='Z'; else if(d==0xBB)r='Z'; }
      if(c==0xC3){ if(d==0xB3)r='o'; else if(d==0x93)r='O'; }
      if(r){out+=r;i++;continue;}
    }
    if(c<128)out+=(char)c;
  }
  return out;
}
static String decodeEntities(String v){
  // repair mojibake (UTF-8 read as Latin-1 and re-encoded)
  v.replace("\xC3\x85\xC2\x82","\xC5\x82"); // Å‚ -> ł
  v.replace("\xC3\x85\xC2\x81","\xC5\x81"); // Å -> Ł
  v.replace("\xC3\x84\xC2\x85","\xC4\x85");
  v.replace("\xC3\x84\xC2\x87","\xC4\x87");
  v.replace("\xC3\x84\xC2\x99","\xC4\x99");
  v.replace("\xC3\x85\xC2\x84","\xC5\x84");
  v.replace("\xC3\x83\xC2\xB3","\xC3\xB3");
  v.replace("\xC3\x85\xC2\x9B","\xC5\x9B");
  v.replace("\xC3\x85\xC2\xBA","\xC5\xBA");
  v.replace("\xC3\x85\xC2\xBC","\xC5\xBC");
  struct{const char*from;const char*to;} map[]={
    {"&#261;","\xC4\x85"},{"&#263;","\xC4\x87"},{"&#281;","\xC4\x99"},
    {"&#322;","\xC5\x82"},{"&#324;","\xC5\x84"},{"&#243;","\xC3\xB3"},
    {"&#347;","\xC5\x9B"},{"&#378;","\xC5\xBA"},{"&#380;","\xC5\xBC"},
    {"&#260;","\xC4\x84"},{"&#262;","\xC4\x86"},{"&#280;","\xC4\x98"},
    {"&#321;","\xC5\x81"},{"&#323;","\xC5\x83"},{"&#211;","\xC3\x93"},
    {"&#346;","\xC5\x9A"},{"&#377;","\xC5\xB9"},{"&#379;","\xC5\xBB"}};
  for(auto&m:map)v.replace(m.from,m.to);
  return v;
}
static void handleSave(){
  strncpy(cfg.ssid,server.arg("ssid").c_str(),32);cfg.ssid[32]=0;
  if(server.arg("pass").length()){strncpy(cfg.pass,server.arg("pass").c_str(),64);cfg.pass[64]=0;}
  String city=decodeEntities(server.arg("city"));city.trim();
  if(city.length()){strncpy(cfg.city,city.c_str(),40);cfg.city[40]=0;}
  String key=server.arg("key");key.trim();
  strncpy(cfg.owmKey,key.c_str(),40);cfg.owmKey[40]=0;
  cfg.ledBright=constrain(server.arg("bright").toInt(),0,100);
  String al=server.arg("alarm");
  if(al.length()>=5){cfg.alarmH=al.substring(0,2).toInt();cfg.alarmM=al.substring(3,5).toInt();}
  cfg.alarmOn=server.hasArg("alarmOn")?1:0;
  cfg.snoozeMin=constrain(server.arg("snooze").toInt(),0,60);
  cfg.blBright=constrain(server.arg("blbright").toInt(),5,100);
  cfg.blNight=constrain(server.arg("blnight").toInt(),1,100);
  cfg.highContrast=server.hasArg("highContrast")?1:0;
  cfg.hcColor=constrain(server.arg("hcColor").toInt(),0,5);
  cfg.ledNight=server.hasArg("ledNight")?1:0;
  cfg.detailedFc=server.hasArg("detailedFc")?1:0;
  cfg.extraNight=server.hasArg("extraNight")?1:0;
  cfg.noRotateWx=server.hasArg("rotateWx")?0:1;
  cfg.noRotateCrypto=server.hasArg("rotateCrypto")?0:1;
  cfg.noButton=server.hasArg("buttonOn")?0:1;
  cfg.optWind=constrain((int)(server.arg("optWind").toFloat()*10+0.5),5,150);
  cfg.optGust=constrain((int)(server.arg("optGust").toFloat()*10+0.5),5,200);
  cfg.limWind=constrain((int)(server.arg("limWind").toFloat()*10+0.5),5,150);
  cfg.limGust=constrain((int)(server.arg("limGust").toFloat()*10+0.5),5,200);
  cfg.maxWind=constrain((int)(server.arg("maxWind").toFloat()*10+0.5),5,150);
  cfg.maxGust=constrain((int)(server.arg("maxGust").toFloat()*10+0.5),5,200);
  hcMode=cfg.highContrast;hcCol=hcPalette[cfg.hcColor];
  cfg.themeMode=server.arg("themeMode").toInt()?1:0;
  String ns=server.arg("nightStart"),ne=server.arg("nightEnd");
  if(ns.length()>=5){cfg.nightStartH=ns.substring(0,2).toInt();cfg.nightStartM=ns.substring(3,5).toInt();}
  if(ne.length()>=5){cfg.nightEndH=ne.substring(0,2).toInt();cfg.nightEndM=ne.substring(3,5).toInt();}
  saveCfg();
  server.send(200,"text/html","<html><body style='font-family:sans-serif;background:#111;color:#eee;text-align:center'><h2>Zapisano. Restart...</h2></body></html>");
  delay(500);ESP.restart();
}

// ---------- weather data ----------
struct Weather{
  bool ok=false;
  float temp=0,feels=0,wind=0,gust=-1;
  int windDeg=0,clouds=0,humidity=0,pressure=0;
  String icon="01d",desc="";
  long sunrise=0,sunset=0;
  // tomorrow forecast (midday)
  bool fcOk=false; float fcTemp=0,fcWind=0,fcGust=-1,fcPop=0; int fcDeg=0,fcClouds=0;
  String fcIcon="01d";
  float fcMin=99,fcMax=-99;
  float hourWind[8]={0};float hourGust[8]={0};int hourLabel[8]={0};int hourCount=0;
};
static Weather wx;
static String lastErr="";
static unsigned long lastFetch=0;

static double moonAge(){
  // days since known new moon 2000-01-06 18:14 UTC
  double days=(time(nullptr)-947182440.0)/86400.0;
  double age=fmod(days,29.53058867);
  return age<0?age+29.53058867:age;
}
static float jsonNum(const String&s,const char*key,int from=0){
  int i=s.indexOf(String("\"")+key+"\":",from);
  if(i<0)return NAN;
  String v=s.substring(i+strlen(key)+3);
  if(v.startsWith("\""))v=v.substring(1);
  return v.toFloat();
}
static String jsonStr(const String&s,const char*key,int from=0){
  int i=s.indexOf(String("\"")+key+"\":\"",from);
  if(i<0)return "";
  int a=i+strlen(key)+4, b=s.indexOf('"',a);
  return b>a?s.substring(a,b):"";
}
static String httpGet(const String&url){
  WiFiClientSecure client;client.setInsecure();client.setBufferSizes(4096,1024);
  HTTPClient http;
  if(!http.begin(client,url)){lastErr="begin";return "";}
  http.setTimeout(15000);
  int code=http.GET();
  if(code!=200){lastErr="OWM HTTP "+String(code);http.end();return "";}
  String body=http.getString();
  http.end();
  return body;
}
static String urlEncode(const char*s){
  String out="";
  for(;*s;s++){
    if(isalnum(*s)||*s==','||*s=='-'||*s=='_'||*s=='.')out+=*s;
    else{char b[4];snprintf(b,4,"%%%02X",(uint8_t)*s);out+=b;}
  }
  return out;
}
static void fetchWeather(){
  if(!cfg.owmKey[0]){lastErr="brak klucza OWM - ustaw w portalu";return;}
  String base="https://api.openweathermap.org/data/2.5/";
  String q="?q="+urlEncode(normalizeCity(cfg.city).c_str())+"&units=metric&lang=pl&appid="+cfg.owmKey;
  String cur=httpGet(base+"weather"+q);
  if(cur.length()){
    wx.temp=jsonNum(cur,"temp"); wx.feels=jsonNum(cur,"feels_like");
    wx.humidity=(int)jsonNum(cur,"humidity");
    wx.pressure=(int)jsonNum(cur,"pressure");
    wx.wind=jsonNum(cur,"speed"); wx.gust=jsonNum(cur,"gust");
    wx.windDeg=(int)jsonNum(cur,"deg");
    int ci=cur.indexOf("\"clouds\"");
    wx.clouds=(int)jsonNum(cur,"all",ci<0?0:ci);
    wx.icon=jsonStr(cur,"icon"); wx.desc=jsonStr(cur,"description");
    wx.sunrise=(long)jsonNum(cur,"sunrise");
    wx.sunset=(long)jsonNum(cur,"sunset");
    wx.ok=!isnan(wx.temp);
    if(wx.ok)lastErr="";
  }
  String fc=httpGet(base+"forecast"+q+"&cnt=16");
  if(fc.length()){
    // tomorrow: entries with local date = today+1; take ~12:00 entry, min/max of day
    time_t now=time(nullptr);
    struct tm lt; localtime_r(&now,&lt);
    int tomorrowYday=(lt.tm_yday+1)%366;
    wx.fcMin=99;wx.fcMax=-99;wx.fcOk=false;wx.hourCount=0;
    int pos=0; float bestDiff=99;
    while(true){
      int i=fc.indexOf("\"dt\":",pos); if(i<0)break;
      long dt=fc.substring(i+5).toInt();
      int next=fc.indexOf("\"dt\":",i+5);
      String entry=fc.substring(i,next<0?fc.length():next);
      time_t t=dt; struct tm et; localtime_r(&t,&et);
      if(et.tm_yday==tomorrowYday){
        if(wx.hourCount<8){
          int hi=wx.hourCount++;
          wx.hourLabel[hi]=et.tm_hour;
          wx.hourWind[hi]=jsonNum(entry,"speed");
          float g=jsonNum(entry,"gust");wx.hourGust[hi]=isnan(g)?wx.hourWind[hi]:g;
        }
        float temp=jsonNum(entry,"temp");
        if(!isnan(temp)){
          if(temp<wx.fcMin)wx.fcMin=temp;
          if(temp>wx.fcMax)wx.fcMax=temp;
          float diff=fabs(et.tm_hour+et.tm_min/60.0-12.0);
          if(diff<bestDiff){
            bestDiff=diff; wx.fcOk=true; wx.fcTemp=temp;
            wx.fcWind=jsonNum(entry,"speed");
            wx.fcGust=jsonNum(entry,"gust");
            wx.fcPop=jsonNum(entry,"pop"); if(isnan(wx.fcPop))wx.fcPop=0;
            wx.fcDeg=(int)jsonNum(entry,"deg");
            int ci=entry.indexOf("\"clouds\"");
            wx.fcClouds=(int)jsonNum(entry,"all",ci<0?0:ci);
            wx.fcIcon=jsonStr(entry,"icon");
          }
        }
      }
      pos=i+5;
    }
  }
  Serial.printf("wx ok=%d temp=%.1f wind=%.1f deg=%d clouds=%d icon=%s fc=%d err=%s\n",
    wx.ok,wx.temp,wx.wind,wx.windDeg,wx.clouds,wx.icon.c_str(),wx.fcOk,lastErr.c_str());
}
static const char* flyVerdict(){
  bool rain=wx.fcPop>=0.3||wx.fcIcon.startsWith("09")||wx.fcIcon.startsWith("10")
            ||wx.fcIcon.startsWith("11")||wx.fcIcon.startsWith("13");
  float g=wx.fcGust>0?wx.fcGust:wx.fcWind;
  if(!rain&&wx.fcWind<=cfg.optWind/10.0&&g<=cfg.optGust/10.0)return "DA SIE LATAC";
  if(!rain&&wx.fcWind<=cfg.limWind/10.0&&g<=cfg.limGust/10.0)return "GRANICZNIE";
  if(!rain&&wx.fcWind<=cfg.maxWind/10.0&&g<=cfg.maxGust/10.0)return "RYZYKOWNIE";
  return rain?"DESZCZ":"ZA SILNY WIATR";
}

// ---------- WS2812 on GPIO4 (bit-bang, 80 MHz) ----------
static int ledBrightOverride=-1; // >=0: temporary brightness (alarm)
static void ws2812SendRaw(uint8_t r,uint8_t g,uint8_t b){
  int br=ledBrightOverride>=0?ledBrightOverride:cfg.ledBright;
  if(ledBrightOverride<0&&isNight()&&!cfg.ledNight)br=0; // night: LEDs off unless enabled in portal
  r=r*br/100; g=g*br/100; b=b*br/100;
  uint8_t data[3]={g,r,b}; // GRB order
  pinMode(PIN_WS2812,OUTPUT);
  GPOC=(1<<PIN_WS2812);
  delayMicroseconds(80); // clean reset before frame
  ets_intr_lock();
  for(int led=0;led<WS2812_COUNT;led++){
    for(int i=0;i<3;i++){
      uint8_t byte=data[i];
      for(int bit=7;bit>=0;bit--){
        if(byte&(1<<bit)){
          GPOS=(1<<PIN_WS2812);
          __asm__ volatile("nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;");
          GPOC=(1<<PIN_WS2812);
          __asm__ volatile("nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;");
        }else{
          GPOS=(1<<PIN_WS2812);
          __asm__ volatile("nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;");
          GPOC=(1<<PIN_WS2812);
          __asm__ volatile("nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;nop;");
        }
      }
    }
  }
  ets_intr_unlock();
  delayMicroseconds(80); // reset/latch
}
static void ws2812Send(uint8_t r,uint8_t g,uint8_t b){
  // send frame twice: first LED sometimes misses the first frame
  ws2812SendRaw(r,g,b);
  ws2812SendRaw(r,g,b);
}
static void ws2812Test(){
  ws2812Send(255,0,0);delay(500);
  ws2812Send(0,255,0);delay(500);
  ws2812Send(0,0,255);delay(500);
  ws2812Send(255,255,255);delay(500);
  ws2812Send(0,0,0);
}
static unsigned long ledSuppressUntil=0;
static unsigned long nightLampStart=0;
static void verdictLed(){
  if(nightLampStart)return;
  if(millis()<ledSuppressUntil){ws2812Send(0,0,0);return;}
  if(!wx.fcOk)return;
  const char*v=flyVerdict();
  if(!strcmp(v,"DA SIE LATAC"))ws2812Send(0,180,0);
  else if(!strcmp(v,"GRANICZNIE"))ws2812Send(180,120,0);
      else if(!strcmp(v,"RYZYKOWNIE"))ws2812Send(200,60,0);
  else ws2812Send(180,0,0);
}
static void nightLampUpdate(){
  if(!nightLampStart)return;
  unsigned long t=millis()-nightLampStart;
  int pct;
  if(t<4000)pct=(int)(t*100/4000);
  else if(t<6000)pct=100;
  else if(t<10000)pct=100-(int)((t-6000)*100/4000);
  else{pct=0;nightLampStart=0;}
  ledBrightOverride=(int)(pow(pct/100.0,2.2)*100); // gamma: smooth perceived fade
  ws2812Send(255,255,255);
  if(!nightLampStart){ledBrightOverride=-1;verdictLed();}
}
static void handleBrightness(){
  if(server.hasArg("value")){
    cfg.ledBright=constrain(server.arg("value").toInt(),0,100);
    saveCfg();
    verdictLed();
  }
  server.send(200,"text/plain",String(cfg.ledBright));
}
static bool isNight(){
  time_t now=time(nullptr);struct tm*lt=localtime(&now);
  if(!lt||lt->tm_year<=120)return false;
  if(cfg.themeMode==1&&wx.sunrise&&wx.sunset)
    return now<wx.sunrise||now>=wx.sunset;
  int cur=lt->tm_hour*60+lt->tm_min;
  int st=cfg.nightStartH*60+cfg.nightStartM;
  int en=cfg.nightEndH*60+cfg.nightEndM;
  if(st==en)return false;
  if(st<en)return cur>=st&&cur<en;
  return cur>=st||cur<en;
}
static uint16_t themeBg(){
  if(hcMode)return C_BLACK;
  return isNight()?C_BLACK:C_GRAPHITE;
}
static void applyBacklight(){
  bool night=isNight();
  int pct=night?cfg.blNight:cfg.blBright;
  float f=pct/100.0f;
  int duty=(int)(1023.0f*(1.0f-f*f)); // gamma, active low
  analogWriteFreq(1000);
  analogWriteRange(1023);
  analogWrite(PIN_BL,duty);
}
static void handleBacklight(){
  if(server.hasArg("value")){
    cfg.blBright=constrain(server.arg("value").toInt(),5,100);
    saveCfg();
    applyBacklight();
  }
  if(server.hasArg("night")){
    cfg.blNight=constrain(server.arg("night").toInt(),1,100);
    saveCfg();
    applyBacklight();
  }
  server.send(200,"text/plain",String(cfg.blBright));
}
static void handleButton(){
  server.send(200,"text/plain",digitalRead(PIN_BUTTON)?"GPIO16=1 (HIGH)":"GPIO16=0 (LOW)");
}
static void handleLed(){
  server.send(200,"text/plain","WS2812 test: red, green, blue, white, off");
  ws2812Test();
}
static void buzzerTest(){
  // 1) DC high: active buzzer beeps, passive stays silent
  pinMode(PIN_BUZZER,OUTPUT);
  digitalWrite(PIN_BUZZER,HIGH);delay(400);
  digitalWrite(PIN_BUZZER,LOW);delay(300);
  // 2) PWM tones: passive buzzer plays melody
  tone(PIN_BUZZER,1000,300);delay(400);
  tone(PIN_BUZZER,1500,300);delay(400);
  tone(PIN_BUZZER,2000,500);delay(600);
  noTone(PIN_BUZZER);digitalWrite(PIN_BUZZER,LOW);
}
static time_t snoozeUntil=0;
// 0 = no press, 1 = short press (<1 s) snooze, 2 = long press (>=2 s) dismiss
static int alarmWait(int ms){
  unsigned long t0=millis();
  while(millis()-t0<(unsigned long)ms){
    if(digitalRead(PIN_BUTTON)){
      unsigned long p0=millis();
      while(digitalRead(PIN_BUTTON)){
        if(millis()-p0>=2000)return 2; // held 2 s -> dismiss, no snooze
        delay(10);
      }
      return 1; // released before 2 s -> snooze
    }
    delay(10);
  }
  return 0;
}
static void alarmScreen(uint16_t bg){
  bool saveHc=hcMode;hcMode=false;
  curBg=bg;fillRect(0,30,240,210,bg);
  drawCenter(90,"BUDZIK!",C_WHITE,5);
  char buf[16];snprintf(buf,sizeof buf,"%02d:%02d",cfg.alarmH,cfg.alarmM);
  drawCenter(150,buf,C_WHITE,4);
  hcMode=saveHc;
}
static void alarmRing(){
  ledBrightOverride=100; // full brightness during alarm
  alarmScreen(C_BLACK);
  const int notes[4]={880,1175,880,1175};
  int alarmAction=0;
  for(int rep=0;rep<5&&!alarmAction;rep++){
    for(int i=0;i<4&&!alarmAction;i++){
      noTone(PIN_BUZZER);
      if(i%2==0){ws2812Send(255,0,0);alarmScreen(0xC000);} // dark red bg
      else{ws2812Send(0,0,255);alarmScreen(0x0018);} // dark blue bg
      tone(PIN_BUZZER,notes[i],350);
      alarmAction=alarmWait(420);
    }
    if(!alarmAction){
      noTone(PIN_BUZZER);
      ws2812Send(0,0,0);
      alarmScreen(C_BLACK);
      alarmAction=alarmWait(600);
    }
  }
  if(alarmAction==1&&cfg.snoozeMin==0)alarmAction=2; // no snooze: short press dismisses
  if(alarmAction==1){
    snoozeUntil=time(nullptr)+cfg.snoozeMin*60;
    fillRect(0,30,240,210,C_BLACK);
    drawCenter(90,"DRZEMKA",C_YELLOW,4);
    char b2[24];snprintf(b2,sizeof b2,"+%d min",cfg.snoozeMin);
    drawCenter(150,b2,C_WHITE,3);
    delay(1500);
  }else if(alarmAction==2){
    snoozeUntil=0; // dismissed: next alarm tomorrow at set time
    fillRect(0,30,240,210,C_BLACK);
    drawCenter(110,"ALARM OFF",C_GREEN,3);
    delay(1500);
  }
  noTone(PIN_BUZZER);digitalWrite(PIN_BUZZER,LOW);
  ledBrightOverride=-1; // back to configured brightness
  if(alarmAction){ // snooze/dismiss: LEDs off, verdict LED suppressed 30 min
    ledSuppressUntil=millis()+1800000;
    ws2812Send(0,0,0);
    return;
  }
  // restore verdict color on all LEDs (send twice for reliability)
  if(wx.fcOk){
    const char*v=flyVerdict();
    for(int k=0;k<2;k++){
      if(!strcmp(v,"DA SIE LATAC"))ws2812Send(0,180,0);
      else if(!strcmp(v,"GRANICZNIE"))ws2812Send(180,120,0);
      else if(!strcmp(v,"RYZYKOWNIE"))ws2812Send(200,60,0);
      else ws2812Send(180,0,0);
      delay(10);
    }
  }
}
static volatile bool alarmTestReq=false;
static void handleAlarmTest(){
  server.send(200,"text/plain","alarm test started");
  alarmTestReq=true;
}
static void handleBeep(){
  server.send(200,"text/plain","beep test: DC 400ms, then 1k/1.5k/2kHz tones");
  buzzerTest();
}
static void handleApi(){
  char buf[640];
  snprintf(buf,sizeof buf,
    "{\"city\":\"%s\",\"temp\":%.1f,\"feels\":%.1f,\"wind_ms\":%.1f,\"gust_ms\":%.1f,"
    "\"wind_deg\":%d,\"clouds\":%d,\"humidity\":%d,\"pressure\":%d,\"icon\":\"%s\","
    "\"sunrise\":%ld,\"sunset\":%ld,\"moon_age\":%.1f,"
    "\"tomorrow\":{\"temp\":%.1f,\"min\":%.1f,\"max\":%.1f,\"wind_ms\":%.1f,\"gust_ms\":%.1f,\"wind_deg\":%d,\"clouds\":%d,\"pop\":%.2f,\"icon\":\"%s\",\"verdict\":\"%s\",\"flyable\":%s}}",
    cfg.city,wx.temp,wx.feels,wx.wind,wx.gust,wx.windDeg,wx.clouds,
    wx.humidity,wx.pressure,wx.icon.c_str(),wx.sunrise,wx.sunset,moonAge(),
    wx.fcTemp,wx.fcMin,wx.fcMax,wx.fcWind,wx.fcGust,wx.fcDeg,wx.fcClouds,wx.fcPop,wx.fcIcon.c_str(),flyVerdict(),strcmp(flyVerdict(),"DA SIE LATAC")?"false":"true");
  server.send(200,"application/json",buf);
}

// ---------- screens ----------
static bool btcMode=false;
static bool logoMode=false;
static void screenLogo(){
  bool saveHc=hcMode;hcMode=false;
  curBg=C_BLACK;fillRect(0,0,240,240,curBg);
  for(int y=0;y<160;y++){
    int x=0;
    while(x<160){
      uint16_t c=pgm_read_word(&logoAvatar[y*160+x]);
      int x0=x;
      while(x<160&&pgm_read_word(&logoAvatar[y*160+x])==c)x++;
      fillRect(40+x0,28+y,x-x0,1,c);
    }
  }
  drawCenter(196,"FlyLokietek",C_WHITE,3);
  drawCenter(222,FW_VERSION,C_GRAY,2);
  hcMode=saveHc;
}
static unsigned long lastScreen=0;
static bool btcDirty=true;
static int btcScreen=0;
static bool btcManual=false;
static unsigned long btcLastFetch=0;
static unsigned long fxLastFetch=0;
static int screen=0;
static void webPress(){
  if(logoMode){logoMode=false;btcMode=false;lastFetch=0;}
  else if(btcMode){btcScreen=(btcScreen+1)%4;btcDirty=true;btcManual=true;}
  else if(cfg.extraNight&&isNight())nightLampStart=millis();
  else screen=(screen+1)%(cfg.detailedFc?4:3);
  lastScreen=0;
  server.send(200,"text/plain","ok");
}
static void webMode(){
  logoMode=false;
  btcMode=!btcMode;
  if(btcMode){btcLastFetch=millis()-30001;fxLastFetch=millis()-3600001;btcDirty=true;}
  else lastFetch=0;
  lastScreen=0;
  server.send(200,"text/plain",btcMode?"krypto":"pogoda");
}
static void webLogo(){
  logoMode=true;screenLogo();
  server.send(200,"text/plain","logo");
}

static void drawClockBar(){
  bool saveHc=hcMode;
  if(btcMode)hcMode=false; // crypto mode ignores high contrast, clock too
  {uint16_t saveBg=curBg;curBg=themeBg();fillRect(0,0,240,30,curBg);
  time_t now=time(nullptr);struct tm*lt=localtime(&now);
  char buf[16];
  if(lt&&lt->tm_year>120)snprintf(buf,sizeof buf,"%02d:%02d:%02d",lt->tm_hour,lt->tm_min,lt->tm_sec);
  else snprintf(buf,sizeof buf,"--:--:--");
  drawCenter(3,buf,C_WHITE,3);
  if(cfg.alarmOn){ // small bell icon right of the clock
    int bx=222,by=6;
    fillCircle(bx,by+6,6,C_YELLOW);
    fillRect(bx-7,by+10,14,3,C_YELLOW);
    fillCircle(bx,by+16,2,C_YELLOW);
    fillRect(bx-1,by-2,3,3,C_YELLOW);
  }
  hcMode=saveHc;
  curBg=saveBg;
  }
}
static const char* windDir(int deg){
  static const char*dirs[8]={"N","NE","E","SE","S","SW","W","NW"};
  return dirs[((deg+22)%360)/45];
}
static void fillTriangle(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t col){
  int minY=min(y0,min(y1,y2)),maxY=max(y0,max(y1,y2));
  for(int y=minY;y<=maxY;y++){
    int xs[3],n=0;
    int px[3]={x0,x1,x2},py[3]={y0,y1,y2};
    for(int i=0;i<3;i++){
      int j=(i+1)%3;
      if((py[i]<=y&&py[j]>y)||(py[j]<=y&&py[i]>y))
        xs[n++]=px[i]+(y-py[i])*(px[j]-px[i])/(py[j]-py[i]);
    }
    if(n>=2){
      int a=min(xs[0],xs[1]),b=max(xs[0],xs[1]);
      fillRect(a,y,b-a+1,1,col);
    }
  }
}
static void windArrow(int cx,int cy,int deg){
  // deg = direction wind comes FROM; arrow points where it blows TO
  // kite/arrowhead shape: right half filled, left half outline
  float t=(deg+90)*PI/180.0;
  float ux=cos(t), uy=sin(t), px=-uy, py=ux;
  int tipX=cx+ux*20, tipY=cy+uy*20;
  int leftX=cx+px*13-ux*13, leftY=cy+py*13-uy*13;
  int rightX=cx-px*13-ux*13, rightY=cy-py*13-uy*13;
  int notchX=cx-ux*4, notchY=cy-uy*4;
  fillTriangle(tipX,tipY,rightX,rightY,notchX,notchY,C_YELLOW);
  drawLine(tipX,tipY,leftX,leftY,C_YELLOW,2);
  drawLine(leftX,leftY,notchX,notchY,C_YELLOW,2);
  drawLine(notchX,notchY,rightX,rightY,C_YELLOW,2);
  drawLine(rightX,rightY,tipX,tipY,C_YELLOW,2);
}
static String cityShort(){
  String c=cfg.city; int i=c.indexOf(',');
  if(i>0)c=c.substring(0,i);
  c.toUpperCase();
  c.replace("\xC5\x82","\xC5\x81"); // ł->Ł
  c.replace("\xC4\x85","\xC4\x84");c.replace("\xC4\x87","\xC4\x86");
  c.replace("\xC4\x99","\xC4\x98");c.replace("\xC5\x84","\xC5\x83");
  c.replace("\xC3\xB3","\xC3\x93");c.replace("\xC5\x9B","\xC5\x9A");
  c.replace("\xC5\xBA","\xC5\xB9");c.replace("\xC5\xBC","\xC5\xBB");
  return c;
}
static const char*dayNames[7]={"niedziela","poniedzia\xC5\x82ek","wtorek","\xC5\x9Broda","czwartek","pi\xC4\x85tek","sobota"};
static const char*dayShort[7]={"nd","pon","wt","\xC5\x9Br","czw","pt","sob"};
static String dateStr(){
  time_t now=time(nullptr);struct tm lt;localtime_r(&now,&lt);
  char b[48];snprintf(b,sizeof b,"%s %02d.%02d.%04d",dayShort[lt.tm_wday],lt.tm_mday,lt.tm_mon+1,lt.tm_year+1900);
  return String(b);
}
static void screenNow(){
  bool night=wx.icon.endsWith("n");
  curBg=themeBg();fillRect(0,0,240,240,curBg);
  drawClockBar();
  drawCenter(34,dateStr().c_str(),C_GRAY,2);
  drawCenter(56,cityShort().c_str(),C_GRAY,2);
  char buf[48];
  if(!wx.ok){
    drawCenter(110,"BRAK DANYCH",C_RED,3);
    drawCenter(150,lastErr.c_str(),C_GRAY,1);
    return;
  }
  drawIcon(wx.icon,58,118,30,moonAge());
  snprintf(buf,sizeof buf,"%.0fC",wx.temp);
  drawText(112,104,buf,C_WHITE,6);
  snprintf(buf,sizeof buf,"odcz. %.0fC",wx.feels);
  drawText(114,154,buf,C_GRAY,2);
  // wind + clouds bottom
  windArrow(30,192,wx.windDeg);
  snprintf(buf,sizeof buf,"wiatr %.1f m/s",wx.wind);
  drawText(56,178,buf,C_YELLOW,2);
  if(wx.gust>0)snprintf(buf,sizeof buf,"porywy %.1f m/s",wx.gust);
  else snprintf(buf,sizeof buf,"CHM%d%% WILG%d%%",wx.clouds,wx.humidity);
  drawText(56,200,buf,C_ORANGE,2);
}
static void screenTomorrow(){
  curBg=themeBg();fillRect(0,0,240,240,curBg);
  drawClockBar();
  drawCenter(36,"JUTRO",C_GRAY,3);
  drawCenter(64,cityShort().c_str(),C_GRAY,2);
  if(!wx.fcOk){
drawCenter(110,"BRAK PROGNOZY",C_RED,3);
    drawCenter(150,lastErr.c_str(),C_GRAY,1);
    return;
  }
  char buf[48];
  drawIcon(wx.fcIcon,58,128,28,moonAge());
  snprintf(buf,sizeof buf,"%.0fC",wx.fcTemp);
  drawText(112,104,buf,C_WHITE,6);
  snprintf(buf,sizeof buf,"%.0f / %.0f C",wx.fcMin,wx.fcMax);
  drawText(114,154,buf,C_GRAY,2);
  windArrow(30,186,wx.fcDeg);
  snprintf(buf,sizeof buf,"wiatr %.1f m/s",wx.fcWind);
  drawText(56,172,buf,C_YELLOW,2);
  if(wx.fcGust>0)snprintf(buf,sizeof buf,"porywy %.1f m/s",wx.fcGust);
  else snprintf(buf,sizeof buf,"CHM%d%%",wx.fcClouds);
  drawText(56,192,buf,C_ORANGE,2);
  // flyability verdict (PPG): optimal steady<=3, gust<=6, no rain;
  // limits steady<=4.5, gust<=9, no rain
  const char*v=flyVerdict();
  const char*verdict; uint16_t vc;
  if(!strcmp(v,"DA SIE LATAC")){verdict="MOŻNA LATAĆ!";vc=C_GREEN;}
  else if(!strcmp(v,"GRANICZNIE")){verdict="GRANICZNIE";vc=C_YELLOW;}
  else if(!strcmp(v,"RYZYKOWNIE")){verdict="RYZYKOWNIE";vc=C_ORANGE;}
  else if(!strcmp(v,"DESZCZ")){verdict="DESZCZ - NIE LATAC";vc=C_RED;}
  else{verdict="ZA SILNY WIATR";vc=C_RED;}
  drawCenter(219,verdict,vc,2);
}
static void screenSunMoon(){
  curBg=themeBg();fillRect(0,0,240,240,curBg);
  drawClockBar();
  drawCenter(36,"SŁOŃCE I KSIĘŻYC",C_GRAY,2);
  char buf[48];
  if(wx.sunrise&&wx.sunset){
    time_t sr=wx.sunrise,ss=wx.sunset;
    struct tm*a=localtime(&sr); int srH=a->tm_hour,srM=a->tm_min;
    struct tm*b=localtime(&ss);
    iconSun(40,84,16);
    snprintf(buf,sizeof buf,"%02d:%02d",srH,srM);
    drawText(84,62,buf,C_YELLOW,4);
    drawText(84,96,"wschód",C_GRAY,2);
    snprintf(buf,sizeof buf,"%02d:%02d",b->tm_hour,b->tm_min);
    drawText(84,122,buf,C_ORANGE,4);
    drawText(84,156,"zachód",C_GRAY,2);
    iconSunset(40,140,16);
  }
  double age=moonAge();
  iconMoonPhase(45,205,22,age);
  double illum=(1-cos(2*PI*age/29.53058867))/2*100;
  snprintf(buf,sizeof buf,"księżyc %.0f%%",illum);
  drawText(84,192,buf,C_LGRAY,2);
  snprintf(buf,sizeof buf,"wiek %.1f dnia",age);
  drawText(84,212,buf,C_GRAY,2);
}

static void drawCenter2(int cx,int y,const char*txt,uint16_t col,int scale){
  drawText(cx-textW(txt,scale)/2,y,txt,col,scale);
}
static uint16_t dimColor(uint16_t c,int pct){
  int r=((c>>11)&31)*pct/100,g=((c>>5)&63)*pct/100,b=(c&31)*pct/100;
  return (r<<11)|(g<<5)|b;
}
static void screenWindChart(){
  bool saveHc=hcMode;
  curBg=saveHc?C_BLACK:themeBg();
  hcMode=false; // chart colors chosen manually (also in high contrast)
  fillRect(0,0,240,240,curBg);
  hcMode=saveHc;drawClockBar();hcMode=false;
  uint16_t txt=saveHc?hcCol:C_WHITE;
  uint16_t sub=saveHc?dimColor(hcCol,60):C_GRAY;
  drawCenter(36,"WIATR JUTRO",txt,2);
  if(!wx.hourCount){drawCenter(120,"BRAK DANYCH",C_RED,2);hcMode=saveHc;return;}
  float mx=10;
  for(int i=0;i<wx.hourCount;i++)if(wx.hourGust[i]>mx)mx=wx.hourGust[i];
  int base=200,top=80,bw=20,gap=(240-wx.hourCount*bw)/(wx.hourCount+1);
  // day/night bands from sunrise/sunset (today's times as approximation)
  int srH=8,ssH=16;
  if(wx.sunrise&&wx.sunset){
    time_t t=wx.sunrise;struct tm lt;localtime_r(&t,&lt);srH=lt.tm_hour;
    t=wx.sunset;localtime_r(&t,&lt);ssH=lt.tm_hour;
  }
  for(int i=0;i<wx.hourCount;i++){
    int x=gap+i*(bw+gap);
    bool day=wx.hourLabel[i]>=srH&&wx.hourLabel[i]<ssH;
    if(day)fillRect(x-2,top-6,bw+4,base-top+6,saveHc?dimColor(hcCol,18):0x2104);
  }
  drawCenter2(30,56,"noc",sub,1);
  drawCenter2(120,56,"dzie\xC5\x84",sub,1);
  drawCenter2(214,56,"noc",sub,1);
  // threshold lines 4.5 and 9 m/s
  for(int t=0;t<2;t++){
    float v=t?9:4.5;int y=base-(int)((base-top)*v/mx);
    drawLine(0,y,239,y,saveHc?dimColor(hcCol,t?45:70):(t?C_RED:C_GREEN),1);
  }
  uint16_t colWind=saveHc?hcCol:C_YELLOW;
  uint16_t colGust=saveHc?dimColor(hcCol,40):C_ORANGE;
  char buf[16];
  for(int i=0;i<wx.hourCount;i++){
    int x=gap+i*(bw+gap);
    int hg=(int)((base-top)*wx.hourGust[i]/mx);
    int hw=(int)((base-top)*wx.hourWind[i]/mx);
    fillRect(x,base-hg,bw,hg,colGust);
    fillRect(x,base-hw,bw,hw,colWind);
    snprintf(buf,sizeof buf,"%d",wx.hourLabel[i]);
    drawCenter2(x+bw/2,206,buf,sub,1);
    snprintf(buf,sizeof buf,"%.0f",wx.hourWind[i]);
    drawCenter2(x+bw/2,base-hg-16,buf,txt,1);
  }
  drawCenter(224,"wiatr / porywy m/s",sub,1);
  hcMode=saveHc;
}
static void screenNightClock(){
  curBg=C_BLACK;fillRect(0,0,240,240,curBg);
  time_t now=time(nullptr);struct tm lt;localtime_r(&now,&lt);
  char buf[24];snprintf(buf,sizeof buf,"%02d:%02d",lt.tm_hour,lt.tm_min);
  drawCenter(86,buf,C_WHITE,7);
  drawCenter(150,dateStr().c_str(),C_GRAY,2);
  if(cfg.alarmOn){
    snprintf(buf,sizeof buf,"budzik %02d:%02d",cfg.alarmH,cfg.alarmM);
    drawCenter(186,buf,C_GRAY,2);
  }
}

// ---------- BTC screen (long-press button >5 s toggles) ----------
static float btcPrice=0,btcChange=0;
static bool btcOk=false;
static float ltcPrice=0,ltcChange=0,eurPln=0,usdPln=0; // runtime only: restart always starts in weather mode
static void fetchBtc(){
  String r=httpGet("https://api.binance.com/api/v3/ticker/24hr?symbol=BTCUSDT");
  if(r.length()){
    float p=jsonNum(r,"lastPrice");
    if(!isnan(p)&&p>0){if(p!=btcPrice)btcDirty=true;btcPrice=p;btcChange=jsonNum(r,"priceChangePercent");btcOk=true;}
  }
  r=httpGet("https://api.binance.com/api/v3/ticker/24hr?symbol=LTCUSDT");
  if(r.length()){
    float p=jsonNum(r,"lastPrice");
    if(!isnan(p)&&p>0){ltcPrice=p;ltcChange=jsonNum(r,"priceChangePercent");}
  }
  btcDirty=true;
  btcLastFetch=millis();
}
static void fetchFx(){
  String r=httpGet("https://api.nbp.pl/api/exchangerates/rates/a/eur/?format=json");
  if(r.length()){float p=jsonNum(r,"mid");if(!isnan(p)&&p>0)eurPln=p;}
  r=httpGet("https://api.nbp.pl/api/exchangerates/rates/a/usd/?format=json");
  if(r.length()){float p=jsonNum(r,"mid");if(!isnan(p)&&p>0)usdPln=p;}
  btcDirty=true;
  fxLastFetch=millis();
}
static void bmpLogo(int cx,int cy,const uint16_t*bmp){
  for(int y=0;y<96;y++){
    int x=0;
    while(x<96){
      uint16_t v=pgm_read_word(&bmp[y*96+x]);
      int x0=x;
      while(x<96&&pgm_read_word(&bmp[y*96+x])==v)x++;
      if(v!=0x0001)fillRect(cx-48+x0,cy-48+y,x-x0,1,v);
    }
  }
}
static void btcLogo(int cx,int cy,int r){
  for(int y=0;y<96;y++){
    int x=0;
    while(x<96){
      uint16_t v=pgm_read_word(&btcLogoBmp[y*96+x]);
      int x0=x;
      while(x<96&&pgm_read_word(&btcLogoBmp[y*96+x])==v)x++;
      if(v!=0x0001)fillRect(cx-48+x0,cy-48+y,x-x0,1,v);
    }
  }
}
static void screenBtc(){
  bool saveHc=hcMode;hcMode=false; // high contrast does not apply here
  curBg=isNight()?C_BLACK:C_GRAPHITE;fillRect(0,0,240,240,curBg);
  drawClockBar();
  char buf[40];
  if(btcScreen==0){
    btcLogo(120,92,42);
    drawCenter(142,"BITCOIN",C_GRAY,2);
    if(btcOk){
      snprintf(buf,sizeof buf,"$%.0f",btcPrice);
      drawCenter(164,buf,C_WHITE,4);
      snprintf(buf,sizeof buf,"%+.2f%% 24h",btcChange);
      drawCenter(202,buf,btcChange>=0?C_GREEN:C_RED,2);
    }else drawCenter(170,"pobieram...",C_GRAY,2);
  }else if(btcScreen==1){
    bmpLogo(120,92,ltcLogoBmp);
    drawCenter(142,"LITECOIN",C_GRAY,2);
    if(ltcPrice>0){
      snprintf(buf,sizeof buf,"$%.2f",ltcPrice);
      drawCenter(164,buf,C_WHITE,4);
      snprintf(buf,sizeof buf,"%+.2f%% 24h",ltcChange);
      drawCenter(202,buf,ltcChange>=0?C_GREEN:C_RED,2);
    }else drawCenter(170,"pobieram...",C_GRAY,2);
  }else if(btcScreen==2){
    bmpLogo(120,92,eurLogoBmp);
    drawCenter(142,"EUR / PLN",C_GRAY,2);
    if(eurPln>0){
      snprintf(buf,sizeof buf,"%.4f",eurPln);
      drawCenter(164,buf,C_WHITE,4);
      drawCenter(202,"z\xC5\x82 (NBP)",C_GRAY,2);
    }else drawCenter(170,"pobieram...",C_GRAY,2);
  }else{
    bmpLogo(120,92,usdLogoBmp);
    drawCenter(142,"USD / PLN",C_GRAY,2);
    if(usdPln>0){
      snprintf(buf,sizeof buf,"%.4f",usdPln);
      drawCenter(164,buf,C_WHITE,4);
      drawCenter(202,"z\xC5\x82 (NBP)",C_GRAY,2);
    }else drawCenter(170,"pobieram...",C_GRAY,2);
  }
  hcMode=saveHc;
}

// ---------- main ----------
void setup(){
  Serial.begin(115200);delay(200);
  Serial.println("\nFlyLokietek Weather Cube v1.9.0-test");
  tftInit();
  fillRect(0,0,240,240,C_BLACK);
  drawCenter(80,"FLYLOKIETEK",C_WHITE,3);
  drawCenter(120,"WEATHER CUBE",C_CYAN,3);
  drawCenter(210,FW_VERSION,C_GRAY,2);
  bool have=loadCfg();
  WiFi.mode(WIFI_STA);
  if(have){
    drawCenter(160,"lacze z Wi-Fi...",C_GRAY,2);
    WiFi.begin(cfg.ssid,cfg.pass);
    unsigned long t0=millis();
    while(WiFi.status()!=WL_CONNECTED&&millis()-t0<20000)delay(250);
  }
  if(WiFi.status()!=WL_CONNECTED){
    apMode=true;
    WiFi.mode(WIFI_AP);
    WiFi.softAP("FlyLokietek-Weather");
    fillRect(0,0,240,240,C_BLACK);
    drawCenter(40,"KONFIGURACJA",C_WHITE,3);
    drawCenter(90,"Polacz sie z Wi-Fi:",C_GRAY,2);
    drawCenter(118,"FlyLokietek-Weather",C_CYAN,2);
    drawCenter(150,"i otworz:",C_GRAY,2);
    drawCenter(178,"192.168.4.1",C_WHITE,3);
  }else{
    configTime(3600,3600,"pool.ntp.org");
    setenv("TZ","CET-1CEST,M3.5.0,M10.5.0/3",1);tzset();
    fillRect(0,156,240,24,C_BLACK);
    drawCenter(160,WiFi.localIP().toString().c_str(),C_GREEN,2);
    delay(1200);
  }
  server.on("/",handleRoot);
  server.on("/save",HTTP_POST,handleSave);
  server.on("/api",handleApi);
  server.on("/beep",handleBeep);
  server.on("/alarm",handleAlarmTest);
  server.on("/led",handleLed);
  server.on("/press",webPress);
  server.on("/mode",webMode);
  server.on("/logo",webLogo);
  server.on("/button",handleButton);
  server.on("/backlight",handleBacklight);
  server.on("/brightness",handleBrightness);
  server.on("/update",HTTP_GET,[](){
    server.send(200,"text/html",
      "<!DOCTYPE html><html><head><meta charset=utf-8>"
      "<meta name=viewport content='width=device-width,initial-scale=1'>"
      "<title>Aktualizacja firmware</title></head>"
      "<body style='font-family:sans-serif;font-size:20px;padding:16px'>"
      "<h2>Aktualizacja firmware</h2>"
      "<form method=POST action=/update enctype=multipart/form-data>"
      "<label style='display:inline-block;font-size:22px;padding:16px 40px;background:#eee;border:2px solid #888;border-radius:8px;cursor:pointer'>"
      "Wybierz plik<input type=file name=firmware accept=.bin style='display:none' "
      "onchange='document.getElementById(\"fn\").textContent=this.files[0].name'></label>"
      "<div id=fn style='margin:12px 0'></div>"
      "<input type=submit value='Wgraj firmware' style='font-size:22px;padding:16px 40px'>"
      "</form></body></html>");
  });
  updater.setup(&server,"/update"); // proven OTA POST handler from library
  pinMode(PIN_BUTTON,INPUT_PULLDOWN_16);
  server.begin();
  ws2812Test();
  buzzerTest();
  lastFetch=millis()-600000;
}

void loop(){
  server.handleClient();
  {
    static int lastBtn=0;
    static unsigned long btnSince=0;
    static bool longDone=false;
    static bool cryptoDone=false;
    int btn=cfg.noButton?0:digitalRead(PIN_BUTTON);
    if(btn&&!lastBtn){btnSince=millis();longDone=false;cryptoDone=false;}
    if(btn&&!cryptoDone&&millis()-btnSince>3000){
      cryptoDone=true;
      tone(PIN_BUZZER,btcMode?900:1800,200); // signal: release now to switch mode
    }
    if(btn&&!longDone&&millis()-btnSince>5000){
      longDone=true;
      logoMode=true;
      tone(PIN_BUZZER,1800,150);delay(220);tone(PIN_BUZZER,1800,150); // double confirmation
      screenLogo();
    }
    if(!btn&&lastBtn&&cryptoDone&&!longDone){
      btcMode=!btcMode; // released between 3 and 5 s: switch mode
      if(btcMode){btcLastFetch=millis()-30001;fxLastFetch=millis()-3600001;btcDirty=true;}
      else lastFetch=0;
      lastScreen=0;
    }
    if(!btn&&lastBtn&&!longDone&&!cryptoDone){
      if(logoMode){logoMode=false;btcMode=false;lastFetch=0;lastScreen=0;} // back to weather
      else{
      if(!(cfg.extraNight&&isNight()))tone(PIN_BUZZER,1500,80); // silent at extra night
      if(btcMode){btcScreen=(btcScreen+1)%4;btcDirty=true;btcManual=true;}
      else if(cfg.extraNight&&isNight()&&!btcMode)nightLampStart=millis();
      else if(cfg.noRotateWx)screen=(screen+1)%(cfg.detailedFc?4:3);
      lastScreen=0; // force immediate redraw of next screen
      }
    }
    lastBtn=btn;
  }
  if(apMode){delay(10);return;}
  static unsigned long lastClock=0;
  if(millis()-lastClock>1000){
    lastClock=millis();if(!logoMode)drawClockBar();
    static int lastAlarmDay=-1;
    static int lastLedMinute=-1;
    {
      time_t now2=time(nullptr);struct tm*lt2=localtime(&now2);
      if(lt2&&lt2->tm_min!=lastLedMinute){lastLedMinute=lt2->tm_min;verdictLed();}
    }
    time_t now=time(nullptr);struct tm*lt=localtime(&now);
    if(cfg.alarmOn&&lt&&lt->tm_year>120&&lt->tm_hour==cfg.alarmH&&lt->tm_min==cfg.alarmM
       &&lt->tm_yday!=lastAlarmDay){
      lastAlarmDay=lt->tm_yday;
      alarmRing();
      btcDirty=true;
      lastScreen=0;
    }
    if(alarmTestReq){
      alarmTestReq=false;
      alarmRing();
      btcDirty=true;
      lastScreen=0;
    }
    if(snoozeUntil&&now>=snoozeUntil){
      snoozeUntil=0;
      alarmRing();
      btcDirty=true;
      lastScreen=0;
    }
  }
  nightLampUpdate();
  if(btcMode&&millis()-btcLastFetch>30000)fetchBtc();
  if(btcMode&&millis()-fxLastFetch>3600000)fetchFx();
  unsigned long fetchEvery=wx.ok?600000:60000; // 10 min / retry 60 s
  if(millis()-lastFetch>fetchEvery){
    lastFetch=millis();
    fetchWeather();
    if(wx.fcOk){
      const char*v=flyVerdict();
      if(!strcmp(v,"DA SIE LATAC"))ws2812Send(0,180,0);
      else if(!strcmp(v,"GRANICZNIE"))ws2812Send(180,120,0);
      else if(!strcmp(v,"RYZYKOWNIE"))ws2812Send(200,60,0);
      else ws2812Send(180,0,0);
    }
    lastScreen=0;
  }
  if(!logoMode&&millis()-lastScreen>8000){
    lastScreen=millis();
    if(btcMode){
      if(btcDirty){screenBtc();btcDirty=false;}
      else if(!cfg.noRotateCrypto){btcScreen=(btcScreen+1)%4;screenBtc();}
    }
    else if(cfg.extraNight&&isNight())screenNightClock();
    else switch(screen){
      case 0:screenNow();break;
      case 1:screenTomorrow();break;
      case 2:if(cfg.detailedFc)screenWindChart();else screenSunMoon();break;
      default:screenSunMoon();break;
    }
    if(!cfg.noRotateWx)screen=(screen+1)%(cfg.detailedFc?4:3);
    applyBacklight();
  }
  delay(10);
}
