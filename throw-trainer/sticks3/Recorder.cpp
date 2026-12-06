#include "Recorder.h"
#include <M5Unified.h>
#include <utility/imu/BMI270_Class.hpp>
#include <NimBLEDevice.h>
#include <algorithm>
#include <cmath>
#include <mutex>

namespace recorder {
namespace {

constexpr char serviceUuid[] = "193e0001-ed34-476a-b2b8-a6c877df1749";
constexpr char infoUuid[]    = "193e0002-ed34-476a-b2b8-a6c877df1749";
constexpr char pageUuid[]    = "193e0003-ed34-476a-b2b8-a6c877df1749";
constexpr size_t preCapacity = 256;
constexpr size_t capacity = 65536;
constexpr size_t pageSize = 28;
constexpr size_t slots = 3;

struct __attribute__((packed)) Info {
  uint8_t version = 1, active = 0, truncated = 0, reserved = 0;
  uint32_t id = 0, count = 0;
  int32_t readyUs = -1, releaseUs = -1, limitUs = -1;
  float distance = NAN, best = NAN;
};
static_assert(sizeof(Info) == 32);

std::mutex dataMutex;
QueueHandle_t queue;
Frame history[preCapacity]{};
size_t head, used;
Frame *writing, *published[slots];
Info current, saved[slots];
size_t oldestSlot;
uint32_t pressTime, endTime, nextId, scoringPress;
bool active, ended;
uint32_t fifoFrames, fifoPeak, fifoBreaks;

using Bmi = m5::BMI270_Class;
struct SensorFrame { int16_t gyro[3], accel[3]; };
static_assert(sizeof(SensorFrame) == 12);
constexpr size_t batchCapacity = 8;
constexpr uint32_t periodUs = 5000;

bool configureFifo() {
  auto* sensor = M5.Imu.getImuInstancePtr(0);
  // 同频、无帧头，保留经过传感器滤波的陀螺仪和加速度计读数。
  const uint8_t settings[][2] = {{Bmi::PWR_CONF_ADDR, 0}, {Bmi::FIFO_CONFIG_0_ADDR, 0},
                                 {Bmi::FIFO_DOWNS_ADDR, 0x88}, {Bmi::FIFO_CONFIG_1_ADDR, 0xC0}};
  for (const auto& setting : settings) {
    if (!sensor->writeRegister8(setting[0], setting[1])) return false;
    delay(1);
    uint8_t value;
    if (!sensor->readRegister(setting[0], &value, 1) || value != setting[1]) return false;
  }
  return sensor->writeRegister8(Bmi::CMD_REG_ADDR, Bmi::FIFO_FLUSH_CMD);
}

void append(Frame f) {
  if (current.count == capacity) {
    current.truncated = 1;
    return;
  }
  f.us -= pressTime;
  writing[current.count++] = f;
}

void publish() {
  std::swap(writing, published[oldestSlot]);
  saved[oldestSlot] = current;
  oldestSlot = (oldestSlot + 1) % slots;
  active = false;
}

void start(uint32_t edge) {
  if (active) publish();
  pressTime = edge;
  current = {};
  if (++nextId == 0) ++nextId;
  current.id = nextId;
  for (size_t i = 0; i < used; ++i)
    append(history[(head + preCapacity - used + i) % preCapacity]);
  active = true;
  ended = false;
}

void acquire(void*) {
  auto* sensor = M5.Imu.getImuInstancePtr(0);
  bool lastDown = false, stableDown = false;
  bool clockValid = false, lost = false;
  uint32_t lastFrame = 0;
  uint32_t edge = micros();
  for (;;) {
    const bool down = digitalRead(buttonPin) == LOW;
    const uint32_t keyTime = micros();
    if (down != lastDown) { edge = keyTime; lastDown = down; }
    uint8_t length[2];
    SensorFrame samples[batchCapacity];
    size_t count = 0;
    uint32_t firstUs = 0;
    if (sensor->readRegister(Bmi::FIFO_LENGTH_0_ADDR, length, sizeof(length))) {
      const uint32_t observed = micros();
      const unsigned bytes = length[0] | ((length[1] & 0x3f) << 8);
      const unsigned available = bytes / sizeof(SensorFrame);
      if (bytes >= 2048 - sizeof(SensorFrame)) {
        if (sensor->writeRegister8(Bmi::CMD_REG_ADDR, Bmi::FIFO_FLUSH_CMD)) clockValid = false;
        lost = true;
      } else if (available) {
        count = std::min<size_t>(available, batchCapacity);
        if (sensor->readRegister(Bmi::FIFO_DATA_ADDR, reinterpret_cast<uint8_t*>(samples),
                                 count * sizeof(SensorFrame))) {
          firstUs = observed - (available - 1) * periodUs;
          if (clockValid) {
            const uint32_t predicted = lastFrame + periodUs;
            const int32_t error = static_cast<int32_t>(firstUs - predicted);
            if (std::abs(error) < 15000) {
              // 采样时刻由传感器决定。小幅跟踪两颗芯片的时钟偏差。
              firstUs = predicted + std::clamp<int32_t>(error / 8, -125, 125);
            } else {
              lost = true;
            }
          }
          clockValid = true;
        } else {
          count = 0;
          clockValid = false;
          lost = true;
          sensor->writeRegister8(Bmi::CMD_REG_ADDR, Bmi::FIFO_FLUSH_CMD);
        }
      }
    }
    Frame batch[batchCapacity];
    for (size_t i = 0; i < count; ++i) {
      auto& f = batch[i];
      f.us = firstUs + i * periodUs;
      f.fresh = 3 | (i == 0 && lost ? discontinuity : 0);
      memcpy(f.raw, samples[i].accel, sizeof(samples[i].accel));
      memcpy(f.raw + 3, samples[i].gyro, sizeof(samples[i].gyro));
      lastFrame = f.us;
    }
    {
      std::lock_guard<std::mutex> lock(dataMutex);
      if (down != stableDown && keyTime - edge >= 4000) {
        stableDown = down;
        if (down) start(edge);
        else if (active) current.releaseUs = static_cast<int32_t>(edge - pressTime);
      }
      if (count) {
        fifoFrames += count;
        fifoPeak = std::max<uint32_t>(fifoPeak, count);
        if (lost) ++fifoBreaks;
        lost = false;
      }
      for (size_t i = 0; i < count; ++i) {
        const auto& f = batch[i];
        if (active) append(f);
        history[head] = f;
        head = (head + 1) % preCapacity;
        used = std::min(used + 1, preCapacity);
      }
      if (active && current.releaseUs >= 0) {
        const uint32_t sinceRelease = keyTime - pressTime - current.releaseUs;
        if (sinceRelease >= 300000 && ((ended && static_cast<int32_t>(keyTime - endTime) >= 300000) || sinceRelease >= 3500000))
          publish();
      }
    }
    for (size_t i = 0; i < count; ++i) {
      if (xQueueSend(queue, &batch[i], 0) != pdTRUE) {
        Frame oldest;
        xQueueReceive(queue, &oldest, 0);
        xQueueSend(queue, &batch[i], 0);
      }
    }
    delay(1);
  }
}

class InfoCallbacks : public NimBLECharacteristicCallbacks {
  void onRead(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    Info info[slots];
    {
      std::lock_guard<std::mutex> lock(dataMutex);
      for (size_t i = 0; i < slots; ++i) {
        info[i] = saved[(oldestSlot + i) % slots];
        info[i].active = active;
      }
    }
    c->setValue(reinterpret_cast<const uint8_t*>(&info), sizeof(info));
  }
} infoCallbacks;

struct __attribute__((packed)) Page {
  uint32_t id, offset;
  Frame frames[pageSize];
};

class PageCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    auto request = c->getValue();
    Page reply{};
    size_t count = 0;
    if (request.size() == 8) {
      memcpy(&reply, request.data(), 8);
      std::lock_guard<std::mutex> lock(dataMutex);
      if (reply.id == 0 && reply.offset == 0) {
        count = std::min(used, pageSize);
        for (size_t i = 0; i < count; ++i)
          reply.frames[i] = history[(head + preCapacity - count + i) % preCapacity];
      } else {
        for (size_t i = 0; i < slots; ++i) {
          if (reply.id != saved[i].id || reply.offset >= saved[i].count) continue;
          count = std::min<size_t>(pageSize, saved[i].count - reply.offset);
          memcpy(reply.frames, published[i] + reply.offset, count * sizeof(Frame));
          break;
        }
      }
    }
    c->setValue(reinterpret_cast<const uint8_t*>(&reply), 8 + count * sizeof(Frame));
  }
} pageCallbacks;
}  // namespace

