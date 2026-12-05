#include "WebAdmin.h"
#include "App.h"
#include "WebPage.h"
#include "Feeds.h"
#include "Fan.h"
#include <LittleFS.h>
#include <esp_random.h>

WebAdmin admin;

void WebAdmin::open(DeviceState& state) {
  device=&state;
  if(!registered) {
    const char* headers[]={"Origin","Cookie","X-Cardputer"};
    http.collectHeaders(headers,3);
    pending=xSemaphoreCreateBinary();
    handled=xSemaphoreCreateBinary();
    http.onNotFound([this]{handleIncoming();});
    if(!pending || !handled || xTaskCreatePinnedToCore([](void* self){
        static_cast<WebAdmin*>(self)->serve();
      },"suite-http",6144,this,1,nullptr,0)!=pdPASS)abort();
    registered=true;
  }
  if(!active) {
    ++generation;active=true;
  }
  if(code.isEmpty()) code=String(100000+esp_random()%900000);
  lastUse=millis();
}
void WebAdmin::close() {
  active=false;++generation;code="";
  for(auto& session:sessions)session={};
  if(device) device->stopHotspot();
}
void WebAdmin::tick() {
  if(active && millis()-lastUse>300000)close();
  if(!registered || xSemaphoreTake(pending,0)!=pdTRUE)return;
  if(active && requestGeneration==generation.load())request();
  else reply(403,"管理会话已关闭");
  xSemaphoreGive(handled);
}
void WebAdmin::serve() {
  bool listening=false;
  for(;;){
    uint32_t current=generation.load();
    if(listening && (!active || current!=listenerGeneration)){http.stop();listening=false;}
    if(active && !listening){http.begin();listening=true;listenerGeneration=current;}
    if(listening)http.handleClient();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
void WebAdmin::handleIncoming() {
  // 主循环处理设备状态。网络任务在此等待，独占后续的网络发送。
  requestGeneration=listenerGeneration;
  content=Content::Json;responseStatus=200;responseBody="";
  xSemaphoreGive(pending);
  if(xSemaphoreTake(handled,portMAX_DELAY)!=pdTRUE)abort();
  if(active && requestGeneration==generation.load()){
    switch(content){
      case Content::Page: http.send_P(200,"text/html; charset=utf-8",webPage);break;
      case Content::Raw: http.streamFile(responseFile,"application/json");break;
      case Content::Json: http.send(responseStatus,"application/json; charset=utf-8",responseBody);break;
    }
  }
  responseFile.close();
  responseBody=String();
}
void WebAdmin::reply(int status,const String& message) {
  JsonDocument d;d["message"]=message;
  responseStatus=status;serializeJson(d,responseBody);
}
void WebAdmin::describe() {
  JsonDocument out;
  out["config"].set(device->config);
  out["ssid"]=device->ssid;
  out["online"]=device->online();
  out["hasKey"]=!device->apiKey.isEmpty();
  out["direct"]=device->hasHotspot() && http.client().localIP()==WiFi.softAPIP();
  out["networkMessage"]=device->networkMessage;
  auto descriptors=out["fields"].to<JsonArray>();
  for(auto f:suite::fields) {
    auto item=descriptors.add<JsonObject>();item["key"]=f.key;item["label"]=f.label;item["group"]=f.group;
    item["kind"]=int(f.kind);item["min"]=f.minimum;item["max"]=f.maximum;
  }
  auto types=out["types"].to<JsonArray>();
  for(auto t:suite::cardTypes){auto o=types.add<JsonObject>();o["id"]=t.id;o["name"]=t.label;o["resize"]=t.resizable;}
  if(out.overflowed()){reply(503,"内存不足");return;}
  serializeJson(out,responseBody);
}
void WebAdmin::request() {
  String local=http.client().localIP().toString();
  String host=http.hostHeader();
  if(host!=local && host!=local+":80"){reply(403,"地址无效");return;}
  http.sendHeader("Cache-Control","no-store");
  http.sendHeader("X-Frame-Options","DENY");
  http.sendHeader("X-Content-Type-Options","nosniff");
  if(http.method()==HTTP_GET && http.uri()=="/") {
    content=Content::Page;return;
  }
  bool post=http.method()==HTTP_POST;
  String origin=http.header("Origin");
  if(post && (http.header("X-Cardputer")!="1" || (origin.length() && origin!="http://"+host))) {
    reply(403,"请求来源无效");return;
  }
  if(post && http.uri()=="/pair") {
    if(lastPair && millis()-lastPair<1200){reply(429,"请稍后重试");return;}
    lastPair=millis();
    if(code.isEmpty() || http.arg("plain")!=code){reply(403,"配对码无效");return;}
    auto* chosen=&sessions[0];
    for(auto& s:sessions){
      if(s.cookie.isEmpty()){chosen=&s;break;}
      if(millis()-s.used>millis()-chosen->used)chosen=&s;
    }
    chosen->cookie="suite="+randomId()+randomId();chosen->used=millis();code="";lastUse=millis();
    http.sendHeader("Set-Cookie",chosen->cookie+"; HttpOnly; SameSite=Strict; Path=/");
    reply(200,"已配对");return;
  }
  Session* current=nullptr;
  String cookies="; "+http.header("Cookie")+";";
  for(auto& s:sessions)
    if(!s.cookie.isEmpty() && millis()-s.used<300000 && cookies.indexOf("; "+s.cookie+";")>=0)current=&s;
  if(!current){reply(401,"请使用机身配对码");return;}
  if(http.uri()!="/revision"){current->used=millis();lastUse=millis();}
  if(!post && http.uri()=="/api"){describe();return;}
  if(!post && http.uri()=="/raw"){
    if(feeds.rawState!="ready" || feeds.rawServer!=http.arg("id")){reply(404,"尚无诊断结果");return;}
    responseFile=LittleFS.open("/motd.json","r");
    if(!responseFile){reply(503,"无法读取诊断结果");return;}
    content=Content::Raw;return;
  }
  if(!post && http.uri()=="/revision"){
    JsonDocument d;d["revision"]=device->revision();d["network"]=device->networkMessage;
    d["rawState"]=feeds.rawState;d["rawError"]=feeds.rawError;
    d["fanMessage"]=String(fan.read().message);
    serializeJson(d,responseBody);return;
  }
  if(!post){reply(404,"未知页面");return;}
  String body=http.arg("plain");
  if(body.length()>7800){reply(413,"数据过长");return;}
  JsonDocument data;
  if(deserializeJson(data,body)){reply(400,"JSON 格式无效");return;}
  if(data["revision"].as<unsigned>()!=device->revision()){reply(409,"配置已更新，请重新加载");return;}
  String err;
  if(http.uri()=="/query"){
    err=feeds.requestRaw(data["id"] | "",*device);
  } else if(http.uri()=="/fan"){
    if(!fan.read().connected){reply(409,"请先在机身连接风扇");return;}
    String op=data["op"] | "";
    int value=data["value"] | -1;
    Fan::Command c{};
    struct Control{const char* key; Fan::Op op;int maximum;};
    static constexpr Control controls[]={{"turbo",Fan::TurboTime,600},{"shutdown",Fan::Shutdown,65535},
      {"geardown",Fan::GearDown,1},{"name",Fan::NameSuffix,1},{"out",Fan::Output,1},{"in",Fan::Input,1},{"high",Fan::HighPower,1}};
    bool valid=false;
    if(op=="calibration" && data["values"].size()==4){
      valid=true;c.op=Fan::Calibrate;
      for(int i=0;i<4;++i){JsonVariantConst v=data["values"][i];if(!v.is<unsigned>()||v.as<unsigned>()>100){valid=false;break;}c.calibration[i]=v.as<unsigned>();}
    } else for(auto control:controls)if(op==control.key && data["value"].is<int>() && value>=0 && value<=control.maximum){
      valid=true;c.op=control.op;c.value=value;break;
    }
    if(!valid){reply(422,"风扇参数无效");return;}
    if(!fan.send(c))err="风扇命令队列已满";
  } else if(http.uri()=="/save") {
    JsonDocument config;
    for(auto key:{"format","revision","home","pages","servers","presets","defaultServer","settings"})
      config[key].set(data["config"][key]);
    err=device->save(config,device->revision());
  } else {
    if(!device->hasHotspot() || http.client().localIP()!=WiFi.softAPIP()){reply(403,"请在机身或直连热点中操作");return;}
    if(http.uri()=="/wifi") err=device->connectTo(data["ssid"] | "",data["password"] | "");
    else if(http.uri()=="/key") err=device->setKey(data["value"] | "",device->revision());
    else if(http.uri()=="/forget") err=device->forgetWifi(device->revision());
    else if(http.uri()=="/scan"){
      int n=WiFi.scanComplete();
      if(n==WIFI_SCAN_FAILED){WiFi.scanNetworks(true,true);n=WIFI_SCAN_RUNNING;}
      JsonDocument out;
      auto networks=out["networks"].to<JsonArray>();
      out["running"]=n==WIFI_SCAN_RUNNING;
      for(int i=0;i<n;++i){auto item=networks.add<JsonObject>();item["ssid"]=WiFi.SSID(i);item["open"]=WiFi.encryptionType(i)==WIFI_AUTH_OPEN;}
      if(n>=0)WiFi.scanDelete();
      serializeJson(out,responseBody);return;
    } else {reply(404,"未知操作");return;}
  }
  reply(err.length()?422:200,err.length()?err:"已受理");
}

void App::web() {
  desktop=false;
  if(!state.online() && !state.hasHotspot()) {
    String err=state.startHotspot();if(err.length()){ui.notice(err);return;}
  }
  admin.open(state);
  auto qr=[this](bool wifi){
    String value=wifi?"WIFI:T:WPA;S:"+state.apName+";P:"+state.apPassword+";;":
      "http://"+(state.hasHotspot()?WiFi.softAPIP():WiFi.localIP()).toString()+"/";
    ui.custom(wifi?"连接设备热点":"打开配置网页","Esc 返回",[this](Key k){if(!k.held && !k.released && (k.back()||k.enter))web();},
      [this,wifi,value]{
        M5Cardputer.Display.qrcode(value.c_str(),4,17,100,4,true);
        ui.line(109,23,128,wifi?state.apName:"配对码",Panel::muted);
        ui.line(109,45,128,wifi?state.apPassword:admin.code);
        if(!wifi)ui.line(109,76,128,state.hasHotspot()?WiFi.softAPIP().toString():WiFi.localIP().toString());
      },[this]{web();});
  };
  std::vector<Choice> rows;
  if(state.hasHotspot()) rows.push_back({"热点二维码 · "+state.apName,[qr]{qr(true);}});
  else rows.push_back({"开启直连热点",[this]{String err=state.startHotspot();if(err.length())ui.notice(err);else web();}});
  rows.push_back({"网页二维码 · "+(state.hasHotspot()?WiFi.softAPIP():WiFi.localIP()).toString(),[qr]{qr(false);}});
  rows.push_back({"配对码 "+admin.code,[qr]{qr(false);}});
  auto close=[this]{admin.close();home();};
  rows.push_back({"保持管理并返回桌面",[this]{home();}});
  rows.push_back({"关闭管理",close});
  ui.menu("网页管理",std::move(rows),close);
}
