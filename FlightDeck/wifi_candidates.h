#pragma once
#include "saved_wifi.h"

struct WifiCandidate {
  uint8_t profile,channel,auth,bssid[6];
  int8_t rssi;
};

// Arduino's scan result getters take an 8-bit index. Copy matching rows before
// releasing the scan, so a failed association can try another AP immediately.
struct WifiCandidates {
  WifiCandidate rows[256];
  unsigned count=0,seen=0,tried=0;
  void clear(){count=seen=tried=0;}
  void add(int profile,int channel,int auth,const uint8_t *bssid,int rssi,bool compatible){
    if(profile<0)return;
    seen|=1u<<profile;
    if(!compatible || !bssid || count>=256)return;
    auto &ap=rows[count++];
    ap.profile=profile;ap.channel=channel;ap.auth=auth;ap.rssi=rssi;
    memcpy(ap.bssid,bssid,6);
  }
  bool take(int preferred,WifiCandidate &next){
    if(!count)return false;
    auto rank=[&](const WifiCandidate &ap){
      int fresh=(tried&(1u<<ap.profile))?0:1;
      return fresh*512+(ap.profile==preferred?256:0)+ap.rssi;
    };
    unsigned best=0;
    for(unsigned i=1;i<count;i++)if(rank(rows[i])>rank(rows[best]))best=i;
    next=rows[best];rows[best]=rows[--count];tried|=1u<<next.profile;
    return true;
  }
  int unseenProfile(int count,int &cursor) const{
    for(int n=0;n<count;n++){
      int i=(cursor+n)%count;
      if(!(seen&(1u<<i))){cursor=(i+1)%count;return i;}
    }
    return -1;
  }
};
