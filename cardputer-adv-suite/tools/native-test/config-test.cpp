#include <SuiteConfig.h>
#include <iostream>

int main() {
  JsonDocument config;
  suite::factoryConfig(config);
  auto error = suite::validateConfig(config.as<JsonObjectConst>());
  if (!error.empty()) { std::cerr << error; return 1; }
  auto server = suite::addServer(config.as<JsonObject>(), "home", "mc.example.local");
  std::string encoded;
  serializeJson(config, encoded);
  JsonDocument saved;
  if (deserializeJson(saved, encoded) || !suite::validateConfig(saved.as<JsonObjectConst>()).empty() ||
      saved["defaultServer"] != "home" || server["port"] != 25565) return 2;
  saved["settings"]["peakRanges"] = "08:00-09:00,10:00-11:00,12:00-13:00,14:00-15:00,16:00-17:00";
  if (suite::validateConfig(saved.as<JsonObjectConst>()).empty()) {
    std::cerr << "Five peak ranges cannot be represented by the schedule"; return 3;
  }
  saved["settings"]["peakRanges"] = "09:00-12:00,14:00-18:00";
  if (!suite::validateConfig(saved.as<JsonObjectConst>()).empty()) return 4;
}
