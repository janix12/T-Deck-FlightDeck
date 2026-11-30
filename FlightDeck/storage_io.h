#pragma once
#include <atomic>

// One request at a time. Only the loop task publishes results and owns the
// live atlas/UI. The worker owns the filesystem for the duration of the call.
static void serviceInterface();
namespace storageIO {
struct Request { void (*invoke)(void*); void *context; };
static QueueHandle_t queue;
static SemaphoreHandle_t completed, bus;
static bool active;
static std::atomic<bool> framePending{false};
static std::atomic<uint32_t> payloadBytes{0};
static void worker(void*){
  Request job;
  for(;;)if(xQueueReceive(queue,&job,portMAX_DELAY)==pdTRUE){
    job.invoke(job.context);
    xSemaphoreGive(completed);
  }
}
static bool start(){
  bus=xSemaphoreCreateMutex();
  completed=xSemaphoreCreateBinary();
  queue=xQueueCreate(1,sizeof(Request));
  return bus && completed && queue &&
    xTaskCreatePinnedToCore(worker,"sd-io",12288,nullptr,tskIDLE_PRIORITY+1,nullptr,0)==pdPASS;
}
static bool ready;
template<class F> static bool run(const char *step,F fn,bool quiet=false){
  if(!ready || active)return false;
  bool result=false;
  auto invoke=[&](){result=fn();};
  Request job{[](void *p){(*static_cast<decltype(invoke)*>(p))();},&invoke};
  uint32_t startAt=millis(),reportAt=startAt;
  const uint32_t initialBytes=payloadBytes.load();
  uint32_t lastBytes=initialBytes;
  if(!quiet)Serial.printf("SD begin step=%s\n",step);
  active=true;
  xQueueSend(queue,&job,portMAX_DELAY);
  while(xSemaphoreTake(completed,pdMS_TO_TICKS(2))!=pdTRUE){
    uint32_t now=millis();
    if(now-reportAt>=2000){
      reportAt=now;
      uint32_t bytes=payloadBytes.load();
      Serial.printf("SD %s step=%s elapsed_ms=%lu spi_bytes=%lu\n",bytes==lastBytes?"waiting":"progress",
                    step,(unsigned long)(now-startAt),(unsigned long)(bytes-initialBytes));
      lastBytes=bytes;
    }
    serviceInterface();
  }
  active=false;
  if(!quiet || !result || millis()-startAt>=1000)
    Serial.printf("SD end step=%s ok=%d elapsed_ms=%lu\n",step,result,(unsigned long)(millis()-startAt));
  return result;
}

// The LCD and SD share pins. Give the UI a chance to send a queued frame
// between physical SD transactions, even inside a long FAT allocation scan.
class CardSpi : public SdSpiBaseClass {
  uint32_t hz=400000;
  uint32_t yieldedAt=0;
public:
  void begin(SdSpiConfig) override {}
  void setSckSpeed(uint32_t speed) override {hz=speed;}
  void activate() override {
    xSemaphoreTake(bus,portMAX_DELAY);
    SPI.beginTransaction(SPISettings(hz,MSBFIRST,SPI_MODE0));
  }
  void deactivate() override {
    SPI.endTransaction();xSemaphoreGive(bus);
    if(framePending.load()){
      // A display transfer is waiting. Leave the bus free across UI polls.
      for(unsigned i=0;i<12 && framePending.load();i++)vTaskDelay(1);
    }else if(millis()-yieldedAt>=20){
      yieldedAt=millis();
      vTaskDelay(1);
    }
  }
  uint8_t receive() override {return SPI.transfer(0xff);}
  uint8_t receive(uint8_t *dst,size_t n) override {
    // The ESP32 HAL bulk path uses 32-bit loads/stores. CID and user
    // buffers need not be aligned.
    if((uintptr_t(dst)&3)==0)SPI.transferBytes(nullptr,dst,n);
    else for(size_t i=0;i<n;i++)dst[i]=receive();
    payloadBytes.fetch_add(n,std::memory_order_relaxed);return 0;
  }
  void send(uint8_t b) override {SPI.transfer(b);}
  void send(const uint8_t *src,size_t n) override {
    if(((uintptr_t(src)|n)&3)==0)SPI.writeBytes(src,n);
    else for(size_t i=0;i<n;i++)send(src[i]);
    payloadBytes.fetch_add(n,std::memory_order_relaxed);
  }
};
static CardSpi spi;
}
