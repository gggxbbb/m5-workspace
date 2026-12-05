#include "App.h"

void App::newDraft() {
  draftRevision=state.revision();
  if (!draft.set(state.config)) abort();
}
void App::finishDraft(Action done) {
  String error=state.save(draft,draftRevision);
  if (error.length()) { ui.notice(error); return; }
  draft.clear();
  done();
  ui.notice("设置已保存");
}
void App::leaveDraft(Action destination) {
  if (!draft.is<JsonObject>() || draft.as<JsonObjectConst>()==state.config.as<JsonObjectConst>()) {
    draft.clear();
    destination();
    return;
  }
  Action resume=draftResume;
  std::vector<Choice> choices={{"继续编辑",resume}};
  if (draftRevision==state.revision())
    choices.push_back({"保存改动",[this,destination]{finishDraft(destination);}});
  else
    choices.push_back({"放弃草稿并重新加载",[this,resume]{newDraft();resume();}});
  choices.push_back({"放弃改动并离开",[this,destination]{draft.clear();destination();}});
  ui.menu("离开编辑",std::move(choices),resume);
}
void App::settings() {
  desktop=false; scanPending=false;
  std::vector<Choice> rows={{"网络",[this]{network();}},{"桌面编辑",[this]{editor();}}};
  for (String name:{"桌面与按键","显示与声音","Minecraft","DeepSeek","风扇","工具"})
    rows.push_back({name,[this,name]{newDraft();group(name);}});
  ui.menu("设置",std::move(rows),[this]{home();});
}

void App::group(String name) {
  draftResume=[this,name]{group(name);};
  std::vector<Choice> rows;
  for (auto f:suite::fields) if (name==f.group) {
    JsonVariantConst v=draft["settings"][f.key];
    String display=f.kind==suite::ValueKind::Toggle?(v.as<bool>()?"开":"关"):v.as<String>();
    rows.push_back({String(f.label)+"   "+display,[this,f]{editField(f);}});
  }
  if (name=="DeepSeek") rows.push_back({state.apiKey.length()?"更换已设置的密钥":"输入 API 密钥",[this]{
    unsigned rev=draftRevision;
    ui.input("新密钥（留空清除）","",true,[this,rev](String value){
      String error=state.setKey(value,rev);
      if (error.length()) {ui.notice(error);return;}
      draftRevision=state.revision();draft["revision"]=draftRevision;
      group("DeepSeek"); ui.notice("密钥已保存");
    },[this]{group("DeepSeek");});
  }});
  if(name=="风扇"){
    for(size_t i=0;i<draft["presets"].size();++i)rows.push_back({draft["presets"][i]["name"].as<String>(),[this,i]{presetOptions(i);}});
    rows.push_back({"添加风扇预设",[this]{
      auto presets=draft["presets"].as<JsonArray>();
      if(presets.size()>=9){ui.notice("最多九个预设");return;}
      auto p=presets.add<JsonObject>();p["name"]="新预设";p["speed"]=30;p["light"]=0;p["nature"]=false;
      presetOptions(presets.size()-1);
    }});
    rows.push_back({"写入风扇设备设置",[this]{fanSettings();}});
  }
  if (name=="Minecraft") {
    JsonArray hosts=draft["servers"];
    for (size_t i=0;i<hosts.size();++i) rows.push_back({hosts[i]["name"].as<String>(),[this,i]{serverOptions(i);}});
    rows.push_back({"添加服务器",[this]{
      ui.input("服务器域名或 IP","",false,[this](String host){
        if (!host.length()) {ui.notice("请输入服务器地址");return;}
        suite::addServer(draft.as<JsonObject>(),randomId().c_str(),host.c_str());
        serverOptions(draft["servers"].size()-1);
      },[this]{group("Minecraft");});
    }});
  }
  rows.push_back({"保存设置",[this]{finishDraft([this]{settings();});}});
  ui.menu(name,std::move(rows),[this]{leaveDraft([this]{settings();});});
}

void App::editField(suite::Field f) {
  auto v=draft["settings"][f.key];
  if (f.kind==suite::ValueKind::Toggle) {v.set(!v.as<bool>());group(f.group);return;}
  ui.input(f.label,v.as<String>(),false,[this,f](String value){
    if (f.kind==suite::ValueKind::Text) draft["settings"][f.key]=value;
    else {
      char* end=nullptr;
      double n=strtod(value.c_str(),&end);
      if (end==value.c_str() || *end || !std::isfinite(n) || n<f.minimum || n>f.maximum) {
        ui.notice("数值超出范围"); return;
      }
      draft["settings"][f.key]=n;
    }
    group(f.group);
  },[this,f]{group(f.group);});
}

