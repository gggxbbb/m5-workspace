#pragma once
#include <M5Cardputer.h>
#include "SuiteView.h"
#include <functional>
#include <vector>

using Action=std::function<void()>;
struct Key {
  char ch = 0;
  bool fn = false, opt = false, enter = false, del = false, released = false;
  uint32_t held = 0;
  bool back() const { return ch=='`'; }
  int dx() const { return ch==',' ? -1 : ch=='/' ? 1 : 0; }
  int dy() const { return ch==';' ? -1 : ch=='.' ? 1 : 0; }
};
struct Choice { String name; Action open; String value; };

class Panel {
 public:
  enum Mode { Menu, Text, Custom };
  Mode mode=Custom;
  std::function<void(Key)> handle;
  Action paint, back, onLeave;
  String heading, footer, message;
  uint32_t messageUntil=0;
  uint32_t generation=1;
  bool dirty=true,incremental=false,clearNext=true,live=true;
  int selected=0;
  void menu(String title,std::vector<Choice> choices,Action parent,int index=0);
  void input(String title,String value,bool secret,std::function<void(String)> done,Action cancel);
  void custom(String title,String hint,std::function<void(Key)> handler,Action draw,Action parent);
  void notice(const String& text);
  void key(Key k);
  void draw();
  void line(int x,int y,int w,const String& text,uint16_t color=view::paper);
  static constexpr uint16_t bg=view::bg, pane=view::pane, accent=view::lime, muted=view::muted;
 private:
  std::vector<Choice> rows;
  String buffer;
  String lastFooter;
  bool masked=false, reveal=false;
  std::function<void(String)> submit;
};
