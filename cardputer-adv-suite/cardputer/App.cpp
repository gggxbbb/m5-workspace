#include "App.h"
#include "WebAdmin.h"
#include "Feeds.h"
#include "Fan.h"
#include "HandheldTools.h"
#include <cmath>
#include <time.h>

App app;

void App::begin() {
  state.begin();
  feeds.begin();
  handheld::beginUsb();
  auto pages=state.config["pages"].as<JsonArrayConst>();
  for (size_t i=0;i<pages.size();++i) if (pages[i]["id"]==state.config["home"]) page=i;
  lastInput=millis();
  if (state.ssid.isEmpty())
    ui.menu("连接网络",{{"键盘配网",[this]{scan(true);}},{"手机配网",[this]{web();}},{"稍后设置",[this]{home();}}},[this]{home();});
  else home();
  Serial.printf("CardputerSuite board=%d adv=%d heap=%u\n",int(M5.getBoard()),int(m5::board_t::board_M5CardputerADV),ESP.getFreeHeap());
}

void App::keyboard() {
  auto& keyboard=M5Cardputer.Keyboard;
  auto& mods=keyboard.keysState();
  uint64_t current=0;
  uint32_t now=millis();
  for (auto pos : keyboard.keyList()) {
    int index=int(pos.y)*14+int(pos.x);
    if (index<0 || index>=56) continue;
    uint8_t code=keyboard.getKey(pos);
    uint8_t base=keyboard.getKeyValue(pos).value_first;
    bool enter=base==KEY_ENTER, del=base==KEY_BACKSPACE;
    bool printable=!enter && !del && base!=KEY_TAB && code>=32 && code<=126;
    if (!printable && !enter && !del) continue;
    uint64_t mask=uint64_t(1)<<index;
    current|=mask;
    if (!(pressed&mask)) {
      Key key;
      key.ch=printable?char(code):0;
      key.fn=mods.fn; key.opt=mods.opt; key.enter=enter; key.del=del;
      heldKeys[index]=key; pressAt[index]=lastRepeat[index]=now;
      pressView[index]=asleep?0:ui.generation;
      dispatch(key);
    } else if (pressView[index]==ui.generation && now-pressAt[index]>=400 && now-lastRepeat[index]>=100) {
      Key key=heldKeys[index];
      key.held=now-pressAt[index];
      lastRepeat[index]=now;
      dispatch(key);
    }
  }
  uint64_t released=pressed&~current;
  for (int i=0;i<56 && released;++i) if (released&(uint64_t(1)<<i)) {
    released^=uint64_t(1)<<i;
    if(pressView[i]==ui.generation){Key key=heldKeys[i];key.released=true;dispatch(key);}
  }
  pressed=current;
}

void App::dispatch(Key key) {
  lastInput=millis();
  if (asleep) {
    asleep=false;
    M5Cardputer.Display.setBrightness(state.config["settings"]["brightness"].as<int>());
    return;
  }
  if (ui.mode!=Panel::Text && key.fn && !key.released && !key.held) {
    if (key.ch==',') { leaveDraft([this]{settings();}); return; }
    if (key.ch=='w') { leaveDraft([this]{web();}); return; }
    if (key.ch=='e' && desktop) { editor(); return; }
  }
  ui.key(key);
}

void App::tick() {
  state.tick();
  admin.tick();
  if(feeds.tick(state)) ui.dirty=true;
  handheld::tick(state.config["settings"]["nowInterval"].as<unsigned>(),
                 state.config["settings"]["usbEnabled"].as<bool>());
  audioTick();
  keyboard();
  unsigned revision=state.revision();
  if (revision!=appliedRevision) {
    auto opts=state.config["settings"];
    M5Cardputer.Display.setBrightness(asleep?0:opts["brightness"].as<int>());
    M5Cardputer.Speaker.setVolume(opts["volume"].as<int>());
    static String activeNtp,activeFan;
    const String ntp=opts["ntp"].as<String>();
    if(activeNtp!=ntp){activeNtp=ntp;configTime(8*3600,0,activeNtp.c_str());}
    const String target=opts["fanDevice"].as<String>();
    if(activeFan!=target){
      activeFan=target;
      if(!target.isEmpty()){Fan::Command c{Fan::Connect};strlcpy(c.address,target.c_str(),sizeof(c.address));fan.send(c);}
      else fan.issue(Fan::Disconnect);
    }
    if(!opts["usbEnabled"].as<bool>()) handheld::cancelPower();
    if(desktop)home();
    if(draft.is<JsonObject>() && draftRevision!=revision)
      ui.notice("配置已更新，草稿可保留或重新加载");
    appliedRevision=revision;
    ui.dirty=true;
  }
  if (scanPending && WiFi.scanComplete()!=WIFI_SCAN_RUNNING) scan(false);
  if (trialScreen && !state.attempting) {
    trialScreen=false;
    if (!state.lastTrialSucceeded) passwordFor(retrySsid,retryPass);
    else { retryPass=""; home(); }
    ui.notice(state.networkMessage);
  }
  if(gesturing && millis()-gestureAt>=150){
    auto info=fan.read();
    if(!info.connected)gesturing=false;
    else {
      M5.Imu.update();auto a=M5.Imu.getImuData().accel;
      float delta=atan2f(a.x,hypotf(a.y,a.z))-pitchZero;
      if(fabsf(delta)>.14f){
        int next=std::clamp(gestureSpeed+int(delta*7),0,100);
        if(next!=gestureSpeed && fan.issue(Fan::Speed,next))gestureSpeed=next;
      }
      float lateral=a.y-rollZero;
      if(fabsf(lateral)>.26f && millis()-lastShake>400){
        fan.issue(Fan::Gear,std::clamp(info.gear+(lateral>0?1:-1),1,4));lastShake=millis();
      }
    }
    gestureAt=millis();
  }
  if (ui.mode==Panel::Custom && ui.live && millis()-lastScreen>=(demoTone?100u:500u)) { ui.dirty=true; lastScreen=millis(); }
  if(Serial.available() && Serial.read()=='?') {
    auto radio=handheld::radioStats();
    Serial.printf("suite board=%d adv=%d view=%s wifi=%d heap=%u min=%u largest=%u rev=%u lan=%s web=%d tx=%lu rx=%lu\n",
      int(M5.getBoard()),int(m5::board_t::board_M5CardputerADV),ui.heading.c_str(),int(state.online()),
      ESP.getFreeHeap(),ESP.getMinFreeHeap(),ESP.getMaxAllocHeap(),state.revision(),WiFi.localIP().toString().c_str(),
      int(admin.active.load()),(unsigned long)radio.attempts,(unsigned long)radio.received);
  }
  unsigned timeout=state.config["settings"]["sleep"].as<unsigned>();
  if (timeout && !asleep && millis()-lastInput>timeout*1000) { asleep=true; M5Cardputer.Display.setBrightness(0); }
  if (!asleep) ui.draw();
}

