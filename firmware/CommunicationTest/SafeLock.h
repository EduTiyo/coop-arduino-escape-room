#pragma once

#include <stdint.h>
#include "GameRules.h"

// Primeira combinacao de bancada. Todas as direcoes referem-se a escala,
// nao ao sentido fisico do eixo, que depende da ligacao das extremidades.
class SafeLock {
 public:
  enum Status : uint8_t { WAIT_START = 0, PLAYING = 1, OPEN = 2 };
  enum Error : uint8_t { NONE = 0, WRONG_DIRECTION = 1, OVERSHOOT = 2 };

  void configure(uint8_t difficulty, uint16_t seed) {
    *this = SafeLock();
    length_ = safeCount(difficulty);
    tolerance_ = difficulty == 1 ? 5 : (difficulty == 2 ? 3 : 2);
    holdMs_ = difficulty == 1 ? 500 : (difficulty == 2 ? 400 : 300);
    seed ^= 0x5A5A;
    for (uint8_t i = 0; i < length_; ++i) {
      const uint8_t offset = nextGameRandom(seed) % 16;
      targets_[i] = (i % 2 == 0) ? 70 + offset : 15 + offset;
    }
  }
  uint8_t length() const { return length_; }

  void update(uint8_t position, uint32_t now) {
    if (status_ == OPEN) return;
    if (status_ == WAIT_START) {
      if (position > 10) { holding_ = false; return; }
      if (!heldFor(now)) return;
      status_ = PLAYING;
      anchor_ = extreme_ = position;
      leftStart_ = false;
      holding_ = false;
      ++revision_;
      return;
    }

    // 0..10 e uma faixa de preparacao. Nao conte ruido nessa mesma faixa
    // como inversao antes de o jogador iniciar o primeiro movimento.
    if (step_ == 0 && !leftStart_) {
      if (position <= 10) {
        anchor_ = extreme_ = position;
        holding_ = false;
        return;
      }
      leftStart_ = true;
    }
    const uint8_t target = targets_[step_];
    const bool increasing = step_ % 2 == 0;
    if (increasing ? position > extreme_ : position < extreme_) extreme_ = position;
    const int reverse = increasing ? int(extreme_) - position : int(position) - extreme_;
    if (reverse >= 6) { fail(WRONG_DIRECTION); return; }
    if (increasing ? position > target + tolerance_ : position + tolerance_ < target) {
      fail(OVERSHOOT);
      return;
    }

    const int travel = increasing ? int(position) - anchor_ : int(anchor_) - position;
    int distance = int(position) - target;
    if (distance < 0) distance = -distance;
    if (travel < 5 || distance > tolerance_) { holding_ = false; return; }
    if (!heldFor(now)) return;
    ++step_;
    ++revision_;
    holding_ = false;
    anchor_ = extreme_ = position;
    if (step_ == length_) status_ = OPEN;
  }

  Status status() const { return status_; }
  uint8_t completed() const { return step_; }
  uint8_t errors() const { return errors_; }
  Error lastError() const { return lastError_; }
  uint32_t revision() const { return revision_; }

 private:
  uint8_t targets_[7] = {70, 25, 55};
  uint8_t length_ = 3;
  uint8_t tolerance_ = 3;
  uint16_t holdMs_ = 400;

  bool heldFor(uint32_t now) {
    if (!holding_) { holding_ = true; heldSince_ = now; return false; }
    return uint32_t(now - heldSince_) >= holdMs_;
  }

  void fail(Error error) {
    status_ = WAIT_START;
    step_ = 0;
    holding_ = false;
    if (errors_ != 255) ++errors_;
    lastError_ = error;
    ++revision_;
  }

  Status status_ = WAIT_START;
  Error lastError_ = NONE;
  uint8_t step_ = 0;
  uint8_t errors_ = 0;
  uint8_t anchor_ = 0;
  uint8_t extreme_ = 0;
  bool holding_ = false;
  bool leftStart_ = false;
  uint32_t heldSince_ = 0;
  uint32_t revision_ = 0;
};

// Estado do cofre em um valor de 32 bits, copiado para os dados do pacote.
// A revisao local garante envio apos uma mudanca durante uma transacao em voo.
constexpr uint32_t SAFE_TAG = 0x80000000UL;
inline uint32_t safeSnapshot(uint8_t position, const SafeLock &lock) {
  return SAFE_TAG | uint32_t(position) | (uint32_t(lock.completed()) << 8) |
         (uint32_t(lock.status()) << 11) | (uint32_t(lock.errors()) << 16) |
         (uint32_t(lock.lastError()) << 24);
}
