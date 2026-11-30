#pragma once
#include <Wire.h>
#include <HWCDC.h>
#include <SPI.h>
#include <SdFat.h>
#include <TFT_eSPI.h>
#include <TouchDrvGT911.hpp>
#include <RadioLib.h>
#include <TinyGPS++.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BME280.h>
#include <Adafruit_BMP3XX.h>
#include <Adafruit_DPS310.h>
#include <Adafruit_SHT31.h>
#include <driver/i2s.h>
#include <es7210.h>
#include "board.h"
#include "storage_io.h"

static TFT_eSPI panel;
static TFT_eSprite screen(&panel);
#include "splash.h"
struct ScreenRect {int x,y,w,h;};
static bool sdInputPending;
static uint32_t sdInputAt;
static void presentScreen(const ScreenRect *rects=nullptr,int count=0){
  // A bounded mutex wait lets FreeRTOS boost the SD bus owner when needed.
  if(!storageIO::bus || xSemaphoreTake(storageIO::bus,1)==pdTRUE){
    if(!rects || storageIO::framePending)screen.pushSprite(0,0);
    else for(int i=0;i<count;i++){
      const ScreenRect &r=rects[i];
      screen.pushSprite(r.x,r.y,r.x,r.y,r.w,r.h);
    }
    if(storageIO::bus)xSemaphoreGive(storageIO::bus);
    storageIO::framePending=false;
    if(sdInputPending){
      Serial.printf("SD UI frame_ms=%lu\n",(unsigned long)(millis()-sdInputAt));
      sdInputPending=false;
    }
  }else storageIO::framePending=true;
}
class TouchPanel : public TouchDrvGT911 {
public:
  // A quiet GT911 between reports is still the same gesture. Only a ready
  // report with zero contacts marks the release. Read before acknowledging.
  bool readReport(bool &down,int16_t &x,int16_t &y){
    uint8_t reg[]={highByte(GT911_POINT_INFO),lowByte(GT911_POINT_INFO),0};
    uint8_t data[6]; // status, first contact ID, X and Y (little-endian)
    if(writeThenRead(reg,2,data,sizeof(data))!=DEV_WIRE_NONE || !GT911_GET_BUFFER_STATUS(data[0]))return false;
    if(writeBuffer(reg,sizeof(reg))!=DEV_WIRE_NONE)return false;
    unsigned count=GT911_GET_POINT(data[0]);
    if(count>5)return false;
    down=count!=0;
    if(down){
      x=data[2]|(data[3]<<8);y=data[4]|(data[5]<<8);
      updateXY(1,&x,&y);x=constrain(x,0,319);y=constrain(y,0,239);
    }
    return true;
  }
};
static TouchPanel touch;
static SX1262 radio = new Module(RADIO_CS_PIN,RADIO_DIO1_PIN,RADIO_RST_PIN,RADIO_BUSY_PIN);
static TinyGPSPlus gps;
static Adafruit_BMP280 bmp;
static Adafruit_BME280 bme;
static Adafruit_BMP3XX bmp3;
static Adafruit_DPS310 dps;
static Adafruit_SHT31 sht;
static SdFs card;
static uint32_t cardMiB,volumeMiB;
static uint64_t volumeBytes;
static int64_t sdFreeBytes=-1;
static bool storageNeedsScan;
static uint32_t spaceEntry,freeClusters,spaceStarted,spaceReported;
static bool ahtPresent,ahtOK;
static uint32_t ahtStarted;
static float ahtTemp=NAN,ahtRH=NAN;
static bool sdOK, touchOK, kbOK, radioOK, micOK, speakerOK, shtOK;
static void invalidateSpace(){
  spaceEntry=0;freeClusters=0;sdFreeBytes=-1;storageNeedsScan=sdOK;
}
static int radioPackets, micPeak;
static float voltage, temperature=NAN, pressure=NAN, humidity=NAN;
static float batteryEstimateV=NAN;
static bool externalPower;
// Approximate single-cell Li-ion charge from terminal voltage, in 10% steps.
static int batteryPercent(float volts){
  if(!isfinite(volts) || volts<2.5f || volts>4.30f)return -1;
  constexpr int mv[]={3100,3300,3420,3530,3630,3720,3800,3890,3990,4050,4190};
  const int measured=lroundf(volts*1000);
  if(measured<=mv[0])return 0;
  for(int i=1;i<11;++i){
    if(measured<=mv[i]){
      const int span=mv[i]-mv[i-1];
      return (i-1)*10+((measured-mv[i-1])*10+span/2)/span;
    }
  }
  return 100;
}
static String sensor="--", busList, unknownBarometer;
static const int ballPins[] = {BOARD_TBOX_G02,BOARD_TBOX_G01,BOARD_TBOX_G04,BOARD_TBOX_G03,BOARD_BOOT_PIN};

