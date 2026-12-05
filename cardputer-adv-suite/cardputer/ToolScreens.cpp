#include "App.h"
#include "Feeds.h"
#include "HandheldTools.h"

void App::toolsMenu(){
  ui.menu("工具",{{"RWR 声光演示",[this]{rwr();}},{"ESP-NOW 通信诊断",[this]{radio();}},{"Windows USB 关机",[this]{usb();}}},[this]{home();});
}
void App::radio(){
  ui.custom("ESP-NOW","空格 开始或停止  Esc 退出",[this](Key k){
    if(k.released||k.held)return;
    if(k.back()){toolsMenu();return;}
    if(k.ch==' '){if(handheld::radioActive())handheld::stopRadio();else{String err=handheld::startRadio();if(err.length())ui.notice(err);}ui.dirty=true;}
  },[this]{
    auto s=handheld::radioStats();char mac[24];snprintf(mac,sizeof(mac),"%02X:%02X:%02X:%02X:%02X:%02X",s.peer[0],s.peer[1],s.peer[2],s.peer[3],s.peer[4],s.peer[5]);
    ui.line(5,19,230,handheld::radioActive()?"正在广播":"已停止",Panel::accent);
    ui.line(5,37,230,WiFi.macAddress()+"  CH "+WiFi.channel());
    ui.line(5,55,230,"发送 "+String(s.attempts)+"   接收 "+String(s.received));
    if(s.received){ui.line(5,74,230,mac);ui.line(5,91,230,String((millis()-s.lastAt)/1000)+" 秒前收到");}
  },[this]{toolsMenu();});
  ui.onLeave=[]{handheld::stopRadio();};
}
void App::usb(){
  if(!state.config["settings"]["usbEnabled"].as<bool>()){ui.notice("请先在工具设置中启用 USB 关机");return;}
  bool wasArmed=handheld::powerArmed();
  auto confirm=[this](bool next){
    ui.custom(next?"下次连接时关机":"关闭当前 Windows 电脑","持续按住 Enter 两秒确认  Esc 取消",[=](Key k){
      if(!state.config["settings"]["usbEnabled"].as<bool>()){
        handheld::cancelPower();toolsMenu();ui.notice("USB 电源控制已关闭");return;
      }
      if(k.back()&&!k.held&&!k.released){usb();return;}
      if(k.enter&&!k.released&&k.held>=2000){
        if(!next && !handheld::usbConnected()){ui.notice("请连接目标电脑");return;}
        if(next)handheld::armPower();else handheld::powerRequest();
        usb();ui.notice(next?"已启用单次连接模式":"已发送电源请求");
      }
    },[=]{ui.line(4,39,230,next?"仅对下一次 USB 连接执行":"目标为当前 USB 主机",Panel::accent);
      ui.line(4,65,230,"请先保存电脑上的工作");},[this]{usb();});
  };
  std::vector<Choice> rows={{"请求当前电脑关机",[confirm]{confirm(false);}},{"下次连接时执行一次",[confirm]{confirm(true);}}};
  if(wasArmed)rows.push_back({"取消单次模式",[this]{handheld::cancelPower();usb();}});
  ui.menu("USB 电源控制",std::move(rows),[this]{toolsMenu();});
}
void App::rwr(){
  demoTone=0;demoUntil=0;
  ui.custom("RWR","按住 1 或 2 试听   Esc 退出",[this](Key k){
    if(k.back()&&!k.held&&!k.released){toolsMenu();return;}
    if(k.ch=='1'||k.ch=='2'){
      bool one=M5Cardputer.Keyboard.isKeyPressed('1'),two=M5Cardputer.Keyboard.isKeyPressed('2');
      demoTone=two?2:one?1:0;ui.dirty=true;
    }
  },[this]{
    auto& d=M5Cardputer.Display;
    uint16_t color=demoTone==2?0xf980:demoTone==1?0xff20:Panel::accent;
    d.drawCircle(161,66,46,color);d.drawCircle(161,66,12,color);
    d.drawFastHLine(154,66,15,color);d.drawFastVLine(161,59,15,color);
    for(int i=0;i<4;++i){d.drawLine(127+i*7,30+i*3,123+i*7,34+i*3,color);d.drawLine(178+i*6,88+i*3,182+i*6,84+i*3,color);}
    if(demoTone && (millis()/200)%2)d.drawCircle(161,66,44,color);
    ui.line(6,49,92,demoTone==2?"MSL":demoTone==1?"LOCK":"RADAR",color);
  },[this]{toolsMenu();});
  ui.onLeave=[this]{demoTone=0;demoUntil=0;M5Cardputer.Speaker.stop();};
}
void App::audioTick(){
  static int old=0;
  static uint32_t nextTone=0,nextRandom=0,onceUntil=0;
  uint32_t now=millis();
  if(feeds.soundOnce){onceUntil=now+860;feeds.soundOnce=false;}
  if(ui.heading=="RWR" && !demoTone && state.config["settings"]["demoRandom"].as<bool>() && int32_t(now-nextRandom)>=0){
    nextRandom=now+random(3000,10000);demoUntil=now+101;
  }
  int type=feeds.soundContinuous?2:int32_t(onceUntil-now)>0?1:demoTone?demoTone:int32_t(demoUntil-now)>0?3:0;
  if(type!=old){M5Cardputer.Speaker.stop();nextTone=0;old=type;}
  if(type && int32_t(now-nextTone)>=0){
    int period=type==2?83:type==1?215:101;
    int hz=type==3?466:((now/period)%2?554:(type==2?392:370));
    M5Cardputer.Speaker.tone(hz,period);nextTone=now+period;
  }
}
