#include <M5Unified.h>
#include <utility/imu/BMI270_Class.hpp>
#include <ArduinoEigen.h>
#include <ThrowMotion.h>
#include "Screen.h"

using throwing::Vector;

enum class Stage { Idle, Calibrating, Ready, Recording, Finished, Fault };
static Stage stage = Stage::Idle;
static const char* faultReason;
static throwing::Swing swing;
static Vector accelSum, gyroSum, firstAccel, stillAccel, gyroBias;
static unsigned calibrationCount;
static uint32_t calibrationStart, lastSample, swingStart, quietStart, limitTime;
static size_t stopIndex;
static throwing::ReleaseButton releaseButton;
static throwing::Limit firstLimit;
static uint8_t freshSensors;
static int heightCm = 150;
static constexpr int buttonAPin = 11;

static void retry(const char* reason, const char* action) {
  stage = Stage::Finished;
  screen::message(M5.Display, "请重新挥动", reason, action, "按住 A 再试");
}

static bool configureSensor() {
  if (M5.Imu.getType() != m5::imu_bmi270) return false;
  auto* sensor = M5.Imu.getImuInstancePtr(0);
  // BMI270 连续寄存器依次设置加速度采样率、量程、角速度采样率、量程。
  // 两个传感器均为 200 Hz，量程分别为 ±16 g 和 ±2000 度/秒。
  constexpr uint8_t config[] = {0xA9, 0x03, 0xE9, 0x00};
  for (size_t i = 0; i < sizeof(config); ++i) {
    const uint8_t reg = m5::BMI270_Class::ACC_CONF_ADDR + i;
    if (!sensor->writeRegister8(reg, config[i])) return false;
    delay(1);
  }
  uint8_t readback[sizeof(config)];
  return sensor->readRegister(m5::BMI270_Class::ACC_CONF_ADDR, readback, sizeof(readback))
      && memcmp(config, readback, sizeof(config)) == 0;
}

static void calibrate(uint32_t now, const Vector& accel, const Vector& gyro) {
  if (std::abs(accel.norm() - 1.0f) > 0.07f || gyro.norm() > 6.0f) {
    calibrationCount = 0;
    return;
  }
  if (calibrationCount == 0 || (accel - firstAccel).norm() > 0.04f) {
    calibrationStart = now;
    calibrationCount = 0;
    accelSum.setZero();
    gyroSum.setZero();
    firstAccel = accel;
  }
  accelSum += accel;
  gyroSum += gyro;
  ++calibrationCount;
  if (now - calibrationStart < 400000) return;
  stillAccel = accelSum / calibrationCount;
  gyroBias = gyroSum / calibrationCount;
  screen::message(M5.Display, "可以挥动", "向前挥手", "出手时松开 A", "在前方停稳");
  if (!M5.Speaker.tone(1600, 80)) {
    retry("提示音播放失败", "请再试一次");
    return;
  }
  stage = Stage::Ready;
  lastSample = micros();
}

static float releaseSeconds() {
  const int32_t elapsed = static_cast<int32_t>(releaseButton.time - swingStart);
  return elapsed > 0 ? elapsed * 1e-6f : 0.0f;
}

static void finishClippedSwing() {
  const auto timing = releaseButton.classify(limitTime);
  if (timing == throwing::ClipTiming::Debouncing) return;
  const char* name = screen::limitName(firstLimit);
  if (timing == throwing::ClipTiming::BeforeRelease) {
    stage = Stage::Finished;
    screen::message(M5.Display, "请重新挥动", "松键前超量程", name, "按住 A 再试");
    return;
  }
  throwing::Release release;
  if (stage != Stage::Recording || !swing.estimateAtRelease(releaseSeconds(), heightCm * 0.01f, release)) {
    stage = Stage::Finished;
    screen::message(M5.Display, "投距无法估算", "松键后超量程", name, "按住 A 再试");
    return;
  }
  stage = Stage::Finished;
  screen::clipped(M5.Display, release.distance, firstLimit);
}

static void finishSwing() {
  throwing::Result result;
  switch (swing.evaluate(stopIndex, releaseSeconds(), heightCm * 0.01f, result)) {
    case throwing::Quality::WeakMotion: retry("向前挥动", "在前方停稳"); return;
    case throwing::Quality::ExcessDrift: retry("起手和收手时", "请保持静止"); return;
    case throwing::Quality::InvalidHeight: retry("按 B 键调整", "起手高度"); return;
    case throwing::Quality::Good: break;
  }
  stage = Stage::Finished;
  screen::result(M5.Display, result);
}

