#pragma once
#include <PNGdec.h>
#undef local
#include "firmware_version.h"

extern "C" const uint8_t flightdeck_splash_png[],flightdeck_splash_end[];
static uint32_t splashUntil;
static int splashRow(PNGDRAW *row){
  if(row->iPixelType!=PNG_PIXEL_TRUECOLOR || row->iBpp!=8 || row->iWidth!=320)return 0;
  const uint8_t *p=row->pPixels;
  for(int x=0;x<320;++x,p+=3)screen.drawPixel(x,row->y,screen.color565(p[0],p[1],p[2]));
  return 1;
}
static void showSplash(){
  screen.fillSprite(TFT_BLACK);
  void *space=ps_malloc(sizeof(PNG));
  bool drawn=false;
  if(space){
    PNG *png=new(space) PNG;
    if(png->openFLASH(const_cast<uint8_t*>(flightdeck_splash_png),
                      flightdeck_splash_end-flightdeck_splash_png,splashRow)==PNG_SUCCESS){
      drawn=png->decode(nullptr,0)==PNG_SUCCESS;png->close();
    }
    png->~PNG();free(space);
  }
  screen.setTextColor(TFT_WHITE);
  if(!drawn)screen.drawString("FlightDeck",12,165,4);
  screen.drawString("v" FW_VERSION,13,211,2);
  screen.pushSprite(0,0);
  splashUntil=millis()+6000;
}
