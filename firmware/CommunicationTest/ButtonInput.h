#pragma once

#include <stdint.h>

// Leitura ativa em LOW. Emite apenas a borda de pressionamento estabilizada.
class DebouncedButton {
 public:
  void begin(bool high, uint32_t now) {
    rawHigh_ = stableHigh_ = high;
    changedAt_ = now;
  }

  bool update(bool high, uint32_t now) {
    if (high != rawHigh_) {
      rawHigh_ = high;
      changedAt_ = now;
    }
    if (rawHigh_ != stableHigh_ && uint32_t(now - changedAt_) >= 30) {
      stableHigh_ = rawHigh_;
      return !stableHigh_;
    }
    return false;
  }

 private:
  bool rawHigh_ = true;
  bool stableHigh_ = true;
  uint32_t changedAt_ = 0;
};

