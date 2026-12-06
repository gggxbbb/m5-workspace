#include "SuiteView.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace view {
namespace {
void small(Surface& d) { d.setFont(&fonts::efontCN_12); }
void large(Surface& d) { d.setFont(&fonts::efontCN_16); }

uint16_t tileColor(Icon kind) {
  switch (kind) {
    case Icon::Server: return lgfx::color565(177, 219, 122);
    case Icon::Clock: return lgfx::color565(184, 215, 224);
    case Icon::Balance: return lgfx::color565(217, 199, 242);
    case Icon::Fan: return lgfx::color565(149, 216, 195);
    case Icon::Tools: return orange;
    default: return paper;
  }
}

void chevron(Surface& d, int x, int y, uint16_t color) {
  d.drawLine(x, y, x+3, y+3, color);
  d.drawLine(x+3, y+3, x, y+6, color);
}

void centered(Surface& d, int y, const char* text, uint16_t color) {
  label(d, std::max(3, (int(d.width())-int(d.textWidth(text)))/2), y, d.width()-6, text, color);
}
}  // namespace

Icon appIcon(const char* type) {
  if (!strcmp(type,"minecraft")) return Icon::Server;
  if (!strcmp(type,"clock")) return Icon::Clock;
  if (!strcmp(type,"balance")) return Icon::Balance;
  if (!strcmp(type,"fan")) return Icon::Fan;
  if (!strcmp(type,"tools")) return Icon::Tools;
  if (!strcmp(type,"web")) return Icon::Web;
  return Icon::Settings;
}

void icon(Surface& d, Icon kind, int x, int y, int size, uint16_t fg, uint16_t base) {
  d.fillRoundRect(x,y,size,size,std::max(3,size/6),base);
  auto unit=[size](int v){ return (v*size+12)/24; };
  auto box=[&](int a,int b,int w,int h,uint16_t c){d.fillRect(x+unit(a),y+unit(b),unit(w),unit(h),c);};
  auto disc=[&](int a,int b,int radius,uint16_t c){d.fillCircle(x+unit(a),y+unit(b),unit(radius),c);};
  auto tri=[&](int ax,int ay,int bx,int by,int cx,int cy,uint16_t c){
    d.fillTriangle(x+unit(ax),y+unit(ay),x+unit(bx),y+unit(by),x+unit(cx),y+unit(cy),c);
  };
  switch (kind) {
    case Icon::Server:
      tri(3,8,12,3,21,8,fg); tri(3,8,21,8,12,12,fg);
      tri(3,10,11,14,11,21,fg); tri(3,10,3,17,11,21,fg);
      tri(13,14,21,10,21,17,fg); tri(13,14,21,17,13,21,fg); break;
    case Icon::Clock:
      disc(12,12,8,fg); disc(12,12,6,base); box(11,6,2,7,fg); box(12,12,5,2,fg); break;
    case Icon::Balance:
      box(4,6,16,12,fg); box(6,8,12,3,base); box(14,13,4,2,base); break;
    case Icon::Fan:
      disc(10,6,3,fg);tri(8,8,13,5,13,11,fg);
      disc(18,10,3,fg);tri(16,8,19,13,13,13,fg);
      disc(14,18,3,fg);tri(16,16,11,19,11,13,fg);
      disc(6,14,3,fg);tri(8,16,5,11,11,11,fg);
      disc(12,12,2,fg);break;
    case Icon::Tools:
      box(4,9,16,10,fg); box(8,5,8,5,fg); box(10,7,4,2,base);
      box(4,13,16,1,base); box(10,12,4,3,base); break;
    case Icon::Settings:
      for(int i=0;i<3;++i){int b=6+i*5;box(4,b,16,2,fg);box(i==1?14:7,b-2,3,6,fg);} break;
    case Icon::Web:
      box(3,5,18,14,fg);box(5,10,14,7,base);box(6,7,2,1,base);box(10,7,2,1,base);break;
    case Icon::Input:
      box(4,7,16,11,fg);for(int i=0;i<3;++i)box(6+i*4,9,2,2,base);
      box(8,14,8,2,base);break;
  }
}

void appTile(Surface& d,Icon kind,int x,int y,int size) {
  icon(d,kind,x,y,size,ink,tileColor(kind));
}

void label(Surface& d,int x,int y,int width,const char* text,uint16_t color) {
  if(width<=0 || !text || !*text)return;
  d.setTextColor(color);
  if(d.textWidth(text)<=width){d.drawString(text,x,y);return;}
  std::string prefix(text);
  while(!prefix.empty()){
    size_t n=prefix.size()-1;
    while(n && (static_cast<unsigned char>(prefix[n])&0xc0)==0x80)--n;
    prefix.resize(n);
    auto shortened=prefix+"…";
    if(d.textWidth(shortened.c_str())<=width){d.drawString(shortened.c_str(),x,y);return;}
  }
}

