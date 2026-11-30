#pragma once
#include "wifi_candidates.h"

static uint32_t lastNetAttempt,lastSignalCheck,weakSince,lastRoamScan,nextScanAt,scanStartedAt;
static std::atomic<uint8_t> disconnectReason{0};
static std::atomic<bool> associated{false};
static std::atomic<uint32_t> associatedAt{0};
enum class WifiLink : uint32_t { offline,connecting,retrying,online };
static std::atomic<WifiLink> wifiLink{WifiLink::offline};
static bool wifiAttempted,joining,probePending,securityMismatch,tryUnseen;
static unsigned scanRound;
static int hiddenCursor,seenNetworks=-1,matchingChannel,matchingAuth=-1;
static WifiCandidates candidates;
static uint8_t joiningBssid[6];
static bool pinnedJoin;
static bool joinedTarget(){
  if(WiFi.SSID()!=cfg[SSID])return false;
  wifi_ap_record_t ap{};
  return !pinnedJoin || (esp_wifi_sta_get_ap_info(&ap)==ESP_OK && !memcmp(ap.bssid,joiningBssid,6));
}

static WifiLink currentWifiLink(){
  if(cfg[SSID].isEmpty())return WifiLink::offline;
  WifiLink phase=wifiLink.load();
  if(phase==WifiLink::online)return WiFi.status()==WL_CONNECTED?phase:WifiLink::offline;
  if(associated && phase==WifiLink::offline)return WifiLink::retrying;
  return phase;
}
static void connectWifi(int channel=0,const uint8_t *bssid=nullptr){
  lastNetAttempt=millis();joining=true;pinnedJoin=bssid!=nullptr;
  if(bssid)memcpy(joiningBssid,bssid,6);
  disconnectReason=0;
  wifiLink.store(wifiAttempted?WifiLink::retrying:WifiLink::connecting);
  wifiAttempted=true;
  // With a known BSSID and channel, stop the driver's scan at the first match.
  WiFi.setScanMethod(bssid?WIFI_FAST_SCAN:WIFI_ALL_CHANNEL_SCAN);
  const auto status=WiFi.begin(cfg[SSID].c_str(),cfg[PASS].isEmpty()?nullptr:cfg[PASS].c_str(),channel,bssid);
  if(status==WL_CONNECTED && joinedTarget())wifiLink.store(WifiLink::online);
}
static int startScan(unsigned dwell=300){
  if(WiFi.scanComplete()==WIFI_SCAN_RUNNING)return WIFI_SCAN_RUNNING;
  if(WiFi.status()!=WL_CONNECTED)WiFi.disconnect(false,false);
  return WiFi.scanNetworks(true,true,false,dwell);
}
static void openNetworkPicker(){
  // The picker owns the driver's scan results until it closes.
  candidates.clear();tryUnseen=false;probePending=false;joining=false;
  nextScanAt=millis();scanRound=0;
  startScan();networkIndex=0;choosingNetwork=true;
}
static void network(bool explicitJoin=false){
  candidates.clear();tryUnseen=false;probePending=false;joining=false;
  WiFi.scanDelete();
  weakSince=0;scanRound=0;nextScanAt=millis();hiddenCursor=wifiBook.preferred;
  seenNetworks=-1;matchingChannel=0;matchingAuth=-1;securityMismatch=false;
  wifiAttempted=false;disconnectReason=0;
  if(cfg[SSID].isEmpty()){wifiLink.store(WifiLink::offline);WiFi.disconnect(false,false);}
  else if(explicitJoin)connectWifi();
  else wifiLink.store(WifiLink::connecting);
}
static void tryNextNetwork(){
  WifiCandidate ap;
  if(candidates.take(wifiBook.preferred,ap)){
    useProfile(ap.profile);matchingChannel=ap.channel;matchingAuth=ap.auth;securityMismatch=false;
    Serial.printf("WiFi auto join profile=%u channel=%u rssi=%d\n",ap.profile+1,ap.channel,ap.rssi);
    connectWifi(ap.channel,ap.bssid);
    return;
  }
  if(tryUnseen){
    tryUnseen=false;
    int i=candidates.unseenProfile(wifiBook.count,hiddenCursor);
    if(i>=0){
      useProfile(i);matchingChannel=0;matchingAuth=-1;
      Serial.printf("WiFi auto directed profile=%d\n",i+1);
      connectWifi();
    }
  }
}
static void scheduleScan(uint32_t now){
  // First miss gets a prompt second pass with a longer channel dwell. Cap
  // the rate of further scans when away from all saved networks.
  const uint32_t delays[]={350,1000,2500,6000,15000};
  nextScanAt=now+delays[std::min(scanRound,5u)-1];
}
static void finishNetworkScan(int count,bool connected){
  seenNetworks=count;probePending=false;candidates.clear();securityMismatch=false;
  wifi_ap_record_t current{};
  if(connected && (esp_wifi_sta_get_ap_info(&current)!=ESP_OK || current.rssi>-75)){
    WiFi.scanDelete();return;
  }
  for(int j=0;j<count && j<256;j++){
    int i=wifiBook.find(WiFi.SSID(j).c_str());
    if(i<0)continue;
    int auth=WiFi.encryptionType(j);
    bool compatible=matchesSecurity(auth,wifiBook.entries[i].password);
    if(!compatible && cfg[SSID]==wifiBook.entries[i].ssid)securityMismatch=true;
    const uint8_t *id=WiFi.BSSID(j);
    int rssi=WiFi.RSSI(j);
    if(connected && (cfg[SSID]!=wifiBook.entries[i].ssid || !id || auth!=current.authmode ||
                     !memcmp(id,current.bssid,6) || rssi<current.rssi+10))continue;
    candidates.add(i,WiFi.channel(j),auth,id,rssi,compatible);
  }
  WiFi.scanDelete();
  if(!connected){
    scanRound=std::min(scanRound+1,5u);
    scheduleScan(millis());
    tryUnseen=count>=0 && scanRound>=2;
    Serial.printf("WiFi auto scan ms=%lu found=%d saved_aps=%u\n",
                  (unsigned long)(millis()-scanStartedAt),count,candidates.count);
  }
  tryNextNetwork();
}
static void networkProbe(){
  if(choosingNetwork || cfg[SSID].isEmpty())return;
  uint32_t now=millis();
  bool connected=WiFi.status()==WL_CONNECTED;
  if(probePending){
    int count=WiFi.scanComplete();
    if(count!=WIFI_SCAN_RUNNING)finishNetworkScan(count,connected);
    return;
  }
  if(connected && (!joining || joinedTarget())){
    if(joining){
      Serial.printf("WiFi auto online boot_ms=%lu join_ms=%lu\n",(unsigned long)now,(unsigned long)(now-lastNetAttempt));
      wifiLink.store(WifiLink::online);joining=false;
    }
    candidates.clear();tryUnseen=false;scanRound=0;nextScanAt=now;
    if(now-lastSignalCheck<2000)return;
    lastSignalCheck=now;
    if(WiFi.RSSI()>-75){weakSince=0;return;}
    if(!weakSince)weakSince=now;
    if(now-weakSince<15000 || (lastRoamScan && now-lastRoamScan<90000) || busy)return;
    lastRoamScan=now;
  }else{
    weakSince=0;
    if(associated && !connected){
      if(now-associatedAt.load()<30000)return;
      WiFi.disconnect(false,false);associated=false;joining=false;
    }
    if(joining){
      uint32_t elapsed=now-lastNetAttempt;
      if(elapsed<8000 && !(elapsed>=300 && disconnectReason.load()!=0))return;
      WiFi.disconnect(false,false);joining=false;
    }
    if(candidates.count || tryUnseen){
      tryNextNetwork();
      if(joining)return;
    }
    if(!due(now,nextScanAt))return;
  }
  scanStartedAt=now;
  probePending=startScan((connected || scanRound)?300:140)==WIFI_SCAN_RUNNING;
  if(!probePending)finishNetworkScan(WIFI_SCAN_FAILED,connected);
}
