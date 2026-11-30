#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include "../FlightDeck/saved_wifi.h"

// Script the radio and monotonic clock; run the same policy as the ESP32 loop.
struct Text:std::string {using std::string::string;bool isEmpty()const{return empty();}};
enum {SSID,PASS};
enum {WL_DISCONNECTED,WL_CONNECTED,WIFI_FAST_SCAN,WIFI_ALL_CHANNEL_SCAN};
constexpr int WIFI_SCAN_RUNNING=-1,WIFI_SCAN_FAILED=-2,ESP_OK=0;
static uint32_t now=100;
static uint32_t millis(){return now;}
static bool due(uint32_t n,uint32_t at){return int32_t(n-at)>=0;}
struct {template<class... Args>void printf(const char*,Args...){} } Serial;
static WifiBook wifiBook;
static Text cfg[2];
static bool busy,choosingNetwork;
static int networkIndex;
static void useProfile(int i){cfg[SSID]=wifiBook.entries[i].ssid;cfg[PASS]=wifiBook.entries[i].password;}
static bool matchesSecurity(int auth,const char *pass){return auth==(*pass?1:0);}
struct Ap {Text name;int channel,auth,rssi;uint8_t id[6];};
struct wifi_ap_record_t {int rssi,authmode;uint8_t bssid[6];};
static wifi_ap_record_t current{-80,1,{1}};
static int esp_wifi_sta_get_ap_info(wifi_ap_record_t *out){*out=current;return ESP_OK;}
struct Radio {
  std::vector<Ap> rows;
  int state=WL_DISCONNECTED,scan=WIFI_SCAN_FAILED,scans=0,dwell=0,joins=0,lastChannel=0,method=0;
  Text target,onlineName;uint8_t lastId=0;
  int status(){return state;}
  int scanComplete(){return scan;}
  void scanDelete(){rows.clear();if(scan!=WIFI_SCAN_RUNNING)scan=WIFI_SCAN_FAILED;}
  int scanNetworks(bool,bool,bool,unsigned ms){++scans;dwell=ms;return scan=WIFI_SCAN_RUNNING;}
  void disconnect(bool,bool){state=WL_DISCONNECTED;}
  void setScanMethod(int m){method=m;}
  int begin(const char *ssid,const char*,int ch,const uint8_t *id){
    ++joins;target=ssid;lastChannel=ch;lastId=id?id[0]:0;return state;
  }
  Text SSID(int i){return rows[i].name;}
  Text SSID(){return onlineName;}
  const uint8_t *BSSID(int i){return rows[i].id;}
  int RSSI(int i){return rows[i].rssi;}
  int RSSI(){return current.rssi;}
  int encryptionType(int i){return rows[i].auth;}
  int channel(int i){return rows[i].channel;}
} WiFi;
#include "../FlightDeck/wifi_connection.h"

static void reset(){
  current={-80,1,{1}};
  WiFi=Radio{};associated=false;choosingNetwork=false;wifiBook={};
  wifiBook.put("second","password");wifiBook.put("third","");wifiBook.put("preferred","password");
  useProfile(wifiBook.preferred);network();networkProbe();
  assert(WiFi.scans==1 && WiFi.joins==0 && WiFi.dwell==140);
}
static void complete(std::initializer_list<Ap> rows){
  WiFi.rows=rows;WiFi.scan=int(rows.size());networkProbe();
}
int main(){
  reset();
  complete({{"second",11,1,-87,{2}},{"third",3,0,-65,{3}},{"preferred",2,0,-35,{1}}});
  assert(WiFi.target=="third" && WiFi.lastId==3 && WiFi.method==WIFI_FAST_SCAN);
  disconnectReason=202;now+=350;networkProbe();
  assert(WiFi.target=="second" && WiFi.lastId==2 && WiFi.scans==1);
  associated=true;associatedAt=now;now+=9000;networkProbe();
  assert(WiFi.joins==2 && WiFi.scans==1); // DHCP may outlast association timeout.
  WiFi.onlineName="second";WiFi.state=WL_CONNECTED;current.bssid[0]=2;networkProbe();
  assert(!joining && wifiLink.load()==WifiLink::online);

  reset();
  complete({});now+=349;networkProbe();assert(WiFi.scans==1);
  now++;networkProbe();assert(WiFi.scans==2 && WiFi.dwell==300);
  complete({{"second",13,1,-90,{4}}});assert(WiFi.target=="second" && WiFi.joins==1);

  reset();
  complete({{"second",1,1,-50,{1}},{"preferred",11,1,-80,{2}},{"preferred",6,1,-65,{3}}});
  assert(WiFi.target=="preferred" && WiFi.lastId==3);
  now+=8000;networkProbe();assert(WiFi.target=="second");
  now+=8000;networkProbe();assert(WiFi.target=="preferred" && WiFi.lastId==2);

  reset();complete({});now+=350;networkProbe();complete({});
  assert(WiFi.joins==1 && WiFi.target=="preferred" && !WiFi.lastId);
  now+=8000;networkProbe();complete({});assert(WiFi.target=="second");
  reset();WiFi.scan=WIFI_SCAN_FAILED;networkProbe();now+=350;networkProbe();
  assert(WiFi.scans==2 && WiFi.joins==0);
  openNetworkPicker();networkProbe();assert(choosingNetwork && WiFi.scans==2);
  choosingNetwork=false;network(true);assert(WiFi.target=="preferred");
  reset();complete({{"second",11,1,-70,{2}}});
  associated=true;associatedAt=now;now+=29999;networkProbe();assert(WiFi.scans==1);
  now++;networkProbe();assert(WiFi.scans==2);
  reset();complete({{"second",11,1,-80,{1}}});
  WiFi.onlineName="second";WiFi.state=WL_CONNECTED;associated=true;networkProbe();
  now+=16000;networkProbe();assert(probePending);
  complete({{"third",6,0,-30,{7}},{"second",11,1,-80,{1}},{"second",6,1,-64,{6}}});
  assert(WiFi.target=="second" && WiFi.lastId==6 && joining);
  networkProbe();assert(joining); // The old AP can still report connected mid-handover.
  current.bssid[0]=6;networkProbe();assert(!joining);
  assert(wifiBook.preferred==2);
  puts("PASS saved networks, missed scan, fallback, DHCP, mesh, hidden SSIDs, manual selection");
}
