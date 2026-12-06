#pragma once
#include "DeviceState.h"
#include "Panel.h"

class App {
 public:
  DeviceState state;
  Panel ui;
  void begin();
  void tick();
  void home();
  void settings();
  void network();
  void web();
  void editor();
  void openApp(String type,String binding="");
  void fanSettings();
 private:
  JsonDocument draft;
  Action draftResume;
  unsigned draftRevision=0, appliedRevision=0;
  int page=0, focus=0;
  uint64_t pressed=0;
  Key heldKeys[56]{};
  uint32_t pressAt[56]{}, lastRepeat[56]{}, pressView[56]{};
  uint32_t lastInput=0, lastScreen=0;
  bool asleep=false, desktop=false, scanPending=false, trialScreen=false;
  String retrySsid,retryPass;
  void dispatch(Key key);
  void keyboard();
  void desktopKey(Key key);
  void drawDesktop();
  void drawCard(JsonObjectConst card,size_t index);
  String cardStamp[4];
  String desktopHeader;
  int desktopNetwork=-1, launcherIndex=0;
  int batteryMv=0;
  uint32_t batteryAt=0;
  void scan(bool refresh);
  void passwordFor(String name,String initial="");
  void connect(String name,String password);
  void group(String groupName);
  void serverOptions(size_t index);
  void presetOptions(size_t index);
  void layoutPage(int index);
  void layoutCard(int index,int card);
  void placement(String id,int target,int x,int y,int w,int h);
  void editField(suite::Field field);
  void finishDraft(Action done);
  void leaveDraft(Action destination);
  void newDraft();
  void listApps();
  void serverList();
  void serverDetail(String id,int section);
  void balanceDetail(int section,bool clock);
  void fanView();
  void fanDevices();
  void fanMenu();
  void toolsMenu();
  void rwr();
  void radio();
  void usb();
  void audioTick();
  bool gesturing=false;
  float pitchZero=0, rollZero=0;
  int gestureSpeed=0, demoTone=0;
  unsigned gestureAt=0,lastShake=0;
  unsigned demoUntil=0;
};

extern App app;
