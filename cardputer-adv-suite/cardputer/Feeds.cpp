#include "Feeds.h"
#include <MinecraftWifiTransport.h>
#include <DeepSeekRoot.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <NetworkClientSecure.h>
#include <StreamString.h>
#include <ctime>

Feeds feeds;

class BalanceBody final : public StreamString {
 public:
  static constexpr size_t limit=4096;
  size_t write(const uint8_t* bytes,size_t count) override {
    if (count>limit-length()) return 0;
    return StreamString::write(bytes,count);
  }
  size_t write(uint8_t byte) override { return write(&byte,1); }
};

static String fingerprint(JsonObjectConst server) {
  String out;
  serializeJson(server,out);
  return out;
}
void Feeds::begin() {
  requests=xQueueCreate(1,sizeof(Job*));replies=xQueueCreate(1,sizeof(Job*));
  if (!requests || !replies || xTaskCreatePinnedToCore(worker,"suite-query",8192,this,1,nullptr,0)!=pdPASS) abort();
}
void Feeds::worker(void* context) {
  auto& self=*static_cast<Feeds*>(context);
  for (;;) {
    Job* job=nullptr;
    if (xQueueReceive(self.requests,&job,portMAX_DELAY)!=pdTRUE)continue;
    if (!job->id.isEmpty()) {
      WifiTransport transport;
      File capture;
      if(job->raw && LittleFS.begin(true))capture=LittleFS.open("/motd.json","w");
      if(job->raw && !capture)job->status.error="无法打开诊断文件";
      else job->status=minecraft::query(transport,job->host.c_str(),job->connectHost.c_str(),
                                   job->port,job->protocol,job->timeout*1000,false,
                                   [&capture](const uint8_t* bytes,size_t size){return !capture || capture.write(bytes,size)==size;});
      if(capture)capture.close();
    } else {
      NetworkClientSecure tls;
      tls.setCACert(ROOT_CA);tls.setTimeout(6);
      HTTPClient http;
      http.setConnectTimeout(6000);http.setTimeout(6000);http.useHTTP10(true);
      if(http.begin(tls,"https://api.deepseek.com/user/balance")) {
        http.addHeader("Authorization","Bearer "+job->key);
        int code=http.GET();
        if(code==200 && http.getSize()<=int(BalanceBody::limit)) {
          BalanceBody body;
          if(http.writeToStream(&body)>0)
            liangzi::parseDeepSeekBalanceJson(body.c_str(),body.length(),job->amount);
        }
        job->amount.httpStatus=code;
        http.end();
      }
    }
    if(xQueueSend(self.replies,&job,portMAX_DELAY)!=pdTRUE)abort();
  }
}
const ServerReadout* Feeds::server(const String& id) const {
  auto it=servers.find(id);
  return it==servers.end()?nullptr:&it->second;
}
void Feeds::refresh(const String& id){auto it=servers.find(id);if(it!=servers.end())it->second.finished=0;}
static void discardDetail(minecraft::Result& result){
  decltype(result.lines){}.swap(result.lines);
  decltype(result.faviconPng){}.swap(result.faviconPng);
  decltype(result.playerSample){}.swap(result.playerSample);
}
void Feeds::focusServer(const String& id){
  if(detailServer==id)return;
  for(auto& entry:servers)if(entry.first!=id)discardDetail(entry.second.result);
  detailServer=id;
  if(!id.isEmpty())refresh(id);
}
String Feeds::requestRaw(const String& id,const DeviceState& state){
  if(!state.online())return "Wi-Fi 离线";
  if(rawState=="queued" || rawState=="running")return "诊断请求正在执行";
  for(JsonObjectConst s:state.config["servers"].as<JsonArrayConst>())if(s["id"]==id){
    rawState="queued";rawServer=id;rawFingerprint=fingerprint(s);rawError="";refresh(id);return "";
  }
  return "服务器不存在";
}
void Feeds::accept(Job& job,DeviceState& state) {
  uint32_t now=millis();
  if(job.id.isEmpty()) {
    if(state.apiKey!=job.key)return;
    balanceTried=now;
    if(!job.amount.ok) {balanceError="HTTP "+String(job.amount.httpStatus);return;}
    bool peak=state.config["settings"]["alerts"].as<bool>() && liangzi::isPeakAtEpoch(schedule,time(nullptr));
    if(funds.ok) {
      auto action=liangzi::evaluateRwrBalanceUpdate(peak,soundContinuous,funds.totalBalance,job.amount.totalBalance);
      if(action==liangzi::RwrAction::kStartMissile)soundContinuous=true;
      if(action==liangzi::RwrAction::kStopMissile)soundContinuous=false;
    }
    liangzi::BalanceSample sample;
    sample.total=job.amount.totalBalance;
    sample.granted=job.amount.grantedBalance;
    sample.toppedUp=job.amount.toppedUpBalance;
    sample.inPeak=peak;sample.atMs=now;sample.decreased=funds.ok && sample.total<funds.totalBalance;
    history.push(sample);
    funds=std::move(job.amount);balanceUpdated=now;balanceError="";return;
  }
  for(JsonObjectConst s:state.config["servers"].as<JsonArrayConst>()) if(s["id"]==job.id && fingerprint(s)==job.fingerprint) {
    if(job.raw){
      rawState=job.status.statusReceived?"ready":"failed";
      rawError=job.status.error.c_str();
    }
    auto& item=servers[job.id];
    item.fingerprint=job.fingerprint;item.finished=now;
    item.error=job.status.error.c_str();
    item.history.push_back(job.status.pongMs);
    if(item.history.size()>40)item.history.pop_front();
    if(job.status.statusReceived || !item.lastGood) {
      if(job.status.statusReceived)item.lastGood=now;
      if(detailServer!=job.id)discardDetail(job.status);
      item.result=std::move(job.status);
    }
    return;
  }
  if(job.raw){rawState="failed";rawError="服务器配置已更改，请重新查询";}
}
bool Feeds::tick(DeviceState& state) {
  bool changed=false;
  uint32_t now=millis();
  if(settingsRevision!=state.revision()) {
    settingsRevision=state.revision();schedule={};
    String ranges=state.config["settings"]["peakRanges"].as<String>();
    for(int pos=0;pos+11<=int(ranges.length()) && schedule.customCount<liangzi::kMaxPeakRanges;pos+=12) {
      int a,b,c,d;
      if(sscanf(ranges.c_str()+pos,"%2d:%2d-%2d:%2d",&a,&b,&c,&d)==4)
        schedule.custom[schedule.customCount++]={a*60+b,c*60+d};
    }
    if(appliedKey!=state.apiKey){appliedKey=state.apiKey;funds={};history.clear();balanceDue=true;balanceUpdated=0;balanceError="";soundContinuous=false;}
    auto hosts=state.config["servers"].as<JsonArrayConst>();
    if(rawState=="queued" || rawState=="ready"){
      bool present=false;
      for(JsonObjectConst host:hosts)
        if(host["id"]==rawServer && fingerprint(host)==rawFingerprint){present=true;break;}
      if(!present){rawState="failed";rawError="服务器配置已更改，请重新查询";}
    }
    for(auto it=servers.begin();it!=servers.end();) {
      bool keep=false;
      for(JsonObjectConst s:hosts)if(s["id"]==it->first && it->second.fingerprint==fingerprint(s)){keep=true;break;}
      if(keep)++it;else it=servers.erase(it);
    }
  }
  time_t epoch=time(nullptr);
  bool alerts=state.config["settings"]["alerts"];
  bool peak=epoch>1700000000 && liangzi::isPeakAtEpoch(schedule,epoch);
  if(everTimed && !previousPeak && peak && alerts)soundOnce=true;
  if(!alerts || !peak)soundContinuous=false;
  previousPeak=peak;everTimed=epoch>1700000000;
  Job* finished=nullptr;
  if(xQueueReceive(replies,&finished,0)==pdTRUE) {
    std::unique_ptr<Job> result(finished);busy=false;accept(*result,state);changed=true;
  }
  if(busy || !state.online())return changed;
  Job* job=nullptr;
  JsonArrayConst hosts=state.config["servers"];
  if(!state.apiKey.isEmpty() && everTimed &&
     (balanceDue || now-balanceTried>=(alerts&&peak?15000u:300000u))) {
    job=new(std::nothrow) Job;
    if(job){job->key=state.apiKey;balanceDue=false;balanceTried=now;}
  } else for(size_t offset=0;offset<hosts.size();++offset) {
    size_t index=(nextServer+offset)%hosts.size();
    JsonObjectConst s=hosts[index];
    String id=s["id"].as<String>();auto& item=servers[id];
    bool capture=rawState=="queued" && rawServer==id;
    if(rawState=="queued" && !capture)continue;
    if(!capture && item.finished && now-item.finished<s["refresh"].as<unsigned>()*1000)continue;
    job=new(std::nothrow) Job;
    if(job){
      nextServer=index+1;
      job->id=id;job->host=s["host"].as<String>();job->connectHost=s["connectHost"].as<String>();
      if(job->connectHost.isEmpty())job->connectHost=job->host;
      job->port=s["port"];job->protocol=s["protocol"];job->timeout=s["timeout"];
      job->fingerprint=fingerprint(s);
      job->raw=capture;if(capture)rawState="running";
    }
    break;
  }
  if(job){busy=true;if(xQueueSend(requests,&job,0)!=pdTRUE)abort();}
  return changed;
}