void header(Surface& d,const char* title,const char* end,int network) {
  small(d);
  d.fillRect(0,0,d.width(),15,lime);
  d.fillRect(4,3,4,9,ink); d.fillRect(10,3,4,3,ink); d.fillRect(10,8,4,4,ink);
  int right=d.width()-4;
  if(*end){int w=d.textWidth(end);right-=w;label(d,right,1,w,end,ink);right-=6;}
  if(network>=0){
    right-=12;
    for(int i=0;i<3;++i)d.drawRect(right+i*4,9-i*3,3,3+i*3,ink);
    if(network){for(int i=0;i<3;++i)d.fillRect(right+i*4,9-i*3,3,3+i*3,ink);}
    else d.drawLine(right,3,right+10,12,ink);
    right-=6;
  }
  label(d,20,1,right-20,title,ink);
}

void footer(Surface& d,const char* hint,bool notice) {
  small(d);
  int y=d.height()-16;
  d.fillRect(0,y,d.width(),16,notice?orange:ink);
  if(notice){label(d,4,y+2,d.width()-8,hint,ink);return;}
  int x=3;
  // Two spaces delimit shortcuts. Each pair starts with the physical key name.
  std::string shortcuts(hint);
  size_t start=0;
  while(start<shortcuts.size() && x<d.width()-4){
    size_t end=shortcuts.find("  ",start);
    auto part=shortcuts.substr(start,end==std::string::npos?end:end-start);
    auto gap=part.find(' ');
    if(gap!=std::string::npos && gap>0){
      auto key=part.substr(0,gap);
      int w=d.textWidth(key.c_str())+6;
      if(x+w>=d.width())break;
      d.fillRoundRect(x,y+1,w,14,3,pane);
      label(d,x+3,y+2,w-6,key.c_str(),paper);x+=w+3;
      part.erase(0,gap+1);
    }
    label(d,x,y+2,d.width()-x-2,part.c_str(),muted);
    x+=d.textWidth(part.c_str())+7;
    if(end==std::string::npos)break;
    start=shortcuts.find_first_not_of(' ',end);
    if(start==std::string::npos)break;
  }
}

void menuRow(Surface& d,int slot,const char* title,bool active,const char* value) {
  int y=18+slot*24,w=d.width()-9;
  if(active)d.fillRoundRect(2,y,w,23,4,paper);
  if(active){d.fillRoundRect(6,y+5,4,13,2,ink);chevron(d,w-10,y+8,ink);}
  small(d);int valueWidth=std::min(int(d.textWidth(value)),w/3);
  label(d,w-16-valueWidth,y+5,valueWidth,value,active?pane:muted);
  large(d);label(d,15,y+3,w-31-valueWidth-(valueWidth?5:0),title,active?ink:paper);small(d);
}

void scrollBar(Surface& d,int first,int visible,int count) {
  if(count<=visible)return;
  int height=visible*24-2, thumb=std::max(5,height*visible/count);
  int x=d.width()-4;
  d.fillRect(x,19,2,height,edge);
  d.fillRect(x,19+(height-thumb)*first/(count-visible),2,thumb,lime);
}

void input(Surface& d,const char* value,bool secret,bool reveal) {
  int y=(d.height()-66)/2;
  icon(d,Icon::Input,6,y,19,ink,lime);
  small(d);label(d,30,y+3,d.width()-36,secret?(reveal?"密码可见":"密码已隐藏"):"键盘输入",paper);
  std::string shown;
  if(secret && !reveal){
    for(auto p=value;*p;++p)if((static_cast<unsigned char>(*p)&0xc0)!=0x80)shown+="*";
  }else shown=value;
  large(d);
  const char* tail=shown.c_str();
  while(*tail && d.textWidth(tail)>d.width()-27){
    ++tail;while((static_cast<unsigned char>(*tail)&0xc0)==0x80)++tail;
  }
  d.fillRoundRect(5,y+25,d.width()-10,33,5,pane);
  d.drawRoundRect(5,y+25,d.width()-10,33,5,lime);
  label(d,12,y+32,d.width()-27,tail,paper);
  d.fillRect(14+d.textWidth(tail),y+33,2,16,lime);small(d);
}

const char* appId(int index) { return index==appCount-1?"web":suite::cardTypes[index].id; }

void launcher(Surface& d,int selected) {
  const int count=appCount;
  int cx=d.width()/2;
  for(int step=-1;step<=1;++step){
    int i=(selected+count+step)%count;
    int side=step?36:54;
    int x=cx+step*66-side/2, y=51-side/2;
    if(!step)d.drawRoundRect(x-3,y-3,side+6,side+6,9,lime);
    auto glyph=appIcon(appId(i));
    icon(d,glyph,x,y,side,ink,step?muted:tileColor(glyph));
  }
  large(d); centered(d,85,selected==count-1?"网页管理":suite::cardTypes[selected].label,paper);small(d);
  int x=cx-(count*6+4)/2;
  for(int i=0;i<count;++i){
    int w=i==selected?9:3;d.fillRoundRect(x,108,w,3,1,i==selected?lime:edge);x+=w+3;
  }
}