static bool responds(int addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}
static int regByte(int addr, uint8_t reg) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) || Wire.requestFrom(addr,1)!=1) return -1;
  return Wire.read();
}
static void detectSensors() {
  for (int a=8; a<120; ++a) if (responds(a)) {
    char hex[5]; snprintf(hex,sizeof(hex),"%02X ",a); busList+=hex;
  }
  for (int a : {0x76,0x77}) {
    if (!responds(a)) continue;
    int id=regByte(a,0xd0);
    if (id==0x60 && bme.begin(a)) sensor="BME280";
    else if (id==0x58 && bmp.begin(a)) sensor="BMP280";
    else if ((regByte(a,0)==0x50 || regByte(a,0)==0x60) && bmp3.begin_I2C(a)) sensor="BMP3xx";
    else if (regByte(a,0x0d)==0x10 && dps.begin_I2C(a)) sensor="DPS310";
    if (sensor!="--") break;
    char detail[64];
    snprintf(detail,sizeof(detail),"addr=%02x d0=%02x reg00=%02x reg0d=%02x",a,id,regByte(a,0),regByte(a,0x0d));
    unknownBarometer=detail;
  }
  for (int a : {0x44,0x45}) if (responds(a) && sht.begin(a)) { shtOK=true; break; }
  ahtPresent=responds(0x38);
  if(ahtPresent && Wire.requestFrom(0x38,1)==1 && !(Wire.read()&8)){
    const uint8_t init[]={0xbe,8,0};
    Wire.beginTransmission(0x38); Wire.write(init,sizeof(init)); Wire.endTransmission(); delay(10);
  }
}
static void readAht(){
  if(!ahtStarted || millis()-ahtStarted<85) return;
  uint8_t data[7];
  if(Wire.requestFrom(0x38,7)!=7){ ahtStarted=0; return; }
  for(auto &b:data) b=Wire.read();
  if((data[0]&0x80) && millis()-ahtStarted<200) return;
  ahtStarted=0;
  uint8_t crc=0xff;
  for(int i=0;i<6;i++){
    crc ^= data[i];
    for(int bit=0;bit<8;bit++) crc=(crc&0x80)?(crc<<1)^0x31:crc<<1;
  }
  if((data[0]&0x88)!=8 || crc!=data[6]){ahtOK=false;return;}
  uint32_t rawH=(uint32_t(data[1])<<12)|(uint32_t(data[2])<<4)|(data[3]>>4);
  uint32_t rawT=(uint32_t(data[3]&15)<<16)|(uint32_t(data[4])<<8)|data[5];
  ahtTemp=rawT*(200.f/1048576)-50; ahtRH=rawH*(100.f/1048576);
  temperature=ahtTemp; humidity=ahtRH; ahtOK=true;
}
static void sampleEnvironment() {
  if (sensor=="BMP280") { temperature=bmp.readTemperature(); pressure=bmp.readPressure()/100.f; }
  if (sensor=="BME280") { temperature=bme.readTemperature(); pressure=bme.readPressure()/100.f; humidity=bme.readHumidity(); }
  if (sensor=="BMP3xx" && bmp3.performReading()) { temperature=bmp3.temperature; pressure=bmp3.pressure/100.f; }
  if (sensor=="DPS310" && dps.temperatureAvailable() && dps.pressureAvailable()) {
    sensors_event_t t,p; if(dps.getEvents(&t,&p)) {temperature=t.temperature; pressure=p.pressure;}
  }
  if (shtOK) { temperature=sht.readTemperature(); humidity=sht.readHumidity(); }
  if(ahtPresent){
    if(ahtOK){temperature=ahtTemp;humidity=ahtRH;}
    const uint8_t measure[]={0xac,0x33,0};
    Wire.beginTransmission(0x38); Wire.write(measure,sizeof(measure));
    if(Wire.endTransmission()==0) ahtStarted=millis();
  }
  uint32_t mv=0;
  for(int i=0;i<8;i++) mv+=analogReadMilliVolts(BOARD_BAT_ADC);
  voltage=mv*0.00025f;
  // BAT_ADC follows the switched supply. A powered USB host sends SOFs;
  // a power-only adapter can also lift the rail above the single-cell range.
  externalPower=HWCDC::isPlugged() || (voltage>(externalPower?4.26f:4.30f) && voltage<=5.5f);
  if(externalPower || batteryPercent(voltage)<0)batteryEstimateV=NAN;
  else if(!isfinite(batteryEstimateV))batteryEstimateV=voltage;
  else batteryEstimateV+=(voltage-batteryEstimateV)*0.2f;
}