void App::presetOptions(size_t index){
  auto p=draft["presets"][index].as<JsonObject>();
  std::vector<Choice> rows;
  for(auto key:{"name","speed","light"}){
    String label=strcmp(key,"name")==0?"名称":strcmp(key,"speed")==0?"风速":"灯光档位";
    rows.push_back({label+"   "+p[key].as<String>(),[this,index,key,label]{
      ui.input(label,draft["presets"][index][key].as<String>(),false,[this,index,key](String text){
        if(strcmp(key,"name")==0)draft["presets"][index][key]=text;
        else{
          char* end=nullptr;long v=strtol(text.c_str(),&end,10);
          if(end==text.c_str()||*end||v<0||v>(strcmp(key,"speed")==0?100:4)){ui.notice("数值超出范围");return;}
          draft["presets"][index][key]=v;
        }
        presetOptions(index);
      },[this,index]{presetOptions(index);});
    }});
  }
  rows.push_back({p["nature"].as<bool>()?"自然风   开":"自然风   关",[this,index]{draft["presets"][index]["nature"]=!draft["presets"][index]["nature"].as<bool>();presetOptions(index);}});
  rows.push_back({"移除预设",[this,index]{draft["presets"].as<JsonArray>().remove(index);group("风扇");}});
  ui.menu("风扇预设",std::move(rows),[this]{group("风扇");});
}

void App::serverOptions(size_t i) {
  JsonObject server=draft["servers"][i];
  std::vector<Choice> rows;
  const char* labels[]={"名称","服务器地址","实际连接域名","端口","协议编号","刷新秒数","超时秒数"};
  const char* keys[]={"name","host","connectHost","port","protocol","refresh","timeout"};
  for (int j=0;j<7;++j) {
    String key=keys[j], label=labels[j];
    String current=server[key].as<String>();
    rows.push_back({label+"   "+current,[this,i,key,label,j,current]{
      ui.input(label,current,false,[this,i,key,j](String value){
        if (j<3) draft["servers"][i][key]=value;
        else {
          char* end=nullptr; long n=strtol(value.c_str(),&end,10);
          if (end==value.c_str() || *end) {ui.notice("请输入整数");return;}
          draft["servers"][i][key]=n;
        }
        serverOptions(i);
      },[this,i]{serverOptions(i);});
    }});
  }
  rows.push_back({"设为默认服务器",[this,i]{draft["defaultServer"]=draft["servers"][i]["id"];group("Minecraft");}});
  rows.push_back({"移除服务器",[this,i]{
    if (draft["defaultServer"]==draft["servers"][i]["id"]) draft["defaultServer"]="";
    draft["servers"].as<JsonArray>().remove(i);group("Minecraft");
  }});
  ui.menu(server["name"].as<String>(),std::move(rows),[this]{group("Minecraft");});
}

void App::network() {
  desktop=false; scanPending=false; trialScreen=false; retryPass="";
  std::vector<Choice> rows={{"扫描 Wi-Fi",[this]{scan(true);}},
    {"输入隐藏网络名称",[this]{ui.input("网络名称","",false,[this](String n){passwordFor(n);},[this]{network();});}},
    {"网页管理",[this]{web();}},{"校时设置",[this]{newDraft();group("网络");}}};
  if (!state.ssid.isEmpty()) rows.push_back({"忘记 "+state.ssid,[this]{
    ui.menu("忘记此网络？",{{"取消",[this]{network();}},{"确认忘记",[this]{
      String err=state.forgetWifi(state.revision());network();ui.notice(err.length()?err:"已忘记网络");
    }}},[this]{network();});
  }});
  ui.menu(state.online()?WiFi.localIP().toString():"网络",std::move(rows),[this]{settings();});
}
void App::scan(bool refresh) {
  desktop=false;
  if (refresh) {
    WiFi.scanDelete();
    int status=WiFi.scanNetworks(true,true);
    if (status==WIFI_SCAN_RUNNING) {
      ui.menu("正在扫描 Wi-Fi",{{"取消",[this]{network();}}},[this]{network();});
      scanPending=true;
      ui.onLeave=[this]{scanPending=false;};
      return;
    }
  }
  scanPending=false;
  int count=WiFi.scanComplete();
  std::vector<Choice> rows;
  std::set<String> names;
  for (int i=0;i<count;++i) {
    String n=WiFi.SSID(i);
    if (n.isEmpty() || !names.insert(n).second) continue;
    bool open=WiFi.encryptionType(i)==WIFI_AUTH_OPEN;
    rows.push_back({n+"   "+String(WiFi.RSSI(i)),[this,n,open]{if (open) connect(n,""); else passwordFor(n);}});
  }
  rows.push_back({"手动输入名称",[this]{ui.input("网络名称","",false,[this](String n){passwordFor(n);},[this]{network();});}});
  rows.push_back({"重新扫描",[this]{scan(true);}});
  ui.menu("选择网络",std::move(rows),[this]{network();});
  if (count<0) ui.notice("扫描失败，可以重试");
}
void App::passwordFor(String name,String initial) {
  ui.input(name,initial,true,[this,name](String p){connect(name,p);},[this]{network();});
}
void App::connect(String name,String pass) {
  String error=state.connectTo(name,pass);
  if (error.length()) {ui.notice(error);return;}
  retrySsid=name;retryPass=pass;
  ui.menu("正在连接 "+name,{},[this]{network();});
  trialScreen=true;
  ui.onLeave=[this]{trialScreen=false;retryPass="";};
}
