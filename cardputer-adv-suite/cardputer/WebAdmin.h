#pragma once
#include "DeviceState.h"
#include <WebServer.h>

class WebAdmin {
 public:
  void open(DeviceState& state);
  void close();
  void tick();
  bool active=false;
  String code;
 private:
  WebServer http{80};
  DeviceState* device=nullptr;
  struct Session {String cookie;uint32_t used=0;};
  Session sessions[4];
  uint32_t lastUse=0,lastPair=0;
  bool registered=false;
  void request();
  void reply(int status,const String& message);
  void describe();
};
extern WebAdmin admin;
