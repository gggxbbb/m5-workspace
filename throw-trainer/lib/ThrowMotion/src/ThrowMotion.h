#pragma once

#include <ArduinoEigen/Eigen/Geometry>
#include <cstddef>
#include <cstdint>

namespace throwing {

using Vector = Eigen::Vector3f;

struct Release {
  float seconds;
  float distance;
};

struct Result {
  Release actual;
  Release best;
};

struct TrackPoint {
  float seconds;
  Vector velocity;
  Vector position;
};

enum class Quality { Good, WeakMotion, ExcessDrift, InvalidHeight };

enum class Limit { None, Acceleration, Rotation, Both };
Limit sensorLimit(const Vector& accelG, const Vector& gyroDps, bool freshAccel, bool freshGyro);

enum class ClipTiming { BeforeRelease, Debouncing, AfterRelease };
struct ReleaseButton {
  static constexpr uint32_t debounceUs = 4000;
  uint32_t time = 0;
  bool pending = false;
  bool confirmed = false;
  void observe(bool up, uint32_t now);
  ClipTiming classify(uint32_t sampleTime) const;
};

// 所有落点均相对于同一起手位置，沿本次前挥的水平方向投影。
Release landing(const TrackPoint& point, const Vector& up, const Vector& forward,
                float startHeight);
Quality compareReleases(const TrackPoint* points, std::size_t count, const Vector& up,
                        const Vector& forward, float releaseSeconds, float startHeight,
                        Result& result);

class Swing {
 public:
  static constexpr std::size_t capacity = 640;
  void begin(const Vector& stillAccelG, const Vector& gyroBiasDps);
  bool append(float seconds, const Vector& accelG, const Vector& gyroDps);
  bool atRest() const;
  bool estimateAtRelease(float seconds, float startHeight, Release& release) const;
  std::size_t size() const { return count_; }
  Quality evaluate(std::size_t stopIndex, float releaseSeconds, float startHeight,
                   Result& result);

 private:
  TrackPoint points_[capacity];
  std::size_t count_ = 0;
  Vector referenceGravity_, gyroBias_, lastRate_, lastAcceleration_;
  Eigen::Quaternionf attitude_;
};

}  // namespace throwing
