#include "SuiteView.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
constexpr int width=240,height=135;
enum class Screen { Desktop, Apps, Settings, Password };
constexpr const char* settings[]={"网络","桌面编辑","桌面与按键","显示与声音","Minecraft","DeepSeek","风扇","工具"};
struct Preview {
  lgfx::LGFX_Sprite lcd;
  JsonDocument config;
  Screen screen=Screen::Desktop;
  int page=0, focus=0, app=0, row=0;
  std::string password;
  bool reveal=false;

  Preview(){
    lcd.setPsram(false);lcd.setColorDepth(16);
    if(!lcd.createSprite(width,height))throw std::runtime_error("Cannot create display");
    lcd.setTextWrap(false);
    suite::factoryDesktop(config.to<JsonObject>());
  }
  JsonArrayConst cards() const { return config["pages"][page]["cards"]; }
  void draw(){
    lcd.fillScreen(view::bg);
    if(screen==Screen::Apps){
      view::header(lcd,"应用");view::launcher(lcd,app);
      view::footer(lcd,view::launcherKeys);return;
    }
    if(screen==Screen::Settings){
      std::string pos=std::to_string(row+1)+"/"+std::to_string(std::size(settings));
      view::header(lcd,"设置",pos.c_str());
      int start=std::max(0,row-3);
      for(int i=start;i<std::min(start+4,int(std::size(settings)));++i)view::menuRow(lcd,i-start,settings[i],i==row);
      view::scrollBar(lcd,start,4,std::size(settings));view::footer(lcd,view::menuKeys);return;
    }
    if(screen==Screen::Password){
      view::header(lcd,"Wi-Fi 密码");view::input(lcd,password.c_str(),true,reveal);
      view::footer(lcd,view::passwordKeys);return;
    }
    auto p=config["pages"][page].as<JsonObjectConst>();
    std::string pos=std::to_string(page+1)+"/"+std::to_string(config["pages"].size());
    view::header(lcd,p["name"],pos.c_str(),0);
    time_t now=std::time(nullptr)+8*3600;
    std::tm beijing{};gmtime_s(&beijing,&now);
    char clock[8], date[12];
    std::strftime(clock,sizeof(clock),"%H:%M",&beijing);std::strftime(date,sizeof(date),"%m-%d",&beijing);
    size_t i=0;
    for(JsonObjectConst c:cards()){
      auto type=suite::findType(c["type"]);
      view::Card item{view::appIcon(type->id),type->label,""};
      switch(item.kind){
        case view::Icon::Server: item.value="选择服务器";break;
        case view::Icon::Balance: item.value="设置密钥";break;
        case view::Icon::Clock: item.value=clock;item.detail=date;break;
        case view::Icon::Fan: item.value="未连接";item.updated="尚未更新";break;
        default: break;
      }
      view::card(lcd,suite::cardRect(c),item,int(i++)==focus);
    }
    view::footer(lcd,view::desktopKeys);
  }
  void step(int dx,int dy){
    if(screen==Screen::Desktop)focus=suite::nextFocus(cards(),focus,dx,dy);
    if(screen==Screen::Apps)app=(app+view::appCount+dx+dy)%view::appCount;
    if(screen==Screen::Settings)row=(row+int(std::size(settings))+dy)%std::size(settings);
  }
  void turnPage(int delta){
    int n=config["pages"].size();page=(page+n+delta)%n;focus=0;screen=Screen::Desktop;
  }
  void saveFrame(const std::filesystem::path& path,int w=width,int h=height){
    size_t length=0;
    void* bytes=lcd.createPng(&length,0,0,w,h);
    if(!bytes)throw std::runtime_error("Cannot encode display");
    std::ofstream out(path,std::ios::binary);
    out.write(static_cast<const char*>(bytes),length);free(bytes);
    if(!out)throw std::runtime_error("Cannot write PNG");
  }
  void save(const std::filesystem::path& path){draw();saveFrame(path);}
};