bool begin() {
  writing = static_cast<Frame*>(ps_malloc(capacity * sizeof(Frame)));
  for (auto& slot : published) {
    slot = static_cast<Frame*>(ps_malloc(capacity * sizeof(Frame)));
    if (!slot) return false;
  }
  queue = xQueueCreate(96, sizeof(Frame));
  if (!writing || !queue || !NimBLEDevice::init("StickS3 Throw")) return false;
  nextId = esp_random();
  auto* server = NimBLEDevice::createServer();
  server->advertiseOnDisconnect(true);
  auto* service = server->createService(serviceUuid);
  service->createCharacteristic(infoUuid, NIMBLE_PROPERTY::READ)->setCallbacks(&infoCallbacks);
  service->createCharacteristic(pageUuid, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE)->setCallbacks(&pageCallbacks);
  if (!server->start()) return false;
  auto* adv = NimBLEDevice::getAdvertising();
  adv->enableScanResponse(true);
  if (!adv->addServiceUUID(serviceUuid) || !adv->setName("StickS3 Throw") || !adv->start()) return false;
  if (!configureFifo()) return false;
  return xTaskCreatePinnedToCore(acquire, "throw-imu", 4096, nullptr, 3, nullptr, 1) == pdPASS;
}

bool next(Frame& f) { return xQueueReceive(queue, &f, 0) == pdTRUE; }