static bool startI2S(i2s_port_t port,bool input) {
  i2s_config_t cfg{};
  cfg.mode=i2s_mode_t(I2S_MODE_MASTER|(input?I2S_MODE_RX:I2S_MODE_TX));
  cfg.sample_rate=16000; cfg.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format=input?I2S_CHANNEL_FMT_ALL_LEFT:I2S_CHANNEL_FMT_ONLY_LEFT;
  cfg.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1; cfg.dma_buf_count=4; cfg.dma_buf_len=128;
  cfg.tx_desc_auto_clear=true;
  i2s_pin_config_t pins{};
  pins.bck_io_num=input?BOARD_ES7210_SCK:BOARD_I2S_BCK;
  pins.ws_io_num=input?BOARD_ES7210_LRCK:BOARD_I2S_WS;
  pins.data_in_num=input?BOARD_ES7210_DIN:-1;
  pins.data_out_num=input?-1:BOARD_I2S_DOUT;
  pins.mck_io_num=input?BOARD_ES7210_MCLK:-1;
  if(i2s_driver_install(port,&cfg,0,nullptr)!=ESP_OK) return false;
  if(i2s_set_pin(port,&pins)==ESP_OK) return true;
  i2s_driver_uninstall(port); return false;
}
static void startAudio() {
  speakerOK=startI2S(I2S_NUM_0,false);
  if(!responds(ES7210_ADDR)) return;
  audio_hal_codec_config_t cfg{};
  cfg.adc_input=AUDIO_HAL_ADC_INPUT_ALL; cfg.codec_mode=AUDIO_HAL_CODEC_MODE_ENCODE;
  cfg.i2s_iface.mode=AUDIO_HAL_MODE_SLAVE; cfg.i2s_iface.fmt=AUDIO_HAL_I2S_NORMAL;
  cfg.i2s_iface.samples=AUDIO_HAL_16K_SAMPLES; cfg.i2s_iface.bits=AUDIO_HAL_BIT_LENGTH_16BITS;
  micOK=es7210_adc_init(&Wire,&cfg)==ESP_OK &&
        es7210_adc_config_i2s(cfg.codec_mode,&cfg.i2s_iface)==ESP_OK &&
        es7210_adc_set_gain((es7210_input_mics_t)(ES7210_INPUT_MIC1|ES7210_INPUT_MIC2),GAIN_6DB)==ESP_OK &&
        es7210_adc_ctrl_state(cfg.codec_mode,AUDIO_HAL_CTRL_START)==ESP_OK && startI2S(I2S_NUM_1,true);
}
static void beep() {
  if(!speakerOK) return;
  int16_t wave[160];
  for(int i=0;i<160;i++) wave[i]=int16_t(1700*sin(i*PI/10));
  size_t n;
  for(int i=0;i<12;i++) i2s_write(I2S_NUM_0,wave,sizeof(wave),&n,pdMS_TO_TICKS(30));
}
static void sampleInputs() {
  if(micOK) {
    int16_t buf[128]; size_t n=0;
    if(i2s_read(I2S_NUM_1,buf,sizeof(buf),&n,0)==ESP_OK && n) {
      micPeak=0;
      for(size_t i=0;i<n/2;i++) micPeak=max(micPeak,abs(int(buf[i])));
    }
  }
  if(!storageIO::active && radioOK && digitalRead(RADIO_DIO1_PIN)) {
    uint8_t data[255];
    if(radio.readData(data,0)==RADIOLIB_ERR_NONE) ++radioPackets;
    radio.startReceive();
  }
}
#include "keyboard_input.h"
static bool matrixKeyboard;
static uint8_t previousKeys[5];
static bool keyboardCommand(uint8_t command,int value=-1){
  Wire.beginTransmission(0x55);
  Wire.write(command);
  if(value>=0)Wire.write(uint8_t(value));
  return Wire.endTransmission()==0;
}
static void keyboardLight(int percent){
  if(kbOK)keyboardCommand(1,(constrain(percent,0,100)*255+50)/100);
}
static bool readKeyFrame(uint8_t frame[5]){
  return Wire.requestFrom(0x55,5)==5 && Wire.readBytes(frame,5)==5;
}
static void initKeyboard(){
  if(!kbOK)return;
  uint8_t legacy[5],raw[5];
  keyboardCommand(4);delay(5);
  const bool haveLegacy=readKeyFrame(legacy);
  if(haveLegacy && keyboardCommand(3)){
    delay(5);
    if(readKeyFrame(raw)){
      // A one-byte slave can ACK extra clocks. Only enable raw input when
      // changing mode demonstrably changes the reply beyond the first byte.
      matrixKeyboard=memcmp(raw+1,legacy+1,4)!=0;
      for(auto v:raw)if(v&0x80)matrixKeyboard=false;
      if(matrixKeyboard)memcpy(previousKeys,raw,5);
    }
  }
  if(!matrixKeyboard)keyboardCommand(4);
}
template<typename Emit> static void readKeyboard(Emit emit,const bool *editorLatch=nullptr){
  if(!kbOK)return;
  if(!matrixKeyboard){
    if(Wire.requestFrom(0x55,1)==1){
      int ch=Wire.read();
      if(ch>0)emit(editorLatch?editorCharacter(ch,*editorLatch):ch);
    }
    return;
  }
  uint8_t keys[5];
  if(readKeyFrame(keys)){
    for(auto v:keys)if(v&0x80)return;
    decodeMatrix(keys,previousKeys,editorLatch,emit);
  }
}
static void backlight(int target) {
  digitalWrite(BOARD_BL_PIN,LOW); delay(3);
  digitalWrite(BOARD_BL_PIN,HIGH); delayMicroseconds(30);
  for(int i=target;i<16;i++){ digitalWrite(BOARD_BL_PIN,LOW); digitalWrite(BOARD_BL_PIN,HIGH); }
}
static cid_t mountedCid;
static bool haveMountedCid;
// No card-detect GPIO is wired on the T-Deck. A short CMD0 probe avoids
// running SdFat's full initialization timeout on every poll of an empty slot.
static bool cardResponds(){
  SPI.beginTransaction(SPISettings(400000,MSBFIRST,SPI_MODE0));
  digitalWrite(BOARD_SDCARD_CS,HIGH);
  for(int i=0;i<10;i++)SPI.transfer(0xff);
  digitalWrite(BOARD_SDCARD_CS,LOW);
  const uint8_t idle[]={0x40,0,0,0,0,0x95};
  for(uint8_t b:idle)SPI.transfer(b);
  uint8_t reply=0xff;
  for(int i=0;i<16 && (reply&0x80);i++)reply=SPI.transfer(0xff);
  digitalWrite(BOARD_SDCARD_CS,HIGH);SPI.transfer(0xff);SPI.endTransaction();
  return reply==1;
}
static uint8_t lastSdError,lastSdErrorData;
static bool retryCard,verifyRequested;
static void mountCard(){
  uint32_t sectors=0;
  uint32_t spiHz=0;
  for(uint32_t hz:{4000000u,800000u}){
    spiHz=hz;
    const bool ready=storageIO::run("card-init",[&]{
      return card.cardBegin(SdSpiConfig(BOARD_SDCARD_CS,SHARED_SPI,hz,&storageIO::spi));
    });
    sdOK=ready && storageIO::run("volume-mount",[&]{
      sectors=card.card()->sectorCount();
      return sectors && card.volumeBegin();
    });
    if(sdOK)break;
  }
  cardMiB=sectors/2048;
  haveMountedCid=sdOK && storageIO::run("card-id",[]{return card.card()->readCID(&mountedCid);},true);
  volumeBytes=sdOK?uint64_t(card.clusterCount())*card.bytesPerCluster():0;
  volumeMiB=volumeBytes/(1024*1024);
  lastSdError=card.sdErrorCode();lastSdErrorData=card.sdErrorData();
  invalidateSpace();
  Serial.printf("SD mounted=%d card_MiB=%u volume_MiB=%u error=%u/%u spi_hz=%lu\n",
                sdOK,cardMiB,volumeMiB,lastSdError,lastSdErrorData,(unsigned long)spiHz);
}
#include "storage_space.h"
static void sampleStorage(){
  if(!sdOK || !storageNeedsScan)return;
  // Writers have closed/synced their files. Yield to normal navigation and tile
  // loading after at most eight sectors, even on a nearly empty large card.
  alignas(4) static uint8_t data[4096];
  const uint8_t fat=card.fatType();
  bool bitmap=fat==FAT_TYPE_EXFAT;
  const unsigned perSector=bitmap?4096:(fat==16?256:128);
  const uint32_t entries=card.clusterCount()+(bitmap?0:2);
  if(!spaceEntry){
    spaceStarted=spaceReported=millis();
    Serial.printf("SD begin step=free-space fs=%u\n",fat);
  }
  const uint32_t n=std::min(8u*perSector,entries-spaceEntry);
  // SdFat's exFAT allocator reads its bitmap from the cluster heap start.
  const uint32_t base=bitmap?card.dataStartSector():card.fatStartSector();
  bool ok=(bitmap || fat==16 || fat==32) && storageIO::run("free-space-read",[&]{
    return card.card()->readSectors(base+spaceEntry/perSector,data,(n+perSector-1)/perSector);
  },true);
  if(ok){
    freeClusters+=freeInSpaceChunk(data,fat,spaceEntry,n);
    spaceEntry+=n;
    if(spaceEntry<entries){
      if(millis()-spaceReported>=2000){
        spaceReported=millis();
        Serial.printf("SD progress step=free-space entries=%u/%u\n",spaceEntry,entries);
      }
      return;
    }
  }
  sdFreeBytes=ok?int64_t(freeClusters)*card.bytesPerCluster():-1;
  storageNeedsScan=false;
  Serial.printf("SD end step=free-space ok=%d elapsed_ms=%lu\n",ok,(unsigned long)(millis()-spaceStarted));
}
static void loadMap(bool retry=false,bool revalidate=false);
static void startBoard(int light) {
  pinMode(BOARD_POWERON,OUTPUT); digitalWrite(BOARD_POWERON,HIGH); delay(100);
  for(int pin:{BOARD_SDCARD_CS,BOARD_TFT_CS,RADIO_CS_PIN}) { pinMode(pin,OUTPUT); digitalWrite(pin,HIGH); }
  for(int pin:ballPins) pinMode(pin,INPUT_PULLUP);
  pinMode(BOARD_SPI_MISO,INPUT_PULLUP); SPI.begin(BOARD_SPI_SCK,BOARD_SPI_MISO,BOARD_SPI_MOSI);
  // Switch the card into SPI mode before the display starts sending commands.
  cardResponds(); // Bounded CMD0 only; filesystem work starts after setup.
  panel.begin(); panel.setRotation(1); panel.fillScreen(TFT_BLACK);
  pinMode(BOARD_BL_PIN,OUTPUT); backlight(light);
  screen.setColorDepth(16); screen.createSprite(320,240);showSplash();
  Wire.begin(BOARD_I2C_SDA,BOARD_I2C_SCL); Wire.setTimeOut(25);
  detectSensors(); kbOK=responds(0x55);
  touch.setPins(-1,BOARD_TOUCH_INT); touchOK=touch.begin(Wire);
  if(touchOK) { touch.setMaxCoordinates(320,240); touch.setSwapXY(true); touch.setMirrorXY(false,true); }
  radioOK=radio.begin(868.0)==RADIOLIB_ERR_NONE && radio.startReceive()==RADIOLIB_ERR_NONE;
  startAudio(); sampleEnvironment();
}
