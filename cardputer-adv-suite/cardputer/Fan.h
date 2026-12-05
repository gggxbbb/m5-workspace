#pragma once
#include <Arduino.h>
#include <w96p_client.h>

class Fan {
 public:
  enum Op { Scan, Cancel, Connect, Disconnect, Gear, Speed, Timer, Nature, Turbo, Light,
            TurboTime, Shutdown, GearDown, NameSuffix, Calibrate, Output, Input, HighPower };
  struct Command { Op op; int value=0; uint8_t calibration[4]{}; char address[18]{}; };
  struct State {
    w96p::Snapshot snapshot{};
    w96p::Client::Found found[12]{};
    int count=0;
    bool connected=false,scanning=false;
    char message[64]{},name[32]{},addr[18]{};
    int gear=0,light=0;
  };
  void begin();
  bool send(Command cmd);
  bool issue(Op op,int value=0){return send({op,value});}
  State read();
  bool startMomentary(bool previousTurbo);
  void stopMomentary();
 private:
  w96p::Client client;
  QueueHandle_t queue=nullptr;
  portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
  State view;
  bool wanted=false;
  String target;
  uint32_t retry=0;
  enum class Boost { Idle, Start, Held, Restore, Verify };
  Boost boost=Boost::Idle;
  bool previousTurbo=false;
  uint32_t restoredAt=0;
  void updateMomentary();
  void run();
  bool execute(const Command& c);
  void scan();
};
extern Fan fan;
