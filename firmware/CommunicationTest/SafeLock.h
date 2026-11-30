#pragma once

#include <stdint.h>

// Primeira combinacao de bancada. Todas as direcoes referem-se a escala,
// nao ao sentido fisico do eixo, que depende da ligacao das extremidades.
class SafeLock {
 public:
  enum Status : uint8_t { WAIT_START = 0, PLAYING = 1, OPEN = 2 };
  enum Error : uint8_t { NONE = 0, WRONG_DIRECTION = 1, OVERSHOOT = 2 };

  void update(uint8_t position, uint32_t now) {
    if (status_ == OPEN) return;
    if (status_ == WAIT_START) {
      if (position > 10) { holding_ = false; return; }
      if (!heldFor(now)) return;
      status_ = PLAYING;
      anchor_ = extreme_ = position;
      holding_ = false;
      ++revision_;
      return;
    }

    const uint8_t target = targetFor(step_);
    const bool increasing = step_ != 1;
    if (increasing ? position > extreme_ : position < extreme_) extreme_ = position;
    const int reverse = increasing ? int(extreme_) - position : int(position) - extreme_;
    if (reverse >= 6) { fail(WRONG_DIRECTION); return; }
    if (increasing ? position > target + 3 : position + 3 < target) {
      fail(OVERSHOOT);
      return;
    }

    const int travel = increasing ? int(position) - anchor_ : int(anchor_) - position;
    int distance = int(position) - target;
    if (distance < 0) distance = -distance;
    if (travel < 5 || distance > 3) { holding_ = false; return; }
    if (!heldFor(now)) return;
    ++step_;
    ++revision_;
    holding_ = false;
    anchor_ = extreme_ = position;
    if (step_ == 3) status_ = OPEN;
  }

  Status status() const { return status_; }
  uint8_t completed() const { return step_; }
  uint8_t errors() const { return errors_; }
  Error lastError() const { return lastError_; }
  uint32_t revision() const { return revision_; }

 private:
  static uint8_t targetFor(uint8_t step) {
    return step == 0 ? 70 : (step == 1 ? 25 : 55);
  }

  bool heldFor(uint32_t now) {
    if (!holding_) { holding_ = true; heldSince_ = now; return false; }
    return uint32_t(now - heldSince_) >= 400;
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
