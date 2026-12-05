#pragma once
#include "DeviceState.h"
#include <MinecraftMotd.h>
#include <LiangziModel.h>
#include <deque>
#include <map>
#include <memory>

struct ServerReadout {
  minecraft::Result result;
  std::deque<int> history;
  uint32_t finished=0, lastGood=0;
  String fingerprint, error;
};

class Feeds {
 public:
  void begin();
  bool tick(DeviceState& state);
  void refresh(const String& id);
  void focusServer(const String& id);
  String requestRaw(const String& id,const DeviceState& state);
  String rawState="idle",rawServer,rawError;
  void refreshBalance(){balanceDue=true;}
  const ServerReadout* server(const String& id) const;
  const liangzi::BalanceParseResult& balance() const {return funds;}
  liangzi::BalanceHistory history;
  liangzi::PeakSchedule schedule;
  uint32_t balanceUpdated=0;
  String balanceError;
  bool soundContinuous=false,soundOnce=false;
 private:
  struct Job {
    String id,host,connectHost,key,fingerprint;
    int port=0,protocol=0,timeout=0;
    bool raw=false;
    minecraft::Result status;
    liangzi::BalanceParseResult amount;
  };
  static void worker(void* context);
  void accept(Job& job,DeviceState& state);
  QueueHandle_t requests=nullptr,replies=nullptr;
  std::map<String,ServerReadout> servers;
  liangzi::BalanceParseResult funds;
  bool busy=false,balanceDue=true,everTimed=false,previousPeak=false;
  uint32_t balanceTried=0,settingsRevision=0;
  String appliedKey;
  String detailServer;
  String rawFingerprint;
  size_t nextServer=0;
};
extern Feeds feeds;
