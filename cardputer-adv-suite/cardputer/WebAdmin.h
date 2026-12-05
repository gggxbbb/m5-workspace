#pragma once
#include "DeviceState.h"
#include <WebServer.h>
#include <FS.h>
#include <atomic>

class WebAdmin {
 public:
  void open(DeviceState& state);
  void close();
  void tick();
  std::atomic<bool> active{false};
  String code;
 private:
  WebServer http{80};
  DeviceState* device=nullptr;
  struct Session {String cookie;uint32_t used=0;};
  Session sessions[4];
  uint32_t lastUse=0,lastPair=0;
  bool registered=false;
  SemaphoreHandle_t pending=nullptr,handled=nullptr;
  std::atomic<uint32_t> generation{0};
  uint32_t requestGeneration=0,listenerGeneration=0;
  int responseStatus=200;
  String responseBody;
  enum class Content { Json, Page, Raw };
  Content content=Content::Json;
  File responseFile;
  void serve();
  void handleIncoming();
  void request();
  void reply(int status,const String& message);
  void describe();
};
extern WebAdmin admin;