void plot(Surface& d,int x,int y,int w,int h,const std::vector<double>& points,uint16_t color) {
  if(points.size()<2 || w<12 || h<6)return;
  double low=HUGE_VAL,high=-HUGE_VAL;
  for(double n:points)if(n>=0){low=std::min(low,n);high=std::max(high,n);}
  if(low==HUGE_VAL)return;
  int px=0,py=0;bool connected=false;
  for(size_t i=0;i<points.size();++i){
    if(points[i]<0){connected=false;continue;}
    int nx=x+i*(w-1)/(points.size()-1),ny=y+h-1-int((points[i]-low)*(h-1)/(high>low?high-low:1));
    if(connected)d.drawLine(px,py,nx,ny,color);
    px=nx;py=ny;connected=true;
  }
}

void reading(Surface& d,Icon kind,int x,int y,int w,const char* title,const char* value,bool warn) {
  const auto tint=warn?orange:tileColor(kind);
  d.fillRoundRect(x,y,w,48,5,pane);
  icon(d,kind,x+5,y+4,16,ink,tint);
  small(d);label(d,x+25,y+5,w-30,title,muted);
  if(value[0]>='0' && value[0]<='9' && d.textWidth(value,&fonts::Font4)<=w-12)d.setFont(&fonts::Font4);
  else large(d);
  label(d,x+6,y+20,w-12,value,warn?orange:paper);small(d);
}

void card(Surface& d,suite::Rect r,const Card& c,bool active,const std::vector<double>& trend) {
  const uint16_t face=active?paper:pane, primary=active?ink:paper, secondary=active?pane:muted;
  const bool tall=r.h>65, wide=r.w>150, entry=c.kind==Icon::Tools || c.kind==Icon::Settings;
  const int left=r.x+7,right=r.x+r.w-7,top=r.y+5;
  d.fillRoundRect(r.x,r.y,r.w,r.h,6,face);
  if(active)d.drawRoundRect(r.x,r.y,r.w,r.h,6,lime);
  if(tall && wide && c.kind==Icon::Clock){
    appTile(d,c.kind,left,top,21);
    small(d);label(d,left+27,top+4,r.w/2-30,c.title,secondary);
    int dateWidth=d.textWidth(c.detail);label(d,right-dateWidth,top+4,dateWidth,c.detail,secondary);
    int valueY=top+29;
    if(c.value[0]>='0' && c.value[0]<='9'){d.setFont(&fonts::Font4);d.setTextSize(2);}
    else large(d);
    label(d,left,valueY,right-left,c.value,primary);
    d.setTextSize(1);small(d);
    label(d,left,r.y+r.h-16,right-left,c.updated,secondary);
    return;
  }
  int side=tall?30:entry?29:17;
  appTile(d,c.kind,left,entry?r.y+(r.h-side)/2:top,side);
  if(entry){
    large(d);label(d,left+side+7,r.y+(r.h-16)/2-1,right-left-side-14,c.title,primary);
    chevron(d,right-3,r.y+r.h/2-3,primary);small(d);return;
  }
  small(d);
  if(*c.flag){
    int w=d.textWidth(c.flag)+6;
    d.fillRoundRect(right-w,top,w,14,3,active?ink:orange);
    label(d,right-w+3,top+1,w-6,c.flag,active?paper:ink);
  }
  int titleX=tall?left:left+side+5;
  int titleEnd=right-(!tall && *c.flag?d.textWidth(c.flag)+9:0);
  label(d,titleX,tall?top+34:top+2,titleEnd-titleX,c.title,secondary);
  bool numeric=c.value[0]>='0' && c.value[0]<='9';
  bool stale=*c.updated && !strcmp(c.flag,"旧");
  int valueWidth=wide?(r.w/2-10):right-left;
  if(numeric && (tall || wide || !stale) && d.textWidth(c.value,&fonts::Font4)<=valueWidth)d.setFont(&fonts::Font4);
  else large(d);
  label(d,left,tall?top+49:top+(stale && !wide?13:16),valueWidth,c.value,primary);small(d);
  if(wide){
    int col=r.x+r.w/2+4;
    label(d,col,top+17,right-col,c.detail,primary);
    if(tall){
      label(d,col,top+35,right-col,c.updated,secondary);
      plot(d,col,top+56,right-col,30,trend,active?ink:lime);
    }else if(stale)label(d,col,top+30,right-col,c.updated,secondary);
  }else if(tall){
    int detailX=left+side+5;
    label(d,detailX,top+(*c.flag?17:8),right-detailX,c.detail,secondary);
    label(d,left,r.y+r.h-17,right-left,c.updated,secondary);
  }else if(stale)label(d,left,r.y+r.h-15,right-left,c.updated,secondary);
}
}  // namespace view
