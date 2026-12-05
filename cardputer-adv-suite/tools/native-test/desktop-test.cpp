#include <SuiteDesktop.h>
#include <cstdlib>
#include <iostream>

void require(bool result, const char* message) {
  if (!result) {
    std::cerr << message << '\n';
    std::exit(1);
  }
}

int main() {
  JsonDocument config;
  suite::factoryDesktop(config.to<JsonObject>());
  require(suite::validateDesktop(config.as<JsonObjectConst>()).empty(), "factory desktop is invalid");
  JsonArrayConst pages = config["pages"];
  require(pages.size() == 2, "expected both factory pages");
  JsonObjectConst server = pages[0]["cards"][0];
  auto left = suite::cardRect(server);
  require(left.x == 2 && left.y == 17 && left.w == 116 && left.h == 100, "Minecraft occupies the left half");
  auto balance = suite::cardRect(pages[0]["cards"][2]);
  require(balance.x == 122 && balance.y == 69 && balance.w == 116 && balance.h == 48, "balance occupies bottom right");
  auto error=suite::placeCard(config,"server","main",1,0,1,2,true);
  require(!error.empty() && config["pages"][0]["cards"][0]["x"]==0,"a wide collision preserves the draft");
  error=suite::placeCard(config,"time","main",1,1,1,1,true);
  require(error.empty() && config["pages"][0]["cards"][1]["y"]==1 &&
          config["pages"][0]["cards"][2]["y"]==0,"equal cards exchange positions");
}