Frame latest() {
  std::lock_guard<std::mutex> lock(dataMutex);
  return history[(head + preCapacity - 1) % preCapacity];
}

void fifoStats(uint32_t& frames, uint32_t& largestBatch, uint32_t& breaks) {
  std::lock_guard<std::mutex> lock(dataMutex);
  frames = fifoFrames;
  largestBatch = fifoPeak;
  breaks = fifoBreaks;
}

void scoringStarted(uint32_t us) {
  std::lock_guard<std::mutex> lock(dataMutex);
  scoringPress = us;
}

static bool scoringThisPress() {
  return active && std::abs(static_cast<int32_t>(scoringPress - pressTime)) < 100000;
}
bool released(uint32_t& us) {
  std::lock_guard<std::mutex> lock(dataMutex);
  if (!scoringThisPress() || current.releaseUs < 0) return false;
  us = pressTime + current.releaseUs;
  return true;
}

void ready(uint32_t us) {
  std::lock_guard<std::mutex> lock(dataMutex);
  if (scoringThisPress()) current.readyUs = static_cast<int32_t>(us - pressTime);
}
void limit(uint32_t us) {
  std::lock_guard<std::mutex> lock(dataMutex);
  if (scoringThisPress()) current.limitUs = static_cast<int32_t>(us - pressTime);
}
void finished(float distance, float best) {
  std::lock_guard<std::mutex> lock(dataMutex);
  if (!scoringThisPress()) return;
  current.distance = distance;
  current.best = best;
  ended = true;
  endTime = micros();
}
}  // namespace recorder
