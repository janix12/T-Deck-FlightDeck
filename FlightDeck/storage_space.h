#pragma once
#include <stdint.h>

// One chunk starts at a sector boundary. ExFAT bit 0 describes cluster 2.
// In FAT16/32 the first two entries are reserved.
inline uint32_t freeInSpaceChunk(const uint8_t *data,uint8_t type,uint32_t first,uint32_t count){
  uint32_t free=0;
  if(type==64){
    for(uint32_t i=0;i<count;i++)if(!(data[i/8]&(1u<<(i%8))))++free;
  }else{
    const unsigned stride=type==16?2:4;
    for(uint32_t i=first?0:2;i<count;i++){
      const uint8_t *p=data+i*stride;
      if(p[0]==0 && p[1]==0 && (stride==2 || (p[2]==0 && !(p[3]&15))))++free;
    }
  }
  return free;
}
