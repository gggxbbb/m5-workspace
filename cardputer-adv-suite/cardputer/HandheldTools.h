#pragma once
#include <Arduino.h>

namespace handheld {
void beginUsb();
void powerRequest();
void armPower();
void cancelPower();
bool powerArmed();
bool usbConnected();
struct RadioStats { uint32_t attempts=0, delivered=0, received=0, lastAt=0; uint8_t peer[6]{}; };
String startRadio();
void stopRadio();
bool radioActive();
RadioStats radioStats();
void tick(unsigned interval,bool powerEnabled);
}
