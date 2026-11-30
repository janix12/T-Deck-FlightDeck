#pragma once
#include "resource_usage.h"

static void chevron(int x,int y,uint16_t color,int direction=1){
  for(int i=0;i<=5;++i) {
    screen.drawFastHLine(x+direction*i,y-5+i,2,color);
    screen.drawFastHLine(x+direction*i,y+5-i,2,color);
  }
}

static void actionButton(int x,int y,int width,const char *title,bool focused){
  framedBox(x,y,width,32,7,land,focused?mint:grid);
  centeredLabel(x,y,width,32,title,ink);
}

static bool hardwareDetails;
static int instrumentFocus;
static void instrumentAction(int action){
  if(hardwareDetails || action==0)hardwareDetails=!hardwareDetails;
  else if(action==1)beep();
  else retryCard=true;
  dirty=true;
}

static void sensorCard(int index,const char *name,float reading,int decimals,const char *unit){
  const int x=5+index*104,w=102,y=36;
  const uint16_t accent=index==0?amber:index==1?mint:ink;
  framedBox(x,y,w,74,9,land,grid);
  const int cx=x+16,cy=y+17;
  if(index==0){
    screen.drawRoundRect(cx-2,cy-8,5,13,2,accent);
    screen.fillCircle(cx,cy+5,4,accent);
    screen.drawFastVLine(cx,cy-3,8,accent);
  }else if(index==1){
    screen.fillTriangle(cx,cy-8,cx-6,cy+1,cx+6,cy+1,accent);
    screen.fillCircle(cx,cy+2,6,accent);
    screen.drawPixel(cx-3,cy+3,land);
  }else{
    screen.drawCircle(cx,cy,7,accent);
    screen.drawLine(cx,cy,cx+4,cy-4,accent);
    screen.fillCircle(cx,cy,2,accent);
  }
  const int ux=x+w-10-labelWidth(unit,2);
  if(index==0)screen.drawCircle(ux-3,y+12,2,muted);
  label(ux,y+7,unit,muted);
  String value=number(reading,decimals);
  if(!english())value.replace('.',',');
  label(x+10,y+25,value,isfinite(reading)?ink:muted,labelWidth(value,4)<=w-18?4:2);
  label(x+10,y+51,name,muted);
}

static void hardwareRow(int y,const char *title,const String &value){
  label(12,y,title,muted,1);
  label(74,y-1,fitText(value,2,233),ink);
}

static void usageGauge(int index,const char *title,int percent,const String &detail){
  const int x=5+(index*313)/4,y=113,w=76;
  screen.fillRoundRect(x,y,w,36,5,land);
  label(x+4,y+3,title,ink,1);
  String value=percent<0?"--":String(percent)+"%";
  label(x+w-4-labelWidth(value,1),y+3,value,mint,1);
  screen.fillRect(x+4,y+16,w-8,3,grid);
  if(percent>0)screen.fillRect(x+4,y+16,max(1,(w-8)*percent/100),3,mint);
  centeredLabel(x,y+18,w,15,detail,muted,1);
}

static constexpr int hardwareButtonY=177,hardwareButtonHeight=24;

