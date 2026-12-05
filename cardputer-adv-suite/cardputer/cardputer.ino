#include "App.h"

void setup() {
  Serial.begin(115200);
  auto cfg=M5.config();
  M5Cardputer.begin(cfg,true);
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setTextWrap(false);
  app.begin();
}

void loop() {
  M5Cardputer.update();
  app.tick();
  delay(1);
}
