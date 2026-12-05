#include "Fan.h"

Fan fan;
void Fan::begin() {
  if(queue)return;
  queue=xQueueCreate(16,sizeof(Command));
  if(!queue || xTaskCreatePinnedToCore([](void* p){static_cast<Fan*>(p)->run();},"suite-fan",6144,this,1,nullptr,0)!=pdPASS)abort();
}
Fan::State Fan::read() {
  portENTER_CRITICAL(&lock); State out=view; portEXIT_CRITICAL(&lock);return out;
}
bool Fan::send(Command cmd) {
  begin();
  return xQueueSend(queue,&cmd,0)==pdTRUE;
}
bool Fan::startMomentary(bool previous) {
  portENTER_CRITICAL(&lock);
  bool available=view.connected && boost==Boost::Idle;
  if(available){previousTurbo=previous;boost=Boost::Start;}
  portEXIT_CRITICAL(&lock);
  return available;
}
void Fan::stopMomentary() {
  portENTER_CRITICAL(&lock);
  if(boost==Boost::Held || boost==Boost::Start)boost=Boost::Restore;
  portEXIT_CRITICAL(&lock);
}
void Fan::updateMomentary() {
  const uint32_t now=millis();
  portENTER_CRITICAL(&lock);
  if(!view.connected)boost=Boost::Idle;
  if(boost==Boost::Verify && now-restoredAt>=1500){
    bool observed=view.snapshot.valid && int32_t(view.snapshot.updatedMs-restoredAt)>0;
    boost=observed && (view.snapshot.turboRemainS!=0)==previousTurbo?Boost::Idle:Boost::Restore;
  }
  Boost action=boost;
  bool target=action==Boost::Start || previousTurbo;
  portEXIT_CRITICAL(&lock);
  if(action!=Boost::Start && action!=Boost::Restore)return;
  if(!client.setTurbo(target))return;
  portENTER_CRITICAL(&lock);
  if(boost==action){
    boost=action==Boost::Start?Boost::Held:Boost::Verify;
    if(boost==Boost::Verify)restoredAt=now;
  }
  portEXIT_CRITICAL(&lock);
}
void Fan::scan() {
  client.stopScan();portENTER_CRITICAL(&lock);view.count=0;view.scanning=true;portEXIT_CRITICAL(&lock);
  client.startScan(6);retry=millis()+6500;
}
bool Fan::execute(const Command& c) {
  switch(c.op) {
    case Scan: scan();return true;
    case Cancel:
      client.stopScan();retry=0;wanted=false;
      portENTER_CRITICAL(&lock);view.scanning=false;portEXIT_CRITICAL(&lock);
      return true;
    case Disconnect: wanted=false;target="";retry=0;client.stopScan();client.disconnect();return true;
    case Connect: {
      target=c.address;wanted=true;
      for(int i=0;i<client.foundCount();++i) {
        const auto entry=client.foundList()[i];
        if(target!=entry.addr)continue;
        if(!client.connectIndex(i)){retry=millis()+3000;return false;}
        portENTER_CRITICAL(&lock);strlcpy(view.name,entry.name,sizeof(view.name));strlcpy(view.addr,entry.addr,sizeof(view.addr));
        view.scanning=false;portEXIT_CRITICAL(&lock);retry=0;return true;
      }
      scan();return true;
    }
    default: break;
  }
  if(!client.connected())return false;
  switch(c.op){
    case Gear: if(client.setPower(c.value)){portENTER_CRITICAL(&lock);view.gear=c.value;portEXIT_CRITICAL(&lock);return true;}return false;
    case Speed:return client.setSpeed(c.value);
    case Timer:return client.setTimerMinutes(c.value);
    case Nature:return client.setNatureWind(c.value);
    case Turbo:return client.setTurbo(c.value);
    case Light:if(client.setLight(c.value)){portENTER_CRITICAL(&lock);view.light=c.value;portEXIT_CRITICAL(&lock);return true;}return false;
    case TurboTime:return client.setTurboTime(c.value);
    case Shutdown:return client.setShutdownDelay(c.value);
    case GearDown:return client.setGearDownMode(c.value);
    case NameSuffix:return client.setBleSn(c.value);
    case Calibrate:return client.setSpeedCalib(c.calibration);
    case Output:return client.setPowSwitch("POW_C_OUT",c.value);
    case Input:return client.setPowSwitch("POW_C_IN",c.value);
    case HighPower:return client.setPowSwitch("POW_C_HI",c.value);
    default:return false;
  }
}
void Fan::run() {
  client.begin({
    [this](bool connected){portENTER_CRITICAL(&lock);view.connected=connected;if(!connected){boost=Boost::Idle;view.snapshot.valid=false;view.gear=0;strlcpy(view.message,"风扇已断开",sizeof(view.message));}portEXIT_CRITICAL(&lock);},
    [this](const w96p::Snapshot& s){portENTER_CRITICAL(&lock);view.snapshot=s;portEXIT_CRITICAL(&lock);},
    [this](const char*){
      int n=std::min(12,client.foundCount());
      portENTER_CRITICAL(&lock);
      std::copy_n(client.foundList(),n,view.found);view.count=n;
      portEXIT_CRITICAL(&lock);
    },
    [this](bool success){
      portENTER_CRITICAL(&lock);
      strlcpy(view.message,success?"已写入风扇":"风扇写入失败",sizeof(view.message));
      portEXIT_CRITICAL(&lock);
    }
  });
  for(;;){
    Command c;
    if(xQueueReceive(queue,&c,pdMS_TO_TICKS(10))==pdTRUE){
      bool accepted=execute(c);
      portENTER_CRITICAL(&lock);
      strlcpy(view.message,accepted?"已受理":"风扇离线或命令队列已满",sizeof(view.message));
      portEXIT_CRITICAL(&lock);
    }
    updateMomentary();
    client.update();
    if(retry && int32_t(millis()-retry)>=0){
      retry=0;portENTER_CRITICAL(&lock);view.scanning=false;portEXIT_CRITICAL(&lock);
    }
    if(wanted && !client.connected() && !retry){
      Command connect{Connect};strlcpy(connect.address,target.c_str(),sizeof(connect.address));execute(connect);
    }
  }
}
