#pragma once
#include <stdint.h>
#include "GameRules.h"

constexpr uint8_t BUTTON_ROUNDS = 5;
class ButtonChallenge {
 public:
  void configure(uint8_t difficulty, uint16_t seed) {
    *this = ButtonChallenge();
    baseLength_ = buttonCount(difficulty);
    seed_ = seed;
    makeSequence();
  }
  bool arm(uint8_t round, uint8_t errors) {
    if (done() || inputEnabled_ || round != rounds_ || errors != errors_) return false;
    inputEnabled_ = true;
    ++revision_;
    return true;
  }
  bool pressMask(uint8_t mask) {
    if (!inputEnabled_ || done() || mask == 0 || mask > 31) return false;
    if ((mask & (mask - 1)) != 0) { lastColor_ = 0; fail(); return true; }
    uint8_t color = 1;
    while ((mask >>= 1) != 0) ++color;
    return press(color);
  }
  bool press(uint8_t color) {
    if (!inputEnabled_ || done() || color < 1 || color > 5) return false;
    lastColor_ = color;
    if (color != expectedColor()) { fail(); return true; }
    ++completed_;
    if (completed_ == length()) {
      completed_ = 0;
      ++rounds_;
      inputEnabled_ = false;
      if (!done()) makeSequence();
    }
    ++revision_;
    return true;
  }
  uint8_t length() const { return baseLength_ + (done() ? BUTTON_ROUNDS - 1 : rounds_); }
  bool done() const { return rounds_ == BUTTON_ROUNDS; }
  bool inputEnabled() const { return inputEnabled_; }
  uint8_t completed() const { return completed_; }
  uint8_t rounds() const { return rounds_; }
  uint8_t lastColor() const { return lastColor_; }
  uint8_t errors() const { return errors_; }
  uint8_t expectedColor() const { return done() ? 0 : sequence_[completed_]; }
  uint32_t revision() const { return revision_; }
 private:
  void makeSequence() {
    uint16_t random = seed_ ^ uint16_t(uint32_t(rounds_ + 1) * 0x9E37UL);
    for (uint8_t i = 0; i < 5; ++i) sequence_[i] = i + 1;
    for (uint8_t i = 4; i > 0; --i) {
      const uint8_t j = nextGameRandom(random) % (i + 1);
      const uint8_t previous = sequence_[i]; sequence_[i] = sequence_[j]; sequence_[j] = previous;
    }
    for (uint8_t i = 5; i < length(); ++i) sequence_[i] = nextGameRandom(random) % 5 + 1;
  }
  void fail() {
    completed_ = 0; inputEnabled_ = false;
    if (errors_ != 255) ++errors_;
    makeSequence(); ++revision_;
  }
  uint8_t sequence_[16] = {1, 2, 3, 4, 5};
  uint8_t baseLength_ = 5, completed_ = 0, rounds_ = 0, lastColor_ = 0, errors_ = 0;
  uint16_t seed_ = 0;
  bool inputEnabled_ = false;
  uint32_t revision_ = 0;
};

// Bit 29 identifica o formato de cinco rodadas; bit 30 identifica botoes.
constexpr uint32_t BUTTONS_TAG = 0x60000000UL;
inline uint32_t buttonSnapshot(const ButtonChallenge &challenge) {
  return BUTTONS_TAG | uint32_t(challenge.lastColor()) |
         (uint32_t(challenge.completed()) << 3) |
         (uint32_t(challenge.rounds()) << 8) |
         (uint32_t(challenge.done()) << 12) |
         (uint32_t(!challenge.inputEnabled() && !challenge.done()) << 13) |
         (uint32_t(challenge.errors()) << 16) |
         (uint32_t(challenge.length()) << 24);
}