void App::home() {
  desktop=true; scanPending=false; trialScreen=false;
  M5Cardputer.Display.setRotation(1);
  auto pages=state.config["pages"].as<JsonArrayConst>();
  if (page>=int(pages.size())) page=0;
  String title=pages[page]["name"].as<String>();
  ui.custom(title,view::desktopKeys,[this](Key k){desktopKey(k);},[this]{drawDesktop();},{});
  ui.incremental=true;
  desktopHeader="";
  for(auto& stamp:cardStamp)stamp="";
}

void App::desktopKey(Key k) {
  if (k.released || k.held) return;
  auto pages=state.config["pages"].as<JsonArrayConst>();
  if (page>=int(pages.size())) { page=0; home(); return; }
  JsonArrayConst cards=pages[page]["cards"];
  if (k.opt && k.dx()) { page=(int(pages.size())+page+k.dx())%int(pages.size()); focus=0; home(); return; }
  if (k.ch==' ') { listApps(); return; }
  const String keys=state.config["settings"]["shortcuts"].as<String>();
  int index=k.ch?keys.indexOf(k.ch):-1;
  if (index>=0) { const char* apps[]={"minecraft","balance","fan","tools","web"}; openApp(apps[index]); return; }
  if (!cards.size()) return;
  if (focus>=int(cards.size())) focus=0;
  JsonObjectConst active=cards[focus];
  if (k.enter) {
    String type=active["type"].as<String>();
    String binding=active["binding"] | "";
    if (type=="minecraft" && binding.isEmpty()) binding=state.config["defaultServer"].as<String>();
    openApp(type,binding);
    return;
  }
  if (!k.dx() && !k.dy()) return;
  focus=suite::nextFocus(cards,focus,k.dx(),k.dy());
  ui.dirty=true;
}

void App::drawDesktop() {
  auto pages=state.config["pages"].as<JsonArrayConst>();
  if (page>=int(pages.size())) page=0;
  JsonArrayConst cards=pages[page]["cards"];
  if(focus>=int(cards.size()))focus=0;
  if(!batteryAt || millis()-batteryAt>=15000){
    batteryMv=M5.Power.getBatteryVoltage();
    batteryAt=millis();
  }
  String status=String(page+1)+"/"+String(pages.size());
  if(batteryMv>0)status+="   "+String(batteryMv/1000.0,2)+" V";
  int online=state.online();
  if(desktopHeader!=status || desktopNetwork!=online){
    view::header(M5Cardputer.Display,ui.heading.c_str(),status.c_str(),online);
    desktopHeader=status;desktopNetwork=online;
  }
  if (!cards.size()) ui.line(8,48,222,"Fn+E 添加卡片，空格打开应用");
  for (size_t i=0;i<cards.size();++i) drawCard(cards[i],i);
}

void App::listApps() {
  desktop=false;
  ui.custom("应用",view::launcherKeys,[this](Key k){
    if(k.released)return;
    if(k.back() && !k.held){home();return;}
    if(k.enter && !k.held){openApp(view::appId(launcherIndex));return;}
    if(k.dx() || k.dy()){
      launcherIndex=(launcherIndex+view::appCount+k.dx()+k.dy())%view::appCount;
      ui.dirty=true;
    }
  },[this]{view::launcher(M5Cardputer.Display,launcherIndex);},[this]{home();});
  ui.live=false;
}
