#pragma once
#include <MinecraftMotd.h>
#include <WiFi.h>
#include <algorithm>

class WifiTransport final : public minecraft::Transport {
 public:
  uint32_t nowMs() const override { return millis(); }
  bool resolve(const char* host, std::string& address) override {
    if (WiFi.hostByName(host, ip) != 1) return false;
    address = ip.toString().c_str();
    return true;
  }
  bool connect(uint16_t port, uint32_t timeoutMs) override {
    client.setConnectionTimeout(timeoutMs);
    if (!client.connect(ip, port, timeoutMs)) return false;
    client.setNoDelay(true);
    return true;
  }
  bool write(const uint8_t* data, size_t size, uint32_t timeoutMs) override {
    const uint32_t start = millis();
    client.setConnectionTimeout(timeoutMs);
    while (size) {
      if (millis() - start >= timeoutMs || !client.connected()) return false;
      const size_t sent = client.write(data, size);
      if (sent == 0) return false;
      data += sent;
      size -= sent;
    }
    return true;
  }
  bool read(uint8_t* data, size_t size, uint32_t timeoutMs) override {
    const uint32_t start = millis();
    while (size) {
      if (millis() - start >= timeoutMs) return false;
      const int available = client.available();
      if (available > 0) {
        const int count = client.read(data, std::min(size, size_t(available)));
        if (count <= 0) return false;
        data += count;
        size -= count;
      } else {
        if (!client.connected()) return false;
        vTaskDelay(pdMS_TO_TICKS(1));
      }
    }
    return true;
  }
  void close() override { client.stop(); }

 private:
  IPAddress ip;
  WiFiClient client;
};