static void sample(uint32_t now, const Vector& accel, const Vector& gyro) {
  const uint32_t previous = lastSample;
  lastSample = now;
  if (stage == Stage::Calibrating) {
    if (now - previous > 15000) calibrationCount = 0;
    calibrate(now, accel, gyro);
    return;
  }
  if (stage == Stage::Ready) {
    if ((accel - stillAccel).norm() < 0.05f && (gyro - gyroBias).norm() < 6.0f) {
      if (releaseButton.confirmed) retry("请在挥动时", "松开 A 键");
      return;
    }
    stage = Stage::Recording;
    swingStart = previous;
    stopIndex = 0;
    swing.begin(stillAccel, gyroBias);
  }
  if (now - previous > 15000) { retry("采样中断", "请再挥动一次"); return; }
  const uint32_t elapsed = now - swingStart;
  if (elapsed > 3000000 || !swing.append(elapsed * 1e-6f, accel, gyro)) {
    retry("向前挥动一次", "随后停稳");
    return;
  }
  if (!swing.atRest()) {
    stopIndex = 0;
    return;
  }
  if (!stopIndex) {
    stopIndex = swing.size() - 1;
    quietStart = now;
  }
  if (releaseButton.confirmed && now - quietStart >= 220000 && now - releaseButton.time >= 220000) finishSwing();
}

void setup() {
  auto config = M5.config();
  config.internal_mic = false;
  M5.begin(config);
  Serial.begin(115200);
  M5.Display.setRotation(2);
  M5.Display.setTextDatum(top_left);
  M5.BtnA.setDebounceThresh(throwing::ReleaseButton::debounceUs / 1000);
  if (!configureSensor()) {
    stage = Stage::Fault;
    faultReason = "BMI270 initialization failed";
    screen::message(M5.Display, "传感器故障", "请检查设备", "并重新启动", "BMI270");
    return;
  }
  M5.Speaker.setVolume(64);
  if (!M5.Speaker.begin()) {
    stage = Stage::Fault;
    faultReason = "speaker initialization failed";
    screen::message(M5.Display, "扬声器故障", "请检查设备", "并重新启动", "提示音不可用");
    return;
  }
  screen::idle(M5.Display, heightCm * 0.01f);
}

void loop() {
  M5.update();
  if ((stage == Stage::Idle || stage == Stage::Finished || stage == Stage::Fault) &&
      Serial.available() && Serial.read() == '?') {
    if (stage == Stage::Fault) {
      Serial.printf("throw-trainer: %s\n", faultReason);
    } else {
      const unsigned fresh = M5.Imu.update();
      Vector raw(M5.Imu.getRawData(0), M5.Imu.getRawData(1), M5.Imu.getRawData(2));
      Serial.printf("throw-trainer: BMI270 ready, fresh=%u, accel=%.3f g, height=%d cm, lcd=%dx%d rotation=%u speaker=%u\n",
                    fresh, raw.norm() * (16.0f / 32768), heightCm,
                    M5.Display.width(), M5.Display.height(), M5.Display.getRotation(), M5.Speaker.isRunning());
    }
  }
  if (stage == Stage::Idle || stage == Stage::Finished) {
    if (M5.BtnB.wasPressed()) {
      heightCm = heightCm == 225 ? 50 : heightCm + 25;
      stage = Stage::Idle;
      screen::idle(M5.Display, heightCm * 0.01f);
    }
    if (M5.BtnA.wasPressed()) {
      screen::message(M5.Display, "正在校准", "保持起手姿势", "继续按住 A", "等候挥动提示");
      stage = Stage::Calibrating;
      releaseButton = {};
      firstLimit = throwing::Limit::None;
      calibrationCount = 0;
      freshSensors = 0;
      M5.Imu.update();
      lastSample = micros();
    }
  } else if (stage != Stage::Fault) {
    // 记录松键电平首次出现的时间，消抖确认后仍使用这个时间比较采样先后。
    releaseButton.observe(digitalRead(buttonAPin) == HIGH, micros());
    if (stage == Stage::Calibrating && releaseButton.confirmed) {
      retry("请按住 A 键", "直到校准完成");
      return;
    }
    if (firstLimit != throwing::Limit::None) {
      finishClippedSwing();
      delay(1);
      return;
    }
    const auto fresh = M5.Imu.update();
    const uint32_t now = micros();
    freshSensors |= fresh;
    constexpr uint8_t both = m5::IMU_Class::sensor_mask_accel | m5::IMU_Class::sensor_mask_gyro;
    if (fresh & both) {
      // 直接按配置的量程换算原始读数，保留两个传感器共同的右手坐标系。
      const Vector accel = Vector(M5.Imu.getRawData(0), M5.Imu.getRawData(1), M5.Imu.getRawData(2)) * (16.0f / 32768);
      const Vector gyro = Vector(M5.Imu.getRawData(3), M5.Imu.getRawData(4), M5.Imu.getRawData(5)) * (2000.0f / 32768);
      if (stage != Stage::Calibrating) {
        firstLimit = throwing::sensorLimit(accel, gyro, fresh & m5::IMU_Class::sensor_mask_accel,
                                          fresh & m5::IMU_Class::sensor_mask_gyro);
      }
      if (firstLimit != throwing::Limit::None) {
        limitTime = now;
        finishClippedSwing();
      } else if ((freshSensors & both) == both) {
        freshSensors = 0;
        sample(now, accel, gyro);
      }
    }
    if (firstLimit == throwing::Limit::None && static_cast<int32_t>(now - lastSample) > 100000) {
      retry("传感器数据中断", "请再试一次");
    }
  }
  delay(1);
}
