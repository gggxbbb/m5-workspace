#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <SuiteConfig.h>

class DeviceState {
 public:
  JsonDocument config;
  String ssid, password, apiKey;
  String networkMessage;
  bool attempting = false;
  bool lastTrialSucceeded = false;
  String apName, apPassword;

  void begin();
  void tick();
  String save(const JsonDocument& draft, unsigned expected);
  String setKey(const String& key, unsigned expected);
  String forgetWifi(unsigned expected);
  String connectTo(const String& network, const String& pass);
  String startHotspot();
  void stopHotspot();
  unsigned revision() const { return config["revision"].as<unsigned>(); }
  bool hasHotspot() const { return !apName.isEmpty(); }
  bool online() const { return !attempting && WiFi.status() == WL_CONNECTED; }

 private:
  Preferences prefs;
  String candidate, candidatePass;
  uint32_t trialStart = 0;
  String persist(const JsonDocument& draft, const String& network, const String& pass,
                 const String& key, unsigned expected);
};

String randomId();
