#include "Panel.h"

void Panel::custom(String title,String hint,std::function<void(Key)> handler,Action draw,Action parent) {
  if(onLeave){auto leave=std::move(onLeave);onLeave={};leave();}
  incremental=false;clearNext=true;
  ++generation;
  heading=title; footer=hint; handle=std::move(handler); paint=std::move(draw); back=std::move(parent);
  rows.clear(); buffer=""; submit={}; mode=Custom; dirty=true;
}
void Panel::menu(String title,std::vector<Choice> choices,Action parent,int index) {
  custom(title,"方向键选择  Enter 打开  Esc 返回",{},{},std::move(parent));
  mode=Menu;
  rows=std::move(choices);
  selected=std::max(0,std::min(index,int(rows.size())-1));
}
void Panel::input(String title,String value,bool secret,std::function<void(String)> done,Action cancel) {
  custom(title,secret ? "Enter 确认  Fn+V 显隐  Fn+Del 取消" : "Enter 确认  Fn+Del 取消",{},{},std::move(cancel));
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
  auto& d=M5Cardputer.Display;
  if (w<=0) return;
  d.setTextColor(color);
  d.setClipRect(x,y,w,d.fontHeight());
  if(d.textWidth(text)<=w)d.drawString(text,x,y);
  else {
    unsigned n=text.length();
    while(n>0){
      --n;
      while(n && (uint8_t(text[n])&0xc0)==0x80)--n;
      String prefix=text.substring(0,n);
      if(d.textWidth(prefix+"…")<=w){d.drawString(prefix+"…",x,y);break;}
    }
  }
  d.clearClipRect();
}
void Panel::bar(const String& title,const String& hint) {
  auto& d=M5Cardputer.Display;
  d.setFont(&fonts::efontCN_12);
  d.fillRect(0,0,d.width(),15,bg);
  line(3,1,d.width()-6,title,accent);
  d.fillRect(0,d.height()-16,d.width(),16,bg);
  line(3,d.height()-15,d.width()-6,message.length()?message:hint,muted);
}
void Panel::draw() {
  if (message.length() && int32_t(millis()-messageUntil)>=0) { message=""; dirty=true; }
  if (!dirty) return;
  dirty=false;
  auto& d=M5Cardputer.Display;
  if(!incremental || clearNext)d.fillScreen(bg);
  clearNext=false;
  bar(heading,footer);
  if (mode==Custom) {
    auto draw=paint;
    if (draw) draw();
  } else if (mode==Menu) {
    int visible=(d.height()-32)/20;
    int start=std::max(0,selected-visible+1);
    for (int i=start;i<int(rows.size()) && i<start+visible;++i) {
      int y=17+(i-start)*20;
      if (i==selected) d.fillRoundRect(2,y,d.width()-4,19,3,focus);
      line(6,y+2,d.width()-12,rows[i].name);
    }
  } else {
    String shown=buffer;
    if (masked && !reveal) { shown=""; for (size_t i=0;i<buffer.length();++i) shown+='*'; }
    while (shown.length() && d.textWidth(shown)>d.width()-14) {
      unsigned n=1;
      while(n<shown.length() && (uint8_t(shown[n])&0xc0)==0x80) ++n;
      shown.remove(0,n);
    }
    d.drawRoundRect(2,43,d.width()-4,25,3,accent);
    line(6,49,d.width()-12,shown+"_");
  }
}
