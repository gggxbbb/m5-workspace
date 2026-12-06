#pragma once

#include <ArduinoJson.h>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>

namespace suite {

struct CardType {
  const char* id;
  const char* label;
  bool resizable;
};

inline constexpr CardType cardTypes[] = {
    {"minecraft", "Minecraft", true}, {"clock", "北京时间", true},
    {"balance", "DeepSeek", true}, {"fan", "风扇", true},
    {"tools", "工具", false}, {"settings", "设置", false}};

inline const CardType* findType(const char* id) {
  for (const auto& type : cardTypes)
    if (strcmp(type.id, id) == 0) return &type;
  return nullptr;
}

struct Rect { int x, y, w, h; };

inline Rect cardRect(JsonObjectConst card) {
  return {2 + 120 * card["x"].as<int>(), 17 + 52 * card["y"].as<int>(),
          120 * card["w"].as<int>() - 4, 52 * card["h"].as<int>() - 4};
}

inline int nextFocus(JsonArrayConst cards,int focus,int dx,int dy) {
  if(focus<0 || focus>=int(cards.size()))return 0;
  auto from=cardRect(cards[focus]);
  int best=INT_MAX,target=focus;
  for(size_t i=0;i<cards.size();++i){
    auto to=cardRect(cards[i]);
    int x=to.x+to.w/2-from.x-from.w/2, y=to.y+to.h/2-from.y-from.h/2;
    int along=x*dx+y*dy;
    if(along<=0)continue;
    int score=along+3*std::abs(x*dy-y*dx);
    if(score<best){best=score;target=int(i);}
  }
  return target;
}

inline JsonObject addPage(JsonArray pages, const char* id, const char* name) {
  auto page = pages.add<JsonObject>();
  page["id"] = std::string(id);
  page["name"] = std::string(name);
  page["cards"].to<JsonArray>();
  return page;
}

inline JsonObject addCard(JsonObject page, const char* id, const char* type,
                          int x, int y, int w, int h) {
  auto card = page["cards"].as<JsonArray>().add<JsonObject>();
  card["id"] = std::string(id);
  card["type"] = std::string(type);
  card["x"] = x;
  card["y"] = y;
  card["w"] = w;
  card["h"] = h;
  return card;
}

inline void factoryDesktop(JsonObject config) {
  config["home"] = "main";
  auto pages = config["pages"].to<JsonArray>();
  auto main = addPage(pages, "main", "首页");
  addCard(main, "server", "minecraft", 0, 0, 1, 2);
  addCard(main, "time", "clock", 1, 0, 1, 1);
  addCard(main, "money", "balance", 1, 1, 1, 1);
  auto devices = addPage(pages, "devices", "设备");
  addCard(devices, "fan", "fan", 0, 0, 1, 2);
  addCard(devices, "tools", "tools", 1, 0, 1, 1);
  addCard(devices, "prefs", "settings", 1, 1, 1, 1);
}

inline bool shortText(JsonVariantConst value, size_t minimum, size_t maximum) {
  if (!value.is<const char*>()) return false;
  const JsonString s = value.as<JsonString>();
  return s.size() >= minimum && s.size() <= maximum && strlen(s.c_str()) == s.size();
}

inline std::string validateDesktop(JsonObjectConst config) {
  JsonArrayConst pages = config["pages"];
  if (pages.size() == 0 || pages.size() > 12) return "桌面需要 1 至 12 页";
  std::set<std::string> pageIds, cardIds;
  for (JsonObjectConst page : pages) {
    if (!shortText(page["id"], 1, 32) || !shortText(page["name"], 1, 48) ||
        !pageIds.insert(page["id"].as<const char*>()).second) return "页面名称或标识无效";
    if (!page["cards"].is<JsonArrayConst>()) return "卡片列表无效";
    int occupied = 0;
    for (JsonObjectConst card : page["cards"].as<JsonArrayConst>()) {
      if (!shortText(card["id"], 1, 32) || !cardIds.insert(card["id"].as<const char*>()).second) return "卡片标识无效";
      if (!card["binding"].isNull() && !shortText(card["binding"], 0, 32)) return "绑定标识过长";
      const CardType* type = findType(card["type"] | "");
      if (!type) return "未知卡片";
      for (auto key : {"x", "y", "w", "h"})
        if (!card[key].is<int>()) return "卡片坐标无效";
      int x = card["x"], y = card["y"], w = card["w"], h = card["h"];
      if (x < 0 || x > 1 || y < 0 || y > 1 || w < 1 || w > 2-x || h < 1 || h > 2-y)
        return "卡片超出页面边界";
      if (!type->resizable && (w != 1 || h != 1)) return "该卡片仅支持四分之一屏";
      for (int row = y; row < y+h; ++row) for (int col = x; col < x+w; ++col) {
        int bit = 1 << (row * 2 + col);
        if (occupied & bit) return "此位置已有卡片";
        occupied |= bit;
      }
    }
  }
  if (!pageIds.count(config["home"] | "")) return "开机页不存在";
  return {};
}

inline std::string placeCard(JsonDocument& draft,const std::string& id,const std::string& pageId,
                             int x,int y,int w,int h,bool allowSwap) {
  JsonDocument next;
  if (!next.set(draft)) return "内存不足";
  JsonObject source,target,card;
  size_t origin=0;
  for (JsonObject p : next["pages"].as<JsonArray>()) {
    if (p["id"]==pageId) target=p;
    JsonArray cards=p["cards"];
    for (size_t i=0;i<cards.size();++i) if (cards[i]["id"]==id) {
      source=p; card=cards[i].as<JsonObject>(); origin=i;
    }
  }
  if (!card || !target) return "卡片或目标页不存在";
  if (x<0 || x>1 || y<0 || y>1 || w<1 || w>2-x || h<1 || h>2-y) return "卡片超出页面边界";
  JsonArray dest=target["cards"];
  for (JsonObject other : dest) {
    if (other["id"]==id) continue;
    int ox=other["x"],oy=other["y"],ow=other["w"],oh=other["h"];
    if (x>=ox+ow || ox>=x+w || y>=oy+oh || oy>=y+h) continue;
    if (!allowSwap || source["id"]!=target["id"] || ox!=x || oy!=y || ow!=w || oh!=h ||
        card["w"]!=w || card["h"]!=h) return "目标位置已占用";
    other["x"]=card["x"];other["y"]=card["y"];
  }
  card["x"]=x;card["y"]=y;card["w"]=w;card["h"]=h;
  if (source["id"]!=target["id"]) {
    if (!dest.add(card)) return "内存不足";
    source["cards"].as<JsonArray>().remove(origin);
  }
  auto error=validateDesktop(next.as<JsonObjectConst>());
  if (!error.empty()) return error;
  draft=std::move(next);
  return {};
}

}  // namespace suite
