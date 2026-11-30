#pragma once

#include <stdint.h>
#include "GameRules.h"

// Combinacao de bancada, a ser substituida por configuracao de partida.
// 1 amarelo, 2 vermelho, 3 verde, 4 azul, 5 preto.
static const uint8_t BUTTON_DEMO_SEQUENCE[] = {1, 2, 3, 4, 5};
constexpr uint8_t BUTTON_SEQUENCE_LENGTH = sizeof(BUTTON_DEMO_SEQUENCE);

class ButtonChallenge {
 public:
  void configure(uint8_t difficulty, uint16_t seed) {
    *this = ButtonChallenge();
    length_ = buttonCount(difficulty);
    for (uint8_t i = 0; i < length_; ++i) sequence_[i] = nextGameRandom(seed) % 5 + 1;
  }
  uint8_t length() const { return length_; }
  bool pressMask(uint8_t mask) {
    if (done() || mask == 0 || mask > 31) return false;
    if ((mask & (mask - 1)) != 0) {
      lastColor_ = 0;
      completed_ = 0;
      if (errors_ != 255) ++errors_;
      ++revision_;
      return true;
    }
    uint8_t color = 1;
    while ((mask >>= 1) != 0) ++color;
    return press(color);
  }

  bool press(uint8_t color) {
    if (done() || color < 1 || color > 5) return false;
    lastColor_ = color;
    if (color == expectedColor()) {
      ++completed_;
    } else {
      completed_ = 0;
      if (errors_ != 255) ++errors_;
    }
    ++revision_;
    return true;
  }

  bool done() const { return completed_ == length_; }
  uint8_t completed() const { return completed_; }
  uint8_t lastColor() const { return lastColor_; }
  uint8_t errors() const { return errors_; }
  uint8_t expectedColor() const {
    return done() ? 0 : sequence_[completed_];
  }
  uint32_t revision() const { return revision_; }

 private:
  uint8_t sequence_[12] = {1, 2, 3, 4, 5};
  uint8_t length_ = 5;
  uint8_t completed_ = 0;
  uint8_t lastColor_ = 0;
  uint8_t errors_ = 0;
  uint32_t revision_ = 0;
};

constexpr uint32_t BUTTONS_TAG = 0x40000000UL;
inline uint32_t buttonSnapshot(const ButtonChallenge &challenge) {
  return BUTTONS_TAG | uint32_t(challenge.lastColor()) |
         (uint32_t(challenge.completed()) << 8) |
         (uint32_t(challenge.done()) << 12) |
         (uint32_t(challenge.errors()) << 16) |
         (uint32_t(challenge.length()) << 24);
}
