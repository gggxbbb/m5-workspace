#include "App.h"

void App::editor() {
  desktop=false;newDraft();layoutPage(std::min(page,int(draft["pages"].size())-1));
}
void App::layoutPage(int index) {
  JsonArray pages=draft["pages"];
  index=std::clamp(index,0,int(pages.size())-1);
  draftResume=[this,index]{layoutPage(index);};
  JsonObject p=pages[index];
  std::vector<Choice> rows;
  JsonArray cards=p["cards"];
  for (int i=0;i<int(cards.size());++i) {
    auto c=cards[i];
    rows.push_back({String(suite::findType(c["type"] | "")->label)+"   "+c["w"].as<String>()+"×"+c["h"].as<String>(),
                    [this,index,i]{layoutCard(index,i);}});
  }
  rows.push_back({"添加卡片",[this,index]{
    std::vector<Choice> types;
    for (auto t:suite::cardTypes) types.push_back({t.label,[this,index,t]{
      auto p=draft["pages"][index].as<JsonObject>();
      for (int y=0;y<2;++y) for (int x=0;x<2;++x) {
        bool used=false;
        for(JsonObjectConst c:p["cards"].as<JsonArrayConst>())
          if(x>=c["x"].as<int>() && x<c["x"].as<int>()+c["w"].as<int>() && y>=c["y"].as<int>() &&
             y<c["y"].as<int>()+c["h"].as<int>()) used=true;
        if (!used) {suite::addCard(p,randomId().c_str(),t.id,x,y,1,1);layoutCard(index,p["cards"].size()-1);return;}
      }
      ui.notice("本页已满，请先移动卡片或添加页面");
    }});
    ui.menu("添加卡片",std::move(types),[this,index]{layoutPage(index);});
  }});
  rows.push_back({"切换编辑页面",[this,index]{
    std::vector<Choice> choices; auto pages=draft["pages"].as<JsonArray>();
    for(int i=0;i<int(pages.size());++i) choices.push_back({pages[i]["name"].as<String>(),[this,i]{layoutPage(i);}});
    ui.menu("选择页面",std::move(choices),[this,index]{layoutPage(index);});
  }});
  rows.push_back({"新增页面",[this,index]{
    ui.input("新页面名称","",false,[this](String n){
      auto pages=draft["pages"].as<JsonArray>();
      if(!n.length() || n.length()>48 || pages.size()>=12){ui.notice("请检查名称和页面数量");return;}
      suite::addPage(pages,randomId().c_str(),n.c_str()); layoutPage(pages.size()-1);
    },[this,index]{layoutPage(index);});
  }});
  rows.push_back({"重命名页面",[this,index]{ui.input("页面名称",draft["pages"][index]["name"].as<String>(),false,
    [this,index](String n){if(n.length() && n.length()<=48){draft["pages"][index]["name"]=n;layoutPage(index);}else ui.notice("名称无效");},
    [this,index]{layoutPage(index);});}});
  if(index>0) rows.push_back({"页面上移",[this,index]{
    auto pages=draft["pages"].as<JsonArray>(); JsonDocument tmp;tmp.set(pages[index-1]);
    pages[index-1].set(pages[index]);pages[index].set(tmp);layoutPage(index-1);
  }});
  rows.push_back({"设为开机页",[this,index]{draft["home"]=draft["pages"][index]["id"];ui.notice("已选为开机页");}});
  rows.push_back({"删除页面",[this,index]{
    ui.menu("删除此页及其卡片？",{{"取消",[this,index]{layoutPage(index);}},{"删除",[this,index]{
      auto pages=draft["pages"].as<JsonArray>();
      if(pages.size()==1) pages[0]["cards"].to<JsonArray>();
      else {
        bool wasHome=pages[index]["id"]==draft["home"];pages.remove(index);
        if(wasHome) draft["home"]=pages[0]["id"];
      }
      layoutPage(0);
    }}},[this,index]{layoutPage(index);});
  }});
  auto save=[this]{finishDraft([this]{home();});};
  rows.push_back({"保存布局",save});
  ui.menu("编辑 · "+p["name"].as<String>(),std::move(rows),[this]{leaveDraft([this]{home();});});
}
void App::layoutCard(int index,int pos) {
  JsonObject c=draft["pages"][index]["cards"][pos];
  String id=c["id"].as<String>();
  int x=c["x"],y=c["y"],w=c["w"],h=c["h"];
  auto type=suite::findType(c["type"] | "");
  std::vector<Choice> rows={{"移动位置",[=]{placement(id,index,x,y,w,h);}}};
  if(type->resizable) for(int height=1;height<=2;++height) for(int width=1;width<=2;++width)
    rows.push_back({String("尺寸 ")+width+"×"+height,[=]{placement(id,index,std::min(x,2-width),std::min(y,2-height),width,height);}});
  if(c["type"]=="minecraft") rows.push_back({"绑定服务器",[this,index,pos]{
    std::vector<Choice> hosts={{"跟随默认服务器",[this,index,pos]{draft["pages"][index]["cards"][pos].remove("binding");layoutCard(index,pos);}}};
    for (JsonObjectConst s:draft["servers"].as<JsonArrayConst>()) {
      String id=s["id"].as<String>();hosts.push_back({s["name"].as<String>(),[this,index,pos,id]{draft["pages"][index]["cards"][pos]["binding"]=id;layoutCard(index,pos);}});
    }
    ui.menu("数据来源",std::move(hosts),[this,index,pos]{layoutCard(index,pos);});
  }});
  rows.push_back({"移至其他页面",[=]{
    std::vector<Choice> choices; auto pages=draft["pages"].as<JsonArray>();
    for(int i=0;i<int(pages.size());++i) if(i!=index) choices.push_back({pages[i]["name"].as<String>(),[=]{placement(id,i,0,0,w,h);}});
    ui.menu("目标页面",std::move(choices),[=]{layoutCard(index,pos);});
  }});
  rows.push_back({"移除卡片",[=]{draft["pages"][index]["cards"].as<JsonArray>().remove(pos);layoutPage(index);}});
  ui.menu(type->label,std::move(rows),[this,index]{layoutPage(index);});
}
void App::placement(String id,int target,int x,int y,int w,int h) {
  ui.custom("放置卡片","方向键 移动  Enter 放置  Esc 取消",[=](Key k){
    if(k.held || k.released)return;
    if(k.back()){layoutPage(target);return;}
    if(k.enter){
      String pid=draft["pages"][target]["id"].as<String>();
      auto e=suite::placeCard(draft,id.c_str(),pid.c_str(),x,y,w,h,true);
      if(e.empty()) layoutPage(target); else ui.notice(e.c_str());
      return;
    }
    placement(id,target,std::clamp(x+k.dx(),0,2-w),std::clamp(y+k.dy(),0,2-h),w,h);
  },[=]{
    auto& d=M5Cardputer.Display;
    for(int row=0;row<2;++row)for(int col=0;col<2;++col)
      d.drawRoundRect(2+col*120,17+row*52,116,48,5,view::edge);
    const suite::CardType* moving=nullptr;
    const suite::Rect dest{2+x*120,17+y*52,w*120-4,h*52-4};
    bool occupied=false;
    for(JsonObjectConst p:draft["pages"].as<JsonArrayConst>())for(JsonObjectConst c:p["cards"].as<JsonArrayConst>()){
      auto type=suite::findType(c["type"] | "");
      if(c["id"]==id){moving=type;continue;}
      if(p["id"]!=draft["pages"][target]["id"])continue;
      auto r=suite::cardRect(c);
      occupied|=r.x<dest.x+dest.w && dest.x<r.x+r.w && r.y<dest.y+dest.h && dest.y<r.y+r.h;
      view::card(d,r,{view::appIcon(type->id),type->label,""},false);
    }
    if(occupied){
      d.drawRoundRect(dest.x,dest.y,dest.w,dest.h,6,view::orange);
      d.drawRoundRect(dest.x+1,dest.y+1,dest.w-2,dest.h-2,5,view::orange);
    }else if(moving)view::card(d,dest,{view::appIcon(moving->id),moving->label,"放置于此"},true);
  },[this,target]{layoutPage(target);});
  ui.live=false;
}