namespace mapUpdate { static String copyStatus(); }
static void storageRow(){
  constexpr int x=5,y=152,w=310,h=22;
  screen.fillRoundRect(x,y,w,h,5,land);
  label(12,y+4,"microSD",ink);
  bool known=sdOK && sdFreeBytes>=0 && volumeBytes;
  String value=mapUpdate::copyStatus();
  bool copying=value.length()!=0;
  if(!copying && known){
    bool gib=volumeMiB>=10240;
    auto amount=[&](uint64_t bytes){
      String s=gib?String(double(bytes)/1073741824.,1):String(uint32_t(bytes/1048576));
      if(!english())s.replace('.',',');
      return s;
    };
    value=String(tr("Szabad ","Free "))+amount(sdFreeBytes)+" / "+amount(volumeBytes)+(gib?" GiB":" MiB");
  }else if(!copying)value=!cardMiB?tr("Nincs kártya","No card"):!sdOK?tr("Kötethiba","Volume error"):
               storageNeedsScan?tr("Mérés...","Reading..."):tr("Olvasási hiba","Read error");
  if(!copying && sdOK && storageNeedsScan && spaceEntry && card.clusterCount())
    value=String(tr("Mérés ","Reading "))+unsigned(100ULL*spaceEntry/(card.clusterCount()+(card.fatType()==FAT_TYPE_EXFAT?0:2)))+"%";
  int right=x+w-7,left=right-labelWidth(value,2);
  label(left,y+4,value,known?ink:muted);
  int bar=left-81;
  if(!copying && known && bar>=14){
    screen.fillRect(74,y+9,bar,4,grid);
    int fill=int((uint64_t(sdFreeBytes)*bar)/volumeBytes);
    if(fill)screen.fillRect(74,y+9,fill,4,mint);
  }
}

static void diagnostics(){
  String gpsState=hasFix()?"FIX":lastSentence?tr("NMEA / fixre vár","NMEA / waiting for fix"):tr("Jelet keres","Searching");
  String storage=sdOK?String(volumeMiB)+" MiB":cardMiB?tr("FS hiba","FS error"):"--";
  if(hardwareDetails){
    label(9,34,tr("Hardveradatok","Hardware details"),mint);
    screen.fillRoundRect(5,56,310,143,7,land);
    hardwareRow(60,"I2C",busList);
    hardwareRow(80,"GPS","RX"+cfg[GPS_PIN]+"  "+String(activeRate)+"  "+gpsState);
    hardwareRow(100,tr("Tároló / táp","SD / power"),storage+"   "+number(voltage,2)+" V");
    hardwareRow(120,tr("Bevitel","Input"),String("GT911 ")+(touchOK?"OK":"--")+tr("   Bill. ","   Keys ")+(kbOK?"OK":"--"));
    hardwareRow(140,"LoRa / Mic",(radioOK?String(radioPackets)+tr(" csomag"," packets"):"--")+"   Mic "+(micOK?String(micPeak):"--"));
    hardwareRow(160,"Wi-Fi",WiFi.status()==WL_CONNECTED?WiFi.localIP().toString():wifiStatusText());
    hardwareRow(180,"ADS-B",String(budget.usedToday(time(nullptr)))+"/500 UTC   "+(WiFi.status()==WL_CONNECTED?String(WiFi.RSSI())+" dBm":"--"));
    actionButton(5,203,310,tr("Vissza","Back"),true);
    return;
  }
  sensorCard(0,tr("Hőmérséklet","Temperature"),temperature,1,"C");
  sensorCard(1,tr("Páratartalom","Humidity"),humidity,0,"%");
  sensorCard(2,tr("Légnyomás","Pressure"),pressure,1,"hPa");
  String sensors=sensor;
  if(ahtOK || shtOK){if(sensors=="--")sensors="";else sensors+="  /  ";sensors+=ahtOK?"AHT2x":"SHT3x";}
  auto ram=sampleHeap(MALLOC_CAP_INTERNAL),psram=sampleHeap(MALLOC_CAP_SPIRAM);
  usageGauge(0,"RAM",ram.percent(),String(ram.used/1024)+"/"+String(ram.total/1024)+" KiB");
  usageGauge(1,"PSRAM",psram.percent(),psram.total?String(psram.used/1048576.f,1)+"/"+String(psram.total/1048576.f,1)+" MiB":"--");
  for(unsigned i=0;i<2;i++){
    int percent=i<portNUM_PROCESSORS?coreLoad[i].percent.load(std::memory_order_relaxed):-1;
    usageGauge(2+i,i?"CPU 1":"CPU 0",percent,tr("1 mp átlag","1 s avg"));
  }
  storageRow();
  framedBox(5,hardwareButtonY,310,hardwareButtonHeight,7,land,instrumentFocus==0?mint:grid);
  label(13,hardwareButtonY+4,tr("Hardveradatok","Hardware details"),ink);
  label(132,hardwareButtonY+7,fitText(sensors,1,157),muted,1);
  chevron(298,hardwareButtonY+12,mint);
  actionButton(5,203,151,tr("Hangpróba [B]","Speaker [B]"),instrumentFocus==1);
  actionButton(162,203,153,tr("SD újra [R]","Retry SD [R]"),instrumentFocus==2);
}

