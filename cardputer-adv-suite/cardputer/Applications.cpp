#include "App.h"
#include "Feeds.h"
#include "Fan.h"
#include "HandheldTools.h"
#include <time.h>

static String age(uint32_t stamp) {
  if(!stamp)return "尚未更新";
  unsigned sec=(millis()-stamp)/1000;
  return sec<60?String(sec)+" 秒前":String(sec/60)+" 分钟前";
}
static void plot(int x,int y,int w,int h,const std::vector<double>& points) {
  if(points.size()<2 || w<12 || h<6)return;
  double low=HUGE_VAL,high=-HUGE_VAL;
  for(auto n:points)if(n>=0){low=std::min(low,n);high=std::max(high,n);}
  if(low==HUGE_VAL)return;
  double span=high>low?high-low:1;
  int px=0,py=0;bool connected=false;
  for(size_t i=0;i<points.size();++i){
    if(points[i]<0){connected=false;continue;}
    int nx=x+i*(w-1)/(points.size()-1),ny=y+h-1-int((points[i]-low)*(h-1)/span);
    if(connected)M5Cardputer.Display.drawLine(px,py,nx,ny,Panel::accent);
    px=nx;py=ny;connected=true;
  }
}
static JsonObjectConst serverConfig(const DeviceState& state,const String& id) {
  for(JsonObjectConst s:state.config["servers"].as<JsonArrayConst>())if(s["id"]==id)return s;
  return {};
}
static void textRow(Panel& ui,int row,const String& text,uint16_t color=0xffff){
  ui.line(5,18+row*16,M5Cardputer.Display.width()-10,text,color);
}
void App::drawCard(JsonObjectConst card,size_t i) {
  auto r=suite::cardRect(card);
  String title=suite::findType(card["type"] | "")->label,main,extra,updated,flag;
  std::vector<double> trend;
  uint32_t sampleTime=0;
  bool chart=r.w>200 && r.h>70;
  if(card["type"]=="minecraft"){
    String id=card["binding"] | "";
    if(id.isEmpty())id=state.config["defaultServer"].as<String>();
    auto cfg=serverConfig(state,id);
    const auto* item=feeds.server(id);
    if(cfg)title=cfg["name"].as<String>();
    if(!cfg)main="选择服务器";
    else if(!item || !item->lastGood){main=item&&item->error.length()?"查询失败":"等待查询";flag=state.online()?"":"离线";}
    else {
      auto& result=item->result;
      main=result.online>=0?String(result.online)+"/"+result.maximum:"人数未知";
      extra=result.pongMs>=0?String(result.pongMs)+" ms":"Pong 超时";
      updated=age(item->lastGood);
      if(!state.online() || item->error.length())flag="旧";
      if(chart){trend.assign(item->history.begin(),item->history.end());sampleTime=item->finished;}
    }
  } else if(card["type"]=="balance"){
    auto& balance=feeds.balance();
    main=balance.ok?String(balance.totalBalance,2):(state.apiKey.isEmpty()?"设置密钥":"等待余额");
    if(balance.ok){extra=balance.currency.c_str();updated=age(feeds.balanceUpdated);}
    if(balance.ok && (!state.online() || feeds.balanceError.length()))flag="旧";
    if(chart){
      sampleTime=feeds.balanceUpdated;
      for(size_t n=0;n<feeds.history.size();++n)trend.push_back(feeds.history.at(n).total);
    }
  } else if(card["type"]=="clock"){
    time_t now=time(nullptr);struct tm dt{};char buf[20];
    if(now>1700000000 && localtime_r(&now,&dt)){
      strftime(buf,sizeof(buf),"%H:%M",&dt);main=buf;strftime(buf,sizeof(buf),"%m-%d",&dt);extra=buf;
      updated=liangzi::isPeakAtEpoch(feeds.schedule,now)?"高峰":"低谷";
    } else main="等待校时";
  } else if(card["type"]=="fan"){
    auto info=fan.read();
    main=info.connected?(info.snapshot.valid?String(info.snapshot.speed)+"%":"等待读数"):"未连接";
    extra=info.name;updated=age(info.snapshot.updatedMs);
  } else main="打开";
  bool active=int(i)==focus;
  String stamp=title+"|"+main+"|"+extra+"|"+updated+"|"+flag+String(active)+String(r.x)+String(r.y)+String(r.w)+String(r.h);
  if(chart)stamp+=String(sampleTime);
  if(cardStamp[i]==stamp)return;
  cardStamp[i]=stamp;
  auto& d=M5Cardputer.Display;
  d.fillRoundRect(r.x,r.y,r.w,r.h,4,Panel::pane);
  if(active)d.drawRoundRect(r.x,r.y,r.w,r.h,4,Panel::accent);
  int x=r.x+5,y=r.y+4,width=r.w-10;
  int badgeWidth=flag.length()?d.textWidth(flag)+7:0;
  ui.line(x,y,width-badgeWidth,title,Panel::muted);
  if(flag.length())ui.line(x+width-badgeWidth,y,badgeWidth,flag,0xfcc0);
  bool oneRow=r.w>200 && r.h<=50;
  int valueWidth=oneRow?width/2:width;
  int measured=d.textWidth(main);
  if(measured>valueWidth)d.setTextSize(float(valueWidth-1)/measured,1);
  ui.line(x,y+18,valueWidth,main);
  d.setTextSize(1);
  if(oneRow)ui.line(x+width/2,y+18,width/2,extra,Panel::accent);
  if(r.h>60){ui.line(x,y+35,width,extra,Panel::accent);ui.line(x,y+52,width,updated,Panel::muted);}
  else if(flag=="旧")ui.line(x,y+31,width,updated,Panel::muted);
  if(chart)plot(x,y+70,width,19,trend);
}
void App::openApp(String type,String binding) {
  desktop=false;
  if(type=="web"){web();return;}
  if(type=="settings"){settings();return;}
  if(type=="tools"){toolsMenu();return;}
  if(type=="fan"){fanView();return;}
  if(type=="balance" || type=="clock"){balanceDetail(0,type=="clock");return;}
  if(type=="minecraft"){
    if(binding.isEmpty())serverList();
    else if(serverConfig(state,binding))serverDetail(binding,0);
    else{serverList();ui.notice("请选择服务器");}
  }
}
void App::serverList() {
  std::vector<Choice> rows;
  for(JsonObjectConst s:state.config["servers"].as<JsonArrayConst>()){
    String id=s["id"].as<String>();
    rows.push_back({s["name"].as<String>(),[this,id]{serverDetail(id,0);}});
  }
  rows.push_back({"管理服务器",[this]{newDraft();group("Minecraft");}});
  ui.menu("Minecraft",std::move(rows),[this]{home();});
}
void App::serverDetail(String id,int section) {
  auto config=serverConfig(state,id);
  if(!config){serverList();return;}
  ui.custom(config["name"].as<String>(),"左右翻页   R 查询   Esc 列表",[=](Key k){
    if(k.held||k.released)return;
    if(k.back()){M5Cardputer.Display.setRotation(1);serverList();}
    else if(k.dx())serverDetail(id,(section+3+k.dx())%3);
    else if(k.ch=='r'){feeds.refresh(id);ui.notice("已请求刷新");}
  },[=]{
    auto s=feeds.server(id);
    if(!s){textRow(ui,0,state.online()?"等待查询":"Wi-Fi 离线");return;}
    const auto& r=s->result;
    if(section==0){
      textRow(ui,0,String(r.online)+" / "+r.maximum+" 人     "+String(r.pongMs)+" ms");
      int left=4;
      if(!r.faviconPng.empty()){
        M5Cardputer.Display.drawPng(r.faviconPng.data(),r.faviconPng.size(),4,37,40,40,0,0,0.625f,0.625f);left=49;
      }
      for(size_t line=0;line<r.lines.size() && line<4;++line){
        int x=left;
        for(const auto& span:r.lines[line]){
          if(x>=236)break;
          uint16_t color=M5Cardputer.Display.color565(span.color>>16,span.color>>8,span.color);
          ui.line(x,37+line*15,236-x,span.text.c_str(),color);
          x+=M5Cardputer.Display.textWidth(span.text.c_str());
        }
      }
      textRow(ui,5,s->error.length()?s->error:age(s->lastGood),Panel::muted);
    } else if(section==1) {
      textRow(ui,0,"延迟趋势 · 最近 40 次");plot(5,40,225,27,{s->history.begin(),s->history.end()});
      String names;for(const auto& n:r.playerSample){if(names.length())names+=", ";names+=n.c_str();}
      textRow(ui,4,names.length()?names:"服务器未返回玩家名单");
    } else {
      textRow(ui,0,String(r.address.c_str())+"   "+r.version.c_str());
      textRow(ui,1,"DNS "+String(r.dnsMs)+" ms    TCP "+String(r.tcpMs)+" ms");
      textRow(ui,2,"状态 "+String(r.statusMs)+" ms    Pong "+String(r.pongMs)+" ms");
      textRow(ui,3,"阶段 "+String(minecraft::stageName(r.stage)));
      textRow(ui,4,s->error.length()?s->error:age(s->lastGood));
    }
  },[this]{serverList();});
  feeds.focusServer(id);
  M5Cardputer.Display.setRotation(state.config["settings"]["mcRotation"].as<int>());
  ui.onLeave=[]{M5Cardputer.Display.setRotation(1);};
}
void App::balanceDetail(int section,bool clock) {
  uint8_t rotation=clock?state.config["settings"]["clockRotation"].as<int>():1;
  ui.custom(clock?"北京时间":"DeepSeek","左右翻页  R 刷新  Esc 桌面",[=](Key k){
    if(k.released||k.held)return;
    if(k.back())home();
    else if(k.dx())balanceDetail((section+3+k.dx())%3,clock);
    else if(k.ch=='r'){feeds.refreshBalance();ui.notice("已请求刷新");}
  },[=]{
    if(clock && state.config["settings"]["autoRotate"].as<bool>()){
      M5.Imu.update();auto imu=M5.Imu.getImuData();float x=imu.accel.x,y=imu.accel.y;
      if(std::max(fabs(x),fabs(y))>.75f) {
        uint8_t r=fabs(x)>fabs(y)?(x>0?1:3):(y>0?2:0);
        if(M5Cardputer.Display.getRotation()!=r){M5Cardputer.Display.setRotation(r);ui.dirty=true;}
      }
    }
    auto& b=feeds.balance();time_t now=time(nullptr);liangzi::BeijingDateTime dt{};
    bool synced=now>1700000000;liangzi::epochToBeijingDateTime(now,dt);char stamp[40];
    snprintf(stamp,sizeof(stamp),"%04d-%02d-%02d  %02d:%02d:%02d",dt.year,dt.month,dt.day,dt.hour,dt.minute,dt.second);
    if(section==0){
      textRow(ui,0,synced?stamp:"等待校时");
      int64_t left=synced?liangzi::secondsToNextSwitch(feeds.schedule,now):-1;
      if(synced)textRow(ui,1,String(liangzi::isPeakAtEpoch(feeds.schedule,now)?"高峰":"低谷")+"   "+String((long)(left/60))+" 分钟后切换");
      textRow(ui,3,b.ok?String(b.totalBalance,2)+" "+b.currency.c_str():(state.apiKey.isEmpty()?"请设置 API 密钥":"等待余额"),
              b.ok&&b.totalBalance<state.config["settings"]["balanceWarn"].as<double>()?0xfaa0:Panel::accent);
      textRow(ui,4,feeds.balanceError.length()?feeds.balanceError:age(feeds.balanceUpdated));
    } else if(section==1){
      textRow(ui,0,b.hasSplit?"赠金 "+String(b.grantedBalance,2)+"   充值 "+String(b.toppedUpBalance,2):"等待资金明细");
      std::vector<double> values;for(size_t i=0;i<feeds.history.size();++i)values.push_back(feeds.history.at(i).total);
      plot(5,48,M5Cardputer.Display.width()-10,52,values);
    } else{
      for(int i=0;i<feeds.schedule.rangeCount();++i){
        auto r=feeds.schedule.rangeAt(i);snprintf(stamp,sizeof(stamp),"%02d:%02d - %02d:%02d",r.startMin/60,r.startMin%60,r.endMin/60,r.endMin%60);
        textRow(ui,i,stamp);
      }
      textRow(ui,4,state.online()?WiFi.localIP().toString():"Wi-Fi 离线");
      textRow(ui,5,feeds.balanceError.length()?feeds.balanceError:"余额更新 "+age(feeds.balanceUpdated));
    }
  },[this]{home();});
  M5Cardputer.Display.setRotation(rotation);
  ui.onLeave=[]{M5Cardputer.Display.setRotation(1);};
}
