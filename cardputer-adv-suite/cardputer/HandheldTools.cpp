#include "HandheldTools.h"
#include <USB.h>
#include <USBHIDSystemControl.h>
#include <WiFi.h>
#include <esp_now.h>
#include <atomic>

namespace handheld {
static USBHIDSystemControl power;
static std::atomic<bool> mounted{false},armed{false},sawDisconnect{false},requested{false};
static bool radio=false;
static RadioStats stats;
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static uint32_t lastSend=0,releaseAt=0;
static const uint8_t broadcast[]={255,255,255,255,255,255};

void beginUsb(){
  USB.onEvent([](void*,esp_event_base_t,int32_t event,void*){
    if(event==ARDUINO_USB_STARTED_EVENT){
      mounted=true;
      if(sawDisconnect && armed.exchange(false))requested=true;
    } else if(event==ARDUINO_USB_STOPPED_EVENT){mounted=false;sawDisconnect=true;}
  });
  power.begin();USB.begin();
}
bool usbConnected(){return mounted.load() || bool(USB);}
void powerRequest(){if(usbConnected())requested=true;}
void armPower(){sawDisconnect=!usbConnected();armed=true;}
void cancelPower(){armed=false;requested=false;}
bool powerArmed(){return armed;}
bool radioActive(){return radio;}
RadioStats radioStats(){portENTER_CRITICAL(&mux);auto result=stats;portEXIT_CRITICAL(&mux);return result;}
String startRadio(){
  if(radio)return "";
  esp_err_t err=esp_now_init();
  if(err!=ESP_OK)return esp_err_to_name(err);
  err=esp_now_register_send_cb([](const wifi_tx_info_t*,esp_now_send_status_t result){
    if(result==ESP_NOW_SEND_SUCCESS){portENTER_CRITICAL(&mux);++stats.delivered;portEXIT_CRITICAL(&mux);}
  });
  if(err==ESP_OK)err=esp_now_register_recv_cb([](const esp_now_recv_info_t* from,const uint8_t*,int){
    portENTER_CRITICAL(&mux);++stats.received;stats.lastAt=millis();memcpy(stats.peer,from->src_addr,6);portEXIT_CRITICAL(&mux);
  });
  esp_now_peer_info_t peer{};memcpy(peer.peer_addr,broadcast,6);peer.ifidx=WIFI_IF_STA;peer.channel=0;
  if(err==ESP_OK)err=esp_now_add_peer(&peer);
  if(err!=ESP_OK){esp_now_deinit();return esp_err_to_name(err);}
  portENTER_CRITICAL(&mux);stats={};portEXIT_CRITICAL(&mux);lastSend=0;radio=true;return "";
}
void stopRadio(){if(radio){radio=false;esp_now_deinit();}}
void tick(unsigned interval,bool powerEnabled){
  uint32_t now=millis();
  if(!powerEnabled)cancelPower();
  if(requested.exchange(false) && powerEnabled && usbConnected()){power.press(SYSTEM_CONTROL_POWER_OFF);releaseAt=now+100;}
  if(releaseAt && int32_t(now-releaseAt)>=0){power.release();releaseAt=0;}
  if(radio && (!lastSend || now-lastSend>=interval)){
    const uint8_t msg[]={'p','i','n','g',0};lastSend=now;
    if(esp_now_send(broadcast,msg,sizeof(msg))==ESP_OK){portENTER_CRITICAL(&mux);++stats.attempts;portEXIT_CRITICAL(&mux);}
  }
}
}
