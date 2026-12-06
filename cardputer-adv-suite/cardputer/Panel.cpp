#include "Panel.h"

void Panel::custom(String title,String hint,std::function<void(Key)> handler,Action draw,Action parent) {
  if(onLeave){auto leave=std::move(onLeave);onLeave={};leave();}
  incremental=false;clearNext=true;live=true;
  ++generation;
  heading=title; footer=hint; handle=std::move(handler); paint=std::move(draw); back=std::move(parent);
  rows.clear(); buffer=""; submit={}; mode=Custom; dirty=true;
}
void Panel::menu(String title,std::vector<Choice> choices,Action parent,int index) {
  custom(title,choices.empty()?"Esc 返回":view::menuKeys,{},{},std::move(parent));
  mode=Menu;
  rows=std::move(choices);
  selected=std::max(0,std::min(index,int(rows.size())-1));
}
void Panel::input(String title,String value,bool secret,std::function<void(String)> done,Action cancel) {
  custom(title,secret ? view::passwordKeys : "Enter 确认  Fn+Del 取消",{},{},std::move(cancel));
  mode=Text; buffer=std::move(value); masked=secret; reveal=false; submit=std::move(done);
}
void Panel::notice(const String& text) {
  message=text; messageUntil=millis()+3500; dirty=true;
}
void Panel::key(Key k) {
  Action action;
  if (mode==Custom) {
    auto handler=handle;
    if (handler) handler(k);
    return;
  }
  if (k.released || (k.held && (mode!=Menu || !k.dy()))) return;
  if (mode==Text) {
    if (k.fn && k.del) action=back;
    else if (k.fn && tolower(k.ch)=='v' && masked) reveal=!reveal;
    else if (k.enter) {
      auto done=submit;
      String entered=buffer;
      if (done) done(entered);
    } else if (k.del && buffer.length()) {
      size_t pos=buffer.length()-1;
      while (pos && (uint8_t(buffer[pos])&0xc0)==0x80) --pos;
      buffer.remove(pos);
    } else if (!k.fn && k.ch>=32 && buffer.length()<256) buffer+=k.ch;
  } else if (k.back()) action=back;
  else if (k.enter && !rows.empty()) action=rows[selected].open;
  else if (!rows.empty()) selected=(selected+k.dy()+rows.size())%rows.size();
  if (action) action();
  dirty=true;
}
void Panel::line(int x,int y,int w,const String& text,uint16_t color) {
  view::label(M5Cardputer.Display,x,y,w,text.c_str(),color);
}
void Panel::draw() {
  if (message.length() && int32_t(millis()-messageUntil)>=0) { message=""; dirty=true; }
  if (!dirty) return;
  dirty=false;
  auto& d=M5Cardputer.Display;
  bool full=!incremental || clearNext;
  if(full)d.fillScreen(bg);
  clearNext=false;
  if(!incremental) {
    String position;
    if(mode==Menu && !rows.empty())position=String(selected+1)+"/"+String(rows.size());
    view::header(d,heading.c_str(),position.c_str());
  }
  const String& hint=message.length()?message:footer;
  if(full || lastFooter!=hint){
    view::footer(d,hint.c_str(),message.length()!=0);
    lastFooter=hint;
  }
  if (mode==Custom) {
    auto draw=paint;
    if (draw) draw();
  } else if (mode==Menu) {
    int visible=(d.height()-32)/24;
    int start=std::max(0,selected-visible+1);
    for (int i=start;i<int(rows.size()) && i<start+visible;++i) {
      view::menuRow(d,i-start,rows[i].name.c_str(),i==selected,rows[i].value.c_str());
    }
    view::scrollBar(d,start,visible,rows.size());
  } else view::input(d,buffer.c_str(),masked,reveal);
}
