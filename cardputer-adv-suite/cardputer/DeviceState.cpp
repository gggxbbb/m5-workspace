#include "DeviceState.h"
#include <esp_random.h>

String randomId() {
  char text[17];
  snprintf(text,sizeof(text),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
  return String(text);
}

void DeviceState::begin() {
  if (!prefs.begin("card-suite",false)) {
    Serial.println("Cannot open device settings");abort();
  }
  if (!prefs.isKey("record")) {
    suite::factoryConfig(config);
  } else {
    JsonDocument saved;
    DeserializationError error;
    if(prefs.getType("record")==PT_STR){
      error=deserializeJson(saved,prefs.getString("record",""));
    } else {
      size_t size=prefs.getBytesLength("record");
      if(!size || size>7000)abort();
      std::vector<uint8_t> bytes(size);
      if(prefs.getBytes("record",bytes.data(),size)!=size)abort();
      error=deserializeJson(saved,static_cast<const uint8_t*>(bytes.data()),size);
    }
    if (error || !saved["config"].is<JsonObject>() ||
        !suite::validateConfig(saved["config"]).empty() || !config.set(saved["config"])) {
      Serial.println("Device configuration unreadable");
      abort();
    }
    ssid=saved["ssid"].as<String>();
    password=saved["pass"].as<String>();
    apiKey=saved["key"].as<String>();
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (!ssid.isEmpty()) WiFi.begin(ssid.c_str(),password.c_str());
}

String DeviceState::persist(const JsonDocument& draft,const String& network,const String& pass,
                            const String& key,unsigned expected) {
  if (expected!=revision()) return "配置已经更新，请重新打开";
  auto error=suite::validateConfig(draft.as<JsonObjectConst>());
  if (!error.empty()) return String(error.c_str());
  JsonDocument next;
  if (!next["config"].set(draft)) return "内存不足";
  next["config"]["revision"]=expected+1;
  next["ssid"]=network;
  next["pass"]=pass;
  next["key"]=key;
  if (next.overflowed()) return "内存不足";
  JsonDocument newConfig;
  if (!newConfig.set(next["config"])) return "内存不足";
  const size_t bytes=measureJson(next);
  if (bytes>7000) return "配置超过设备存储限额";
  String record;
  if (!record.reserve(bytes+1) || serializeJson(next,record)!=bytes) return "配置编码失败";
  if (prefs.putBytes("record",record.c_str(),bytes)!=bytes) return "设备设置写入失败";
  config=std::move(newConfig);
  ssid=network;
  password=pass;
  apiKey=key;
  return "";
}

String DeviceState::save(const JsonDocument& draft,unsigned expected) {
  return persist(draft,ssid,password,apiKey,expected);
}

String DeviceState::setKey(const String& key,unsigned expected) {
  if (key.length()>256) return "密钥过长";
  return persist(config,ssid,password,key,expected);
}

String DeviceState::forgetWifi(unsigned expected) {
  if (attempting) return "正在连接";
  String err=persist(config,"","",apiKey,expected);
  if (err.isEmpty()) WiFi.disconnect(false,false);
  return err;
}

String DeviceState::connectTo(const String& network,const String& pass) {
  if (attempting) return "正在连接";
  if (!network.length() || network.length()>32) return "网络名称需要 1 至 32 字节";
  if (pass.length()>63 || (pass.length() && pass.length()<8)) return "密码需要 8 至 63 字节";
  WiFi.scanDelete();
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false,false);
  candidate=network;
  candidatePass=pass;
  attempting=true;
  lastTrialSucceeded=false;
  trialStart=millis();
  networkMessage="正在连接 "+network;
  WiFi.begin(candidate.c_str(),candidatePass.c_str());
  return "";
}

void DeviceState::tick() {
  if (!attempting) return;
  bool acquired=WiFi.status()==WL_CONNECTED && WiFi.SSID()==candidate && uint32_t(WiFi.localIP())!=0;
  if (acquired) {
    String err=persist(config,candidate,candidatePass,apiKey,revision());
    networkMessage=err.isEmpty() ? "已连接 "+WiFi.localIP().toString() : err;
    if (!err.isEmpty()) acquired=false;
  } else if (millis()-trialStart<18000) {
    return;
  } else {
    networkMessage="连接失败，请检查密码、信号和 DHCP";
  }
  lastTrialSucceeded=acquired;
  attempting=false;
  candidate="";
  candidatePass="";
  WiFi.setAutoReconnect(true);
  if (!acquired) {
    WiFi.disconnect(false,false);
    if (!ssid.isEmpty()) WiFi.begin(ssid.c_str(),password.c_str());
  }
}

String DeviceState::startHotspot() {
  if (hasHotspot()) return "";
  String name="Cardputer-"+randomId().substring(0,5);
  String pass=randomId();
  if (!WiFi.softAP(name.c_str(),pass.c_str())) return "热点启动失败";
  apName=name;
  apPassword=pass;
  return "";
}

void DeviceState::stopHotspot() {
  if (hasHotspot()) WiFi.softAPdisconnect(true);
  apName="";
  apPassword="";
}
