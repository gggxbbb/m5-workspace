#pragma once
#include <cstdint>

namespace recorder {

constexpr int buttonPin = 11;
constexpr uint8_t discontinuity = 0x80;
struct __attribute__((packed)) Frame {
  uint32_t us;
  int16_t raw[6];
  uint8_t fresh;
};
static_assert(sizeof(Frame) == 17);

bool begin();
bool next(Frame& frame);
Frame latest();
void fifoStats(uint32_t& frames, uint32_t& largestBatch, uint32_t& breaks);
bool released(uint32_t& us);
void scoringStarted(uint32_t us);
void ready(uint32_t us);
void limit(uint32_t us);
void finished(float distance, float best);

}  // namespace recorder
