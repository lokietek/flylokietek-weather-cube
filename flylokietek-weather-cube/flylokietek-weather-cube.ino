// FlyLokietek Weather Cube v0.9.0 - HG Smart Weather Clock (ESP-12F)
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
static void fillRect(int x,int y,int w,int h,uint16_t col){
  if(x<0){w+=x;x=0;} if(y<0){h+=y;y=0;}
  if(x+w>240)w=240-x; if(y+h>240)h=240-y;
  if(w<=0||h<=0)return;
  cmd(0x2A);dat16(x);dat16(x+w-1);
  cmd(0x2B);dat16(y);dat16(y+h-1);
  cmd(0x2C);digitalWrite(PIN_DC,HIGH);
  for(long i=0;i<(long)w*h;i++){SPI.transfer(col>>8);SPI.transfer(col&0xFF);}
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

static void drawChar(int x,int y,char ch,uint16_t col,int scale){
  if(ch<32||ch>127)ch='?';
  for(int i=0;i<5;i++){
    uint8_t line=pgm_read_byte(&glcd_font[ch*5+i]);
    for(int j=0;j<8;j++) if(line&(1<<j))
      fillRect(x+i*scale,y+j*scale,scale,scale,col);
  }
}
static int textW(const char*s,int scale){return strlen(s)*6*scale-scale;}
static void drawText(int x,int y,const char*s,uint16_t col,int scale){
  for(;*s;s++){drawChar(x,y,*s,col,scale);x+=6*scale;}
}
static void drawCenter(int y,const char*s,uint16_t col,int scale){
  drawText((240-textW(s,scale))/2,y,s,col,scale);
}

// ---------- weather icons (cx,cy center, r ~ radius) ----------
static void iconSun(int cx,int cy,int r){
  for(int a=0;a<8;a++){
    float t=a*PI/4;
    drawLine(cx+cos(t)*(r+4),cy+sin(t)*(r+4),cx+cos(t)*(r+12),cy+sin(t)*(r+12),C_YELLOW,3);
  }
  fillCircle(cx,cy,r,C_YELLOW);
}
static void iconCloud(int cx,int cy,int r,uint16_t col){
  fillCircle(cx-r/2,cy,r*2/3,col);
  fillCircle(cx+r/3,cy-r/3,r*3/4,col);
  fillRect(cx-r,cy,2*r,r*2/3,col);
}
static void iconMoonPhase(int cx,int cy,int r,double age){ // age 0..29.53
  double phase=age/29.53058867;            // 0=new, 0.5=full
  fillCircle(cx,cy,r,C_DARK);
  for(int y=-r;y<=r;y++){
    int w=sqrt(r*r-y*y);
    double k=cos(2*PI*phase);              // terminator position
    int xEdge=(int)(k*w);
    if(phase<0.5) fillRect(cx+xEdge,cy+y,w-xEdge,1,C_LGRAY);   // waxing: right lit
    else          fillRect(cx-w,cy+y,w+xEdge,1,C_LGRAY);       // waning: left lit
  }
}
static void drawIcon(const String&icon,int cx,int cy,int r,double moonAge){
  String code=icon.substring(0,2);
  bool night=icon.endsWith("n");
  if(code=="01"){ if(night)iconMoonPhase(cx,cy,r,moonAge); else iconSun(cx,cy,r); }
  else if(code=="02"){ if(night)iconMoonPhase(cx-r/2,cy-r/2,r*2/3,moonAge); else iconSun(cx-r/2,cy-r/2,r*2/3);
                       iconCloud(cx+r/3,cy+r/3,r*3/4,C_LGRAY); }
  else if(code=="03"||code=="04"){ iconCloud(cx,cy,r,C_GRAY); }
  else if(code=="09"||code=="10"){ iconCloud(cx,cy-r/3,r*3/4,C_LGRAY);
    for(int i=-1;i<=1;i++)drawLine(cx+i*r/2,cy+r/2,cx+i*r/2-4,cy+r,C_CYAN,3); }
  else if(code=="11"){ iconCloud(cx,cy-r/3,r*3/4,C_GRAY);
    drawLine(cx+2,cy+r/3,cx-6,cy+r*2/3,C_YELLOW,4);
    drawLine(cx-6,cy+r*2/3,cx+4,cy+r*2/3,C_YELLOW,4);
    drawLine(cx+4,cy+r*2/3,cx-4,cy+r+4,C_YELLOW,4); }
  else if(code=="13"){ iconCloud(cx,cy-r/3,r*3/4,C_WHITE);
    for(int i=-1;i<=1;i++)fillCircle(cx+i*r/2,cy+r*3/4,3,C_WHITE); }
  else if(code=="50"){ for(int i=0;i<3;i++)fillRect(cx-r,cy-r/2+i*r/2,2*r,4,C_GRAY); }
  else { if(night)iconMoonPhase(cx,cy,r,moonAge); else iconSun(cx,cy,r); }
}

// ---------- config ----------
struct Config{char ssid[33];char pass[65];uint32_t magic;char city[41];char owmKey[41];uint8_t ledBright;uint8_t alarmH;uint8_t alarmM;uint8_t alarmOn;uint8_t snoozeMin;};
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
  if(!sane(cfg.city,40))strcpy(cfg.city,"Koszalin,PL");
  {String n=normalizeCity(cfg.city);strncpy(cfg.city,n.c_str(),40);cfg.city[40]=0;}
  if(!sane(cfg.owmKey,40))cfg.owmKey[0]=0;
  if(cfg.ledBright>100)cfg.ledBright=70;
  if(cfg.alarmH>23)cfg.alarmH=7;
  if(cfg.alarmM>59)cfg.alarmM=0;
  if(cfg.alarmOn>1)cfg.alarmOn=0;
  if(cfg.snoozeMin<1||cfg.snoozeMin>60)cfg.snoozeMin=10;
  return cfg.magic==0xF10C1E7&&cfg.ssid[0];
}
static void handleRoot(){
  String h="<html><head><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>FlyLokietek Weather Cube</title></head><body style='font-family:sans-serif;background:#111;color:#eee;text-align:center'>"
    "<h2>FlyLokietek Weather Cube</h2><form method=POST action=/save accept-charset=UTF-8>"
    "Wi-Fi SSID<br><input name=ssid value='"+String(cfg.ssid)+"'><br><br>"
    "Haslo Wi-Fi<br><input name=pass type=password><br><br>"
    "Miasto (np. Koszalin,PL)<br><input name=city value='"+String(cfg.city)+"'><br><br>"
    "OpenWeatherMap API key<br><input name=key value='"+String(cfg.owmKey)+"'><br><br>"
    "Jasnosc LED WS2812: <span id=bv>"+String(cfg.ledBright)+"</span>%<br>"
    "<input type=range name=bright min=0 max=100 value='"+String(cfg.ledBright)+"' oninput='bv.textContent=this.value' onchange='fetch(\"/brightness?value=\"+this.value)'><br><br>"
    "Budzik<br><input type=time name=alarm value='"+String(cfg.alarmH<10?"0":"")+String(cfg.alarmH)+":"+String(cfg.alarmM<10?"0":"")+String(cfg.alarmM)+"'> "
    "<label><input type=checkbox name=alarmOn value=1"+String(cfg.alarmOn?" checked":"")+"> wlaczony</label><br><br>"
    "Drzemka (przycisk GPIO16) [min]<br><input type=number name=snooze min=1 max=60 value='"+String(cfg.snoozeMin)+"'><br><br>"
    "<input type=submit value='Zapisz i restartuj'></form>"
    "<p><a style='color:#6cf' href=/update>Aktualizacja firmware (OTA)</a> | "
    "<a style='color:#6cf' href=/api>Dane JSON (Home Assistant)</a></p></body></html>";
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
static void handleSave(){
  strncpy(cfg.ssid,server.arg("ssid").c_str(),32);cfg.ssid[32]=0;
  if(server.arg("pass").length()){strncpy(cfg.pass,server.arg("pass").c_str(),64);cfg.pass[64]=0;}
  String city=normalizeCity(server.arg("city"));city.trim();
  if(city.length()){strncpy(cfg.city,city.c_str(),40);cfg.city[40]=0;}
  String key=server.arg("key");key.trim();
  strncpy(cfg.owmKey,key.c_str(),40);cfg.owmKey[40]=0;
  cfg.ledBright=constrain(server.arg("bright").toInt(),0,100);
  String al=server.arg("alarm");
  if(al.length()>=5){cfg.alarmH=al.substring(0,2).toInt();cfg.alarmM=al.substring(3,5).toInt();}
  cfg.alarmOn=server.hasArg("alarmOn")?1:0;
  cfg.snoozeMin=constrain(server.arg("snooze").toInt(),1,60);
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
  return s.substring(i+strlen(key)+3).toFloat();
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
  String q="?q="+urlEncode(cfg.city)+"&units=metric&lang=pl&appid="+cfg.owmKey;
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
  String fc=httpGet(base+"forecast"+q+"&cnt=24");
  if(fc.length()){
    // tomorrow: entries with local date = today+1; take ~12:00 entry, min/max of day
    time_t now=time(nullptr);
    struct tm lt; localtime_r(&now,&lt);
    int tomorrowYday=(lt.tm_yday+1)%366;
    wx.fcMin=99;wx.fcMax=-99;wx.fcOk=false;
    int pos=0; float bestDiff=99;
    while(true){
      int i=fc.indexOf("\"dt\":",pos); if(i<0)break;
      long dt=fc.substring(i+5).toInt();
      int next=fc.indexOf("\"dt\":",i+5);
      String entry=fc.substring(i,next<0?fc.length():next);
      time_t t=dt; struct tm et; localtime_r(&t,&et);
      if(et.tm_yday==tomorrowYday){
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
  if(!rain&&wx.fcWind<=3.0&&g<=6.0)return "DA SIE LATAC";
  if(!rain&&wx.fcWind<=4.5&&g<=9.0)return "GRANICZNIE";
  return rain?"DESZCZ":"ZA SILNY WIATR";
}

// ---------- WS2812 on GPIO4 (bit-bang, 80 MHz) ----------
static int ledBrightOverride=-1; // >=0: temporary brightness (alarm)
static void ws2812SendRaw(uint8_t r,uint8_t g,uint8_t b){
  int br=ledBrightOverride>=0?ledBrightOverride:cfg.ledBright;
  if(ledBrightOverride<0){ // night mode 23:00-06:00: LEDs off (alarm overrides)
    time_t now=time(nullptr);struct tm*lt=localtime(&now);
    if(lt&&lt->tm_year>120&&(lt->tm_hour>=23||lt->tm_hour<6))br=0;
  }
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
static void verdictLed(){
  if(!wx.fcOk)return;
  const char*v=flyVerdict();
  if(!strcmp(v,"DA SIE LATAC"))ws2812Send(0,180,0);
  else if(!strcmp(v,"GRANICZNIE"))ws2812Send(180,120,0);
  else ws2812Send(180,0,0);
}
static void handleBrightness(){
  if(server.hasArg("value")){
    cfg.ledBright=constrain(server.arg("value").toInt(),0,100);
    saveCfg();
    verdictLed();
  }
  server.send(200,"text/plain",String(cfg.ledBright));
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
static bool alarmWait(int ms){
  unsigned long t0=millis();
  while(millis()-t0<(unsigned long)ms){
    if(digitalRead(PIN_BUTTON))return true; // pressed -> snooze
    delay(10);
  }
  return false;
}
static void alarmRing(){
  ledBrightOverride=100; // full brightness during alarm
  fillRect(0,30,240,210,C_BLACK);
  drawCenter(90,"BUDZIK!",C_RED,5);
  char buf[16];snprintf(buf,sizeof buf,"%02d:%02d",cfg.alarmH,cfg.alarmM);
  drawCenter(150,buf,C_WHITE,4);
  const int notes[4]={880,1175,880,1175};
  bool snoozed=false;
  for(int rep=0;rep<3&&!snoozed;rep++){
    for(int i=0;i<4&&!snoozed;i++){
      noTone(PIN_BUZZER);
      if(i%2==0)ws2812Send(255,0,0); else ws2812Send(0,0,255);
      tone(PIN_BUZZER,notes[i],350);
      snoozed=alarmWait(420);
    }
    if(!snoozed){
      noTone(PIN_BUZZER);
      ws2812Send(0,0,0);
      snoozed=alarmWait(600);
    }
  }
  if(snoozed){
    snoozeUntil=time(nullptr)+cfg.snoozeMin*60;
    fillRect(0,30,240,210,C_BLACK);
    drawCenter(90,"DRZEMKA",C_YELLOW,4);
    char b2[24];snprintf(b2,sizeof b2,"+%d min",cfg.snoozeMin);
    drawCenter(150,b2,C_WHITE,3);
    delay(1500);
  }
  noTone(PIN_BUZZER);digitalWrite(PIN_BUZZER,LOW);
  ledBrightOverride=-1; // back to configured brightness
  // restore verdict color on all LEDs (send twice for reliability)
  if(wx.fcOk){
    const char*v=flyVerdict();
    for(int k=0;k<2;k++){
      if(!strcmp(v,"DA SIE LATAC"))ws2812Send(0,180,0);
      else if(!strcmp(v,"GRANICZNIE"))ws2812Send(180,120,0);
      else ws2812Send(180,0,0);
      delay(10);
    }
  }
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
static void drawClockBar(){
  fillRect(0,0,240,30,C_DARK);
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
}
static const char* windDir(int deg){
  static const char*dirs[8]={"N","NE","E","SE","S","SW","W","NW"};
  return dirs[((deg+22)%360)/45];
}
static void windArrow(int cx,int cy,int deg){
  // deg = direction wind comes FROM; arrow points where it blows TO
  float t=(deg+90)*PI/180.0;
  float ux=cos(t), uy=sin(t), px=-uy, py=ux;
  int tailX=cx-ux*14, tailY=cy-uy*14;
  int tipX=cx+ux*16, tipY=cy+uy*16;
  drawLine(tailX,tailY,tipX,tipY,C_YELLOW,4);
  // filled triangular head
  int bx=cx+ux*4, by=cy+uy*4;
  for(int i=0;i<=12;i++){
    float f=i/12.0;
    int hx=bx+ux*12*f, hy=by+uy*12*f;
    int hw=(1-f)*9;
    drawLine(hx+px*hw,hy+py*hw,hx-px*hw,hy-py*hw,C_YELLOW,2);
  }
}
static String cityShort(){
  String c=cfg.city; int i=c.indexOf(',');
  if(i>0)c=c.substring(0,i);
  c.toUpperCase();
  return c;
}
static void screenNow(){
  bool night=wx.icon.endsWith("n");
  fillRect(0,0,240,240,night?C_NAVY:C_BLACK);
  drawClockBar();
  drawCenter(36,cityShort().c_str(),C_GRAY,2);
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
  drawText(114,146,buf,C_GRAY,2);
  // wind + clouds bottom
  windArrow(30,192,wx.windDeg);
  snprintf(buf,sizeof buf,"wiatr %.1f m/s %s",wx.wind,windDir(wx.windDeg));
  drawText(56,178,buf,C_CYAN,2);
  if(wx.gust>0)snprintf(buf,sizeof buf,"porywy %.1f m/s",wx.gust);
  else snprintf(buf,sizeof buf,"CHM%d%% WILG%d%%",wx.clouds,wx.humidity);
  drawText(56,200,buf,C_GRAY,2);
}
static void screenTomorrow(){
  fillRect(0,0,240,240,C_BLACK);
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
  drawText(114,146,buf,C_GRAY,2);
  windArrow(30,186,wx.fcDeg);
  snprintf(buf,sizeof buf,"wiatr %.1f m/s %s",wx.fcWind,windDir(wx.fcDeg));
  drawText(56,172,buf,C_CYAN,2);
  if(wx.fcGust>0)snprintf(buf,sizeof buf,"porywy %.1f m/s",wx.fcGust);
  else snprintf(buf,sizeof buf,"CHM%d%%",wx.fcClouds);
  drawText(56,192,buf,C_GRAY,2);
  // flyability verdict (PPG): optimal steady<=3, gust<=6, no rain;
  // limits steady<=4.5, gust<=9, no rain
  const char*v=flyVerdict();
  const char*verdict; uint16_t vc;
  if(!strcmp(v,"DA SIE LATAC")){verdict="DA SIE LATAC!";vc=C_GREEN;}
  else if(!strcmp(v,"GRANICZNIE")){verdict="GRANICZNIE";vc=C_YELLOW;}
  else if(!strcmp(v,"DESZCZ")){verdict="DESZCZ - NIE LATAC";vc=C_RED;}
  else{verdict="ZA SILNY WIATR";vc=C_RED;}
  fillRect(0,214,240,26,vc);
  drawCenter(219,verdict,C_BLACK,2);
}
static void screenSunMoon(){
  fillRect(0,0,240,240,C_NAVY);
  drawClockBar();
  drawCenter(36,"SLONCE I KSIEZYC",C_GRAY,2);
  char buf[48];
  if(wx.sunrise&&wx.sunset){
    time_t sr=wx.sunrise,ss=wx.sunset;
    struct tm*a=localtime(&sr); int srH=a->tm_hour,srM=a->tm_min;
    struct tm*b=localtime(&ss);
    iconSun(40,84,16);
    snprintf(buf,sizeof buf,"%02d:%02d",srH,srM);
    drawText(84,62,buf,C_YELLOW,4);
    drawText(84,96,"wschod",C_GRAY,2);
    snprintf(buf,sizeof buf,"%02d:%02d",b->tm_hour,b->tm_min);
    drawText(84,122,buf,C_ORANGE,4);
    drawText(84,156,"zachod",C_GRAY,2);
    fillCircle(40,140,14,C_ORANGE);
  }
  double age=moonAge();
  iconMoonPhase(45,205,22,age);
  double illum=(1-cos(2*PI*age/29.53058867))/2*100;
  snprintf(buf,sizeof buf,"ksiezyc %.0f%%",illum);
  drawText(84,192,buf,C_LGRAY,2);
  snprintf(buf,sizeof buf,"wiek %.1f dnia",age);
  drawText(84,212,buf,C_GRAY,2);
}

// ---------- main ----------
void setup(){
  Serial.begin(115200);delay(200);
  Serial.println("\nFlyLokietek Weather Cube v0.9.0");
  tftInit();
  fillRect(0,0,240,240,C_BLACK);
  drawCenter(80,"FLYLOKIETEK",C_WHITE,3);
  drawCenter(120,"WEATHER CUBE",C_CYAN,3);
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
  server.on("/led",handleLed);
  server.on("/button",handleButton);
  server.on("/brightness",handleBrightness);
  updater.setup(&server,"/update");
  pinMode(PIN_BUTTON,INPUT_PULLDOWN_16);
  server.begin();
  ws2812Test();
  buzzerTest();
  lastFetch=millis()-600000;
}

static int screen=0;
static unsigned long lastScreen=0;
void loop(){
  server.handleClient();
  {
    static int lastBtn=0;
    int btn=digitalRead(PIN_BUTTON);
    if(btn&&!lastBtn){
      tone(PIN_BUZZER,1500,80);
      lastScreen=0; // force immediate redraw of next screen
    }
    lastBtn=btn;
  }
  if(apMode){delay(10);return;}
  static unsigned long lastClock=0;
  if(millis()-lastClock>1000){
    lastClock=millis();drawClockBar();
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
      lastScreen=0;
    }
    if(snoozeUntil&&now>=snoozeUntil){
      snoozeUntil=0;
      alarmRing();
      lastScreen=0;
    }
  }
  unsigned long fetchEvery=wx.ok?600000:60000; // 10 min / retry 60 s
  if(millis()-lastFetch>fetchEvery){
    lastFetch=millis();
    fetchWeather();
    if(wx.fcOk){
      const char*v=flyVerdict();
      if(!strcmp(v,"DA SIE LATAC"))ws2812Send(0,180,0);
      else if(!strcmp(v,"GRANICZNIE"))ws2812Send(180,120,0);
      else ws2812Send(180,0,0);
    }
    lastScreen=0;
  }
  if(millis()-lastScreen>8000){
    lastScreen=millis();
    switch(screen){
      case 0:screenNow();break;
      case 1:screenTomorrow();break;
      default:screenSunMoon();break;
    }
    screen=(screen+1)%3;
    time_t now=time(nullptr);struct tm*lt=localtime(&now);
    bool night=lt&&lt->tm_year>120&&(lt->tm_hour>=23||lt->tm_hour<6);
    analogWrite(PIN_BL,night?900:0);
  }
  delay(10);
}
