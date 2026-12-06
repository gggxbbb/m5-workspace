#include "ThrowMotion.h"
#include <algorithm>
#include <cmath>

namespace throwing {

constexpr float gravity = 9.80665f;
constexpr float radiansPerDegree = 0.01745329252f;

Limit sensorLimit(const Vector& accelG, const Vector& gyroDps, bool freshAccel, bool freshGyro) {
  const bool acceleration = freshAccel && accelG.cwiseAbs().maxCoeff() >= 15.9f;
  const bool rotation = freshGyro && gyroDps.cwiseAbs().maxCoeff() >= 1985.0f;
  if (acceleration) return rotation ? Limit::Both : Limit::Acceleration;
  return rotation ? Limit::Rotation : Limit::None;
}

void ReleaseButton::observe(bool up, uint32_t now) {
  if (confirmed) return;
  if (up && !pending) time = now;
  pending = up;
  confirmed = up && now - time >= debounceUs;
}

ClipTiming ReleaseButton::classify(uint32_t sampleTime) const {
  if (!pending || static_cast<int32_t>(sampleTime - time) <= 0) return ClipTiming::BeforeRelease;
  return confirmed ? ClipTiming::AfterRelease : ClipTiming::Debouncing;
}

static float flightSeconds(float height, float vertical) {
  return (vertical + std::sqrt(vertical * vertical + 2 * gravity * height)) / gravity;
}

Release landing(const TrackPoint& point, const Vector& up, const Vector& forward,
                float startHeight) {
  const float height = startHeight + point.position.dot(up);
  const float vertical = point.velocity.dot(up);
  const float flightTime = flightSeconds(height, vertical);
  return {point.seconds, point.position.dot(forward) + point.velocity.dot(forward) * flightTime};
}

void Swing::begin(const Vector& stillAccelG, const Vector& gyroBiasDps) {
  referenceGravity_ = stillAccelG;
  gyroBias_ = gyroBiasDps;
  attitude_.setIdentity();
  lastRate_.setZero();
  lastAcceleration_.setZero();
  points_[0] = {0, Vector::Zero(), Vector::Zero()};
  count_ = 1;
}

bool Swing::append(float seconds, const Vector& accelG, const Vector& gyroDps) {
  if (count_ == capacity) return false;
  const auto& prev = points_[count_ - 1];
  const float dt = seconds - prev.seconds;
  if (dt <= 0) return false;

  // 姿态相对于起手坐标系。挥动期间只用角速度更新姿态，保留手臂的线加速度。
  const Vector rate = (gyroDps - gyroBias_) * radiansPerDegree;
  const Vector step = (lastRate_ + rate) * (0.5f * dt);
  const float angle = step.norm();
  if (angle > 0) {
    attitude_ = (attitude_ * Eigen::Quaternionf(Eigen::AngleAxisf(angle, step / angle))).normalized();
  }
  const Vector acceleration = (attitude_ * accelG - referenceGravity_) * gravity;
  const Vector velocity = prev.velocity + (lastAcceleration_ + acceleration) * (0.5f * dt);
  points_[count_++] = {seconds, velocity, Vector::Zero()};
  lastRate_ = rate;
  lastAcceleration_ = acceleration;
  return true;
}

bool Swing::atRest() const {
  return lastRate_.norm() < 10 * radiansPerDegree && lastAcceleration_.norm() < 0.85f;
}

bool Swing::estimateAtRelease(float seconds, float startHeight, Release& release) const {
  // 只积分松键前的有效样本。最后一个采样点到松键之间，用最近一段的加速度外推。
  if (count_ < 2 || seconds < 0) return false;
  std::size_t i = 0;
  Vector position = Vector::Zero();
  while (i + 1 < count_ && points_[i + 1].seconds <= seconds) {
    const auto& a = points_[i];
    const auto& b = points_[++i];
    position += (a.velocity + b.velocity) * (0.5f * (b.seconds - a.seconds));
  }
  const auto& last = points_[i];
  const float dt = seconds - last.seconds;
  if (i == 0 || dt > 0.015f) return false;
  const auto& prev = points_[i - 1];
  const Vector accel = (last.velocity - prev.velocity) / (last.seconds - prev.seconds);
  const Vector velocity = last.velocity + accel * dt;
  position += (last.velocity + velocity) * (0.5f * dt);
  const Vector up = referenceGravity_.normalized();
  const float height = startHeight + position.dot(up);
  if (height < 0) return false;
  const Vector impact = position + velocity * flightSeconds(height, velocity.dot(up));
  release = {seconds, (impact - up * impact.dot(up)).norm()};
  return true;
}

Quality Swing::evaluate(std::size_t stopIndex, float releaseSeconds, float startHeight,
                        Result& result) {
  if (!stopIndex || stopIndex >= count_) return Quality::WeakMotion;
  const auto& stop = points_[stopIndex];
  const Vector residual = stop.velocity;
  float peakSpeed = 0;
  for (std::size_t i = 1; i <= stopIndex; ++i) {
    peakSpeed = std::max(peakSpeed, points_[i].velocity.norm());
  }
  if (residual.norm() > std::max(0.65f, 0.30f * peakSpeed)) return Quality::ExcessDrift;

  // 起手和收手都静止。将终点速度误差按经过的时间分摊，再积分求手的位置。
  for (std::size_t i = 1; i <= stopIndex; ++i) {
    auto& p = points_[i];
    const auto& prev = points_[i - 1];
    p.velocity -= residual * (p.seconds / stop.seconds);
    p.position = prev.position + (prev.velocity + p.velocity) * (0.5f * (p.seconds - prev.seconds));
  }
  const Vector up = referenceGravity_.normalized();
  const Vector travel = stop.position - up * stop.position.dot(up);
  if (travel.norm() < 0.12f || peakSpeed < 0.7f) return Quality::WeakMotion;
  const Vector forward = travel.normalized();
  return compareReleases(points_, stopIndex + 1, up, forward, releaseSeconds, startHeight, result);
}

Quality compareReleases(const TrackPoint* points, std::size_t count, const Vector& up,
                        const Vector& forward, float releaseSeconds, float startHeight,
                        Result& result) {
  if (count < 2) return Quality::WeakMotion;
  TrackPoint actual = releaseSeconds <= points[0].seconds ? points[0] : points[count - 1];
  for (std::size_t i = 0; i < count; ++i) {
    const auto& p = points[i];
    if (startHeight + p.position.dot(up) < 0) return Quality::InvalidHeight;
    if (i == 0) continue;
    const auto& prev = points[i - 1];
    if (prev.seconds <= releaseSeconds && releaseSeconds <= p.seconds) {
      const float weight = (releaseSeconds - prev.seconds) / (p.seconds - prev.seconds);
      actual.velocity = prev.velocity + weight * (p.velocity - prev.velocity);
      actual.position = prev.position + weight * (p.position - prev.position);
    }
  }
  actual.seconds = releaseSeconds;
  result.actual = landing(actual, up, forward, startHeight);
  result.best = result.actual;
  for (std::size_t i = 0; i < count; ++i) {
    const Release candidate = landing(points[i], up, forward, startHeight);
    if (candidate.distance > result.best.distance) result.best = candidate;
  }
  return Quality::Good;
}

}  // namespace throwing
