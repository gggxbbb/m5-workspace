#include "App.h"
#include "Fan.h"

void App::fanDevices(){
  auto info=fan.read();
  std::vector<Choice> rows;
  for(int i=0;i<info.count;++i){
    String name=info.found[i].name,addr=info.found[i].addr;
    rows.push_back({name+"  "+addr,[this,addr]{Fan::Command c{Fan::Connect};strlcpy(c.address,addr.c_str(),sizeof(c.address));fan.send(c);fanView();}});
  }
  rows.push_back({"显示扫描结果",[this]{fanDevices();}});
  rows.push_back({"扫描附近风扇",[this]{fan.issue(Fan::Scan);ui.notice("扫描六秒后查看结果");}});
  rows.push_back({"停止扫描",[this]{fan.issue(Fan::Cancel);fanDevices();}});
  rows.push_back({"断开风扇",[this]{fan.issue(Fan::Disconnect);fanView();}});
  ui.menu("连接风扇",std::move(rows),[this]{fanView();});
}
void App::fanView(){
  fan.begin();
  ui.custom("风扇","Enter 菜单  空格 开关  上下调速",[this](Key k){
    auto info=fan.read();
    if(k.released){
      if(k.ch=='b')fan.stopMomentary();
      if(k.ch=='g')gesturing=false;
      return;
    }
    if(k.back()){home();return;}
    if(k.enter && !k.held){fanMenu();return;}
    if(!info.connected){
      if(!k.held){fan.issue(Fan::Scan);fanDevices();}
      return;
    }
    auto snap=info.snapshot;
    if(!snap.valid){ui.notice("等待读取风扇状态");return;}
    if(k.dy()){fan.issue(Fan::Speed,std::clamp(int(snap.speed)-k.dy()*5,0,100));return;}
    if(k.held)return;
    if(k.ch>='1' && k.ch<='4')fan.issue(Fan::Gear,k.ch-'0');
    else if(k.ch==' ')fan.issue(Fan::Gear,snap.speed?0:1);
    else if(k.ch=='n')fan.issue(Fan::Nature,!snap.natureOn);
    else if(k.ch=='l')fan.issue(Fan::Light,(info.light+1)%5);
    else if(k.ch=='t')fan.issue(Fan::Turbo,!snap.turboRemainS);
    else if(k.ch=='b' && !fan.startMomentary(snap.turboRemainS!=0))ui.notice("正等待读取风扇状态");
    else if(k.ch=='g'){
      M5.Imu.update();auto a=M5.Imu.getImuData().accel;
      pitchZero=atan2f(a.x,hypotf(a.y,a.z));rollZero=a.y;
      gestureSpeed=snap.speed;gestureAt=millis();lastShake=millis();gesturing=true;
    }
  },[this]{
    auto info=fan.read();
    if(!info.connected)gesturing=false;
    auto& d=M5Cardputer.Display;
    String speed=info.connected?(info.snapshot.valid?String(info.snapshot.speed)+"%":"等待读数"):(info.scanning?"正在扫描":"未连接");
    view::reading(d,view::Icon::Fan,2,18,112,info.connected?info.name:"风扇",speed.c_str());
    if(info.connected && info.snapshot.valid){
      auto s=info.snapshot;
      ui.line(122,23,114,s.natureOn?"自然风":"标准风",Panel::accent);
      ui.line(122,44,114,"定时 "+String(s.timerRemainS/60)+" 分钟");
      ui.line(5,72,230,"Turbo "+String(s.turboRemainS)+" 秒    "+String(s.battery.voltageMv/1000.0,2)+" V    "+String(s.battery.currentMa)+" mA");
    }else if(!info.connected){
      ui.line(122,36,114,"Enter 选择风扇",Panel::muted);
    }
    ui.line(5,98,230,gesturing?"体感调速":info.message,Panel::muted);
  },[this]{home();});
  ui.onLeave=[this]{fan.stopMomentary();gesturing=false;};
}
void App::fanMenu(){
  std::vector<Choice> rows={{"连接管理",[this]{fan.issue(Fan::Scan);fanDevices();}},
    {"本次关机定时",[this]{ui.input("定时分钟（0 至 480）","30",false,[this](String s){
      char* end=nullptr;long n=strtol(s.c_str(),&end,10);
      if(end==s.c_str()||*end||n<0||n>480){ui.notice("需要 0 至 480 分钟");return;}
      if(!fan.read().connected){ui.notice("风扇离线");return;}
      fan.issue(Fan::Timer,n);fanView();
    },[this]{fanMenu();});}},
    {"风扇设备设置",[this]{fanSettings();}}};
  for(JsonObjectConst p:state.config["presets"].as<JsonArrayConst>()){
    int speed=p["speed"],light=p["light"];bool nature=p["nature"];
    rows.push_back({p["name"].as<String>(),[=]{
      if(!fan.read().connected){ui.notice("风扇离线");return;}
      fan.issue(Fan::Speed,speed);fan.issue(Fan::Light,light);fan.issue(Fan::Nature,nature);fanView();
    }});
  }
  ui.menu("风扇操作",std::move(rows),[this]{fanView();});
}
void App::fanSettings(){
  if(!fan.read().connected){ui.notice("请先连接风扇");return;}
  std::vector<Choice> rows;
  struct Option{const char* name;Fan::Op op;unsigned max;};
  static constexpr Option options[]={{"Turbo 时长（秒）",Fan::TurboTime,600},{"关机延时（秒）",Fan::Shutdown,65535},
    {"逐级降档模式",Fan::GearDown,1},{"蓝牙名称后缀",Fan::NameSuffix,1},{"电源输出",Fan::Output,1},
    {"电源输入",Fan::Input,1},{"大功率模式",Fan::HighPower,1}};
  for(auto opt:options)rows.push_back({opt.name,[this,opt]{
    ui.input(opt.name,"",false,[this,opt](String s){
      char* end=nullptr;long v=strtol(s.c_str(),&end,10);
      if(end==s.c_str()||*end||v<0||v>long(opt.max)){ui.notice("数值超出范围");return;}
      if(!fan.read().connected || !fan.issue(opt.op,v)){ui.notice("风扇不可用");return;}
      fanView();
    },[this]{fanSettings();});
  }});
  rows.push_back({"四档校准",[this]{
    ui.input("四档风速，例如 20,40,60,80","",false,[this](String text){
      int pct[4];char tail;
      if(sscanf(text.c_str(),"%d,%d,%d,%d%c",&pct[0],&pct[1],&pct[2],&pct[3],&tail)!=4){ui.notice("请输入四个百分比");return;}
      Fan::Command c{Fan::Calibrate};
      for(int i=0;i<4;++i){if(pct[i]<0||pct[i]>100){ui.notice("风速超出范围");return;}c.calibration[i]=pct[i];}
      if(!fan.read().connected || !fan.send(c)){ui.notice("风扇不可用");return;}fanView();
    },[this]{fanSettings();});
  }});
  ui.menu("写入风扇",std::move(rows),[this]{fanMenu();});
}
