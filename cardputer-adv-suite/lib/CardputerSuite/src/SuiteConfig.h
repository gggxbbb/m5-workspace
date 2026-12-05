#pragma once
#include "SuiteDesktop.h"
#include <LiangziModel.h>
#include <cctype>
#include <cmath>

namespace suite {

enum class ValueKind { Text, Number, Toggle };
struct Field {
  const char* group;
  const char* key;
  const char* label;
  ValueKind kind;
  const char* initial;
  double minimum;
  double maximum;
};

inline constexpr Field fields[] = {
    {"网络","ntp","校时服务器",ValueKind::Text,"ntp.aliyun.com",1,96},
    {"显示与声音","brightness","亮度",ValueKind::Number,"150",10,255},
    {"显示与声音","sleep","息屏时间（秒，0 为常亮）",ValueKind::Number,"120",0,3600},
    {"显示与声音","volume","音量",ValueKind::Number,"80",0,255},
    {"显示与声音","mcRotation","服务器显示方向（1 或 3）",ValueKind::Number,"1",1,3},
    {"显示与声音","clockRotation","时钟显示方向（0 至 3）",ValueKind::Number,"1",0,3},
    {"显示与声音","autoRotate","时钟自动旋转",ValueKind::Toggle,"0",0,1},
    {"DeepSeek","balanceWarn","低余额阈值",ValueKind::Number,"10",0,1000000},
    {"DeepSeek","alerts","峰谷和消费声音提醒",ValueKind::Toggle,"0",0,1},
    {"DeepSeek","peakRanges","自定义高峰时段",ValueKind::Text,"",0,120},
    {"风扇","fanDevice","默认风扇地址",ValueKind::Text,"",0,17},
    {"工具","demoRandom","演示随机提示音",ValueKind::Toggle,"1",0,1},
    {"工具","usbEnabled","启用 USB 关机工具",ValueKind::Toggle,"0",0,1},
    {"工具","nowInterval","广播间隔（毫秒）",ValueKind::Number,"1000",200,60000},
    {"桌面与按键","shortcuts","服务器、余额、风扇、工具、网页快捷键",ValueKind::Text,"mdfuw",5,5}};

inline void factoryConfig(JsonDocument& doc) {
  JsonObject root = doc.to<JsonObject>();
  root["format"] = 1;
  root["revision"] = 1;
  factoryDesktop(root);
  JsonObject options = root["settings"].to<JsonObject>();
  for (const auto& f : fields) {
    switch (f.kind) {
      case ValueKind::Text: options[f.key] = f.initial; break;
      case ValueKind::Number: options[f.key] = atof(f.initial); break;
      case ValueKind::Toggle: options[f.key] = strcmp(f.initial,"1") == 0; break;
    }
  }
  root["servers"].to<JsonArray>();
  root["presets"].to<JsonArray>();
  root["defaultServer"] = "";
}

inline bool validRanges(const char* ranges) {
  if (!*ranges) return true;
  int lastEnd = -1;
  int numberOfRanges = 0;
  while (*ranges) {
    if (++numberOfRanges > liangzi::kMaxPeakRanges) return false;
    int sh, sm, eh, em, count = 0;
    if (sscanf(ranges,"%2d:%2d-%2d:%2d%n",&sh,&sm,&eh,&em,&count) != 4 ||
        count != 11 || sh < 0 || sh > 23 || eh < 0 || eh > 24 || sm < 0 ||
        sm > 59 || em < 0 || em > 59 || (eh == 24 && em != 0)) return false;
    int start = sh*60+sm, end = eh*60+em;
    if (start < lastEnd || end <= start) return false;
    lastEnd = end;
    ranges += count;
    if (*ranges == 0) return true;
    if (*ranges++ != ',' || !*ranges) return false;
  }
  return true;
}

inline std::string validateConfig(JsonObjectConst cfg) {
  if ((cfg["format"] | 0) != 1) return "配置格式无效";
  auto err = validateDesktop(cfg);
  if (!err.empty()) return err;
  JsonObjectConst options = cfg["settings"];
  for (const auto& f : fields) {
    auto v = options[f.key];
    bool valid = false;
    switch (f.kind) {
      case ValueKind::Text: valid = shortText(v, size_t(f.minimum), size_t(f.maximum)); break;
      case ValueKind::Toggle: valid = v.is<bool>(); break;
      case ValueKind::Number: {
        double n = v.as<double>();
        valid = v.is<double>() && std::isfinite(n) && n >= f.minimum && n <= f.maximum &&
                (strcmp(f.key,"balanceWarn")==0 || floor(n)==n);
        break;
      }
    }
    if (!valid) return std::string("请检查") + f.label;
  }
  if (options["mcRotation"] == 2) return "服务器显示方向应为 1 或 3";
  if (!validRanges(options["peakRanges"].as<const char*>())) return "时段格式为 09:00-12:00,14:00-18:00";
  std::set<char> keys;
  for (char c : options["shortcuts"].as<std::string>())
    if (c < 'a' || c > 'z' || !keys.insert(c).second) return "快捷键需要五个不同的小写字母";
  std::set<std::string> hosts;
  JsonArrayConst servers = cfg["servers"];
  if (!servers || servers.size() > 16) return "最多保存 16 个服务器";
  for (JsonObjectConst s : servers) {
    if (!shortText(s["id"],1,32) || !hosts.insert(s["id"].as<const char*>()).second ||
        !shortText(s["name"],1,64) || !shortText(s["host"],1,253) ||
        !shortText(s["connectHost"],0,253)) return "服务器名称或地址无效";
    for (auto k : {"port","protocol","refresh","timeout"}) if (!s[k].is<int>()) return "服务器参数需要整数";
    int port=s["port"], refresh=s["refresh"], timeout=s["timeout"];
    if (port<1 || port>65535 || refresh<10 || refresh>3600 || timeout<1 || timeout>30 || s["protocol"].as<int>()<0)
      return "服务器端口或时间超出范围";
  }
  if (!shortText(cfg["defaultServer"],0,32)) return "默认服务器无效";
  std::string def=cfg["defaultServer"].as<std::string>();
  if (!def.empty() && !hosts.count(def)) return "默认服务器不存在";
  JsonArrayConst presets=cfg["presets"];
  if (!presets || presets.size()>9) return "最多保存九个风扇预设";
  for (JsonObjectConst p : presets)
    if (!shortText(p["name"],1,48) || !p["speed"].is<int>() || p["speed"].as<int>()<0 ||
        p["speed"].as<int>()>100 || !p["nature"].is<bool>() ||
        !p["light"].is<unsigned>() || p["light"].as<unsigned>()>4) return "风扇预设无效";
  return {};
}

inline JsonObject addServer(JsonObject cfg, const char* id, const char* host) {
  auto s = cfg["servers"].as<JsonArray>().add<JsonObject>();
  s["id"]=std::string(id);
  s["name"]=std::string(host);
  s["host"]=std::string(host);
  s["connectHost"]="";
  s["port"]=25565;
  s["protocol"]=47;
  s["refresh"]=30;
  s["timeout"]=5;
  if (cfg["defaultServer"] == "") cfg["defaultServer"]=std::string(id);
  return s;
}

}  // namespace suite
