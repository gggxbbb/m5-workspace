#include "SuiteView.h"
#include <cstdlib>
#include <iostream>
#include <string>

void check(bool ok,const char* message){
  if(!ok){std::cerr<<message<<'\n';std::exit(1);}
}
std::vector<uint16_t> pixels(lgfx::LGFX_Sprite& d){
  std::vector<uint16_t> result(d.width()*d.height());
  d.readRect(0,0,d.width(),d.height(),result.data());
  return result;
}

int main(){
  lgfx::LGFX_Sprite d;
  d.setPsram(false);d.setColorDepth(16);check(d.createSprite(240,135),"RGB565 display allocation");
  d.setTextWrap(false);
  auto password=[&](const std::string& value,bool reveal){
    d.fillScreen(view::bg);view::input(d,value.c_str(),true,reveal);return pixels(d);
  };
  auto hidden=password("三个字",false);
  check(hidden==password("A;3",false),"One mask per Unicode character");
  check(hidden!=password("三个字",true),"Reveal changes input pixels");
  std::string suffix(64,'W');
  check(password("前缀一"+suffix,true)==password("前缀二"+suffix,true),"Long inputs retain the caret and visible tail");
  d.setFont(&fonts::efontCN_12);
  int room=d.textWidth("名称…");
  d.fillScreen(view::bg);view::label(d,4,7,room,"名称过长的服务器",view::paper);auto clipped=pixels(d);
  d.fillScreen(view::bg);view::label(d,4,7,room,"名称…",view::paper);
  check(clipped==pixels(d),"UTF-8 labels truncate at a complete character");
  for(auto r:{suite::Rect{122,69,116,48},suite::Rect{2,17,236,48},suite::Rect{122,17,116,100},suite::Rect{2,17,236,100}}){
    d.fillScreen(view::bg);const auto background=pixels(d);
    view::card(d,r,{view::Icon::Server,"名称过长的服务器","12222/20000","135 ms","12 分钟前","旧"},true,{73,84,65});
    const auto drawn=pixels(d);
    check(drawn!=background,"Card renders");
    for(int y=0;y<d.height();++y)for(int x=0;x<d.width();++x){
      if(x<r.x || x>=r.x+r.w || y<r.y || y>=r.y+r.h)
        check(drawn[y*d.width()+x]==background[y*d.width()+x],"Card modified a neighboring cell or system bar");
    }
    view::card(d,r,{view::Icon::Server,"名称过长的服务器","12222/20000","135 ms","12 分钟前","旧"},false,{73,84,65});
    check(drawn!=pixels(d),"Focus is visible in every size");
  }
}
