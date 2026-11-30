#include "../FlightDeck/storage_space.h"
#include <cassert>

int main(){
  const uint8_t fat16[]={0,0,0,0,0,0,0xff,0xff,0,0};
  assert(freeInSpaceChunk(fat16,16,0,5)==2);
  assert(freeInSpaceChunk(fat16,16,256,3)==3);
  const uint8_t fat32[]={0,0,0,0,0,0,0,0,0,0,0,0xf0,0,0,0,1,0,0,0,0};
  assert(freeInSpaceChunk(fat32,32,0,5)==2);
  assert(freeInSpaceChunk(fat32+8,32,128,2)==1);
  const uint8_t bitmap[]={0xf1,0xf4};
  assert(freeInSpaceChunk(bitmap,64,0,8)==3);
  assert(freeInSpaceChunk(bitmap,64,0,11)==5);
}