void exportScreens(Preview& p,const std::filesystem::path& dest){
  std::filesystem::create_directories(dest);
  p.save(dest/"home.png");p.step(1,0);p.save(dest/"clock-focus.png");
  p.turnPage(1);p.save(dest/"devices.png");
  p.screen=Screen::Apps;p.save(dest/"apps.png");
  p.screen=Screen::Settings;p.save(dest/"settings.png");
  p.screen=Screen::Password;p.save(dest/"password.png");
  // Exercise the two remaining supported layouts through the same configuration used by the device.
  p.screen=Screen::Desktop;
  auto page=p.config["pages"][p.page].as<JsonObject>();
  page["cards"].to<JsonArray>();
  auto clockCard=suite::addCard(page,"wide-clock","clock",0,0,2,1);
  auto check=[&]{auto error=suite::validateDesktop(p.config.as<JsonObjectConst>());if(!error.empty())throw std::runtime_error(error);};
  check();p.save(dest/"wide.png");clockCard["h"]=2;check();p.save(dest/"full.png");
  p.lcd.fillScreen(view::pane);
  int x=0;
  for(auto type:suite::cardTypes){view::appTile(p.lcd,view::appIcon(type.id),x,0,24);x+=24;}
  p.saveFrame(dest/"web-icons.png",x,24);
}

LRESULT CALLBACK windowProc(HWND window,UINT message,WPARAM key,LPARAM data) {
  if(message==WM_NCCREATE){
    auto create=reinterpret_cast<CREATESTRUCTW*>(data);
    SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
  }
  auto p=reinterpret_cast<Preview*>(GetWindowLongPtrW(window,GWLP_USERDATA));
  if(!p)return DefWindowProcW(window,message,key,data);
  switch(message){
    case WM_PAINT:{
      p->draw();
      std::array<uint32_t,width*height> pixels;
      for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        auto rgb=p->lcd.readPixelRGB(x,y);pixels[y*width+x]=(rgb.r<<16)|(rgb.g<<8)|rgb.b;
      }
      BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
      info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
      PAINTSTRUCT paint;auto dc=BeginPaint(window,&paint);RECT r;GetClientRect(window,&r);
      StretchDIBits(dc,0,0,r.right,r.bottom,0,0,width,height,pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
      EndPaint(window,&paint);return 0;
    }
    case WM_TIMER: if(p->screen==Screen::Desktop)InvalidateRect(window,nullptr,FALSE);return 0;
    case WM_KEYDOWN:
      if(key>=VK_F1 && key<=VK_F4)p->screen=static_cast<Screen>(key-VK_F1);
      else if(key==VK_ESCAPE)p->screen=Screen::Desktop;
      else if(key==VK_NEXT || key==VK_PRIOR)p->turnPage(key==VK_NEXT?1:-1);
      else if(key==VK_LEFT || key==VK_RIGHT || key==VK_UP || key==VK_DOWN)
        p->step((key==VK_RIGHT)-(key==VK_LEFT),(key==VK_DOWN)-(key==VK_UP));
      else if(key==VK_SPACE && p->screen==Screen::Desktop)p->screen=Screen::Apps;
      else if(key==VK_F5)p->reveal=!p->reveal;
      InvalidateRect(window,nullptr,FALSE);return 0;
    case WM_CHAR:
      if(p->screen==Screen::Password){
        if(key==VK_BACK && !p->password.empty())p->password.pop_back();
        else if(key>=32 && key<=126 && p->password.size()<256)p->password+=char(key);
        InvalidateRect(window,nullptr,FALSE);
      }
      return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
  }
  return DefWindowProcW(window,message,key,data);
}
}  // namespace

int main(int argc,char** argv){
  Preview p;
  if(argc==3 && std::string(argv[1])=="--export"){exportScreens(p,argv[2]);return 0;}
  if(argc!=1){std::cerr<<"ui-sim [--export DIRECTORY]\n";return 2;}
  WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=windowProc;
  wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.lpszClassName=L"CardputerSuitePreview";
  if(!RegisterClassW(&wc))return 1;
  DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;RECT rect{0,0,width*3,height*3};
  AdjustWindowRect(&rect,style,FALSE);
  HWND hwnd=CreateWindowW(wc.lpszClassName,L"Cardputer-Adv · F1 桌面 / F2 应用 / F3 设置 / F4 密码",style,
    CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,wc.hInstance,&p);
  if(!hwnd)return 1;
  SetTimer(hwnd,1,1000,nullptr);ShowWindow(hwnd,SW_SHOW);
  MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
  return int(msg.wParam);
}