// Visual order is independent of the preference keys stored on existing devices.
static constexpr Field settingsOrder[]={SSID,PASS,WIFI_LIST,ZONE,CLOCK,FW_UPDATE,
  LAT,LON,RANGE,PERIOD,BAUD,GPS_PIN,LANG,THEME,LIGHT,KEY_LIGHT,SAVER,MAP_STORAGE,LOGGING};
static_assert(sizeof(settingsOrder)/sizeof(*settingsOrder)==FIELDS,"Missing settings row");
static int settingsPosition(){
  for(int i=0;i<FIELDS;i++)if(settingsOrder[i]==field)return i;
  return 0;
}
static constexpr int settingsStart[]={0,6,12,17,FIELDS};
static constexpr int settingsGroups=sizeof(settingsStart)/sizeof(*settingsStart)-1;
static int settingsGroup(){
  int pos=settingsPosition(),group=0;
  while(group+1<settingsGroups && pos>=settingsStart[group+1])++group;
  return group;
}
static constexpr int settingsRowTop=52,settingsPitch=26;
static void settingIcon(int f,int x,int y,uint16_t color){
  if(f==WIFI_LIST || f==FW_UPDATE){chevron(x-2,y,color);return;}
  if(f==LANG || f==THEME || f==MAP_STORAGE){
    screen.drawFastHLine(x-5,y-3,10,color);screen.drawFastHLine(x-5,y+3,10,color);
    screen.fillTriangle(x+5,y-6,x+5,y,x+8,y-3,color);
    screen.fillTriangle(x-5,y,x-5,y+6,x-8,y+3,color);return;
  }
  if(f==LOGGING){
    bool enabled=cfg[LOGGING]=="1";
    screen.drawRoundRect(x-9,y-5,19,11,5,color);screen.fillCircle(x+(enabled?4:-4),y,3,color);return;
  }
  screen.drawLine(x-4,y+3,x+3,y-4,color);screen.drawLine(x-3,y+4,x+4,y-3,color);
  screen.fillTriangle(x-5,y+2,x-2,y+5,x-6,y+6,color);screen.drawLine(x+4,y-6,x+6,y-4,color);
}
static void settingsList(){
  int group=settingsGroup();
  const char *title=group==0?tr("Kapcsolat és rendszer","Network and system"):
                    group==1?tr("Térkép és GPS","Map and GPS"):group==2?tr("Kijelző és eszköz","Display and device"):tr("Tárhely","Storage");
  label(10,32,title,mint);
  for(int row=0;settingsStart[group]+row<settingsStart[group+1];row++){
    Field f=settingsOrder[settingsStart[group]+row];int y=settingsRowTop+row*settingsPitch;
    bool current=field==f;
    screen.fillRoundRect(5,y,310,24,5,current?grid:land);
    if(current)screen.fillRoundRect(8,y+5,3,14,1,mint);
    String value=f==LOGGING?(cfg[f]=="1"?tr("Be","On"):tr("Ki","Off")):valueFor(f);
    const char *name=f==LOGGING?tr("SD-naplózás","SD logging"):fieldLabel(f);
    label(16,y+3,fitText(name,2,137),ink);
    int font=labelWidth(value,2)<=132?2:1;
    value=fitText(value,font,132);
    int w=labelWidth(value,font);
    centeredLabel(285-w,y,w,24,value,current?ink:muted,font);
    settingIcon(f,301,y+12,current?mint:muted);
  }
  pill(5,212,50,25);chevron(31,224,mint,-1);
  centeredLabel(55,212,210,25,String(group+1)+" / "+String(settingsGroups),muted);
  pill(265,212,50,25);chevron(286,224,mint);
}
