#pragma once

#include <stdint.h>

// Filtro exponencial em ponto fixo. Mantem a posicao mais recente enquanto
// outra mensagem aguarda ACK, sem acumular leituras antigas em uma fila.
class PotentiometerInput {
 public:
  void begin(uint16_t raw) {
    filtered_ = int32_t(raw) * 8;
    position_ = percent(raw);
    sent_ = false;
  }

  void sample(uint16_t raw) {
    filtered_ += (int32_t(raw) * 8 - filtered_) / 8;
    position_ = percent(uint16_t(filtered_ / 8));
  }

  uint8_t position() const { return position_; }

  bool take(uint32_t now, uint8_t &position) {
    int difference = int(position_) - int(lastPosition_);
    if (difference < 0) difference = -difference;
    if (sent_) {
      if (uint32_t(now - lastAt_) < 200) return false;
      // Histerese de 2 pontos; permite tambem chegar exatamente aos extremos.
      if (difference < 2 &&
          !(difference > 0 && (position_ == 0 || position_ == 100))) return false;
    }
    position = lastPosition_ = position_;
    lastAt_ = now;
    sent_ = true;
    return true;
  }

 private:
  static uint8_t percent(uint16_t raw) {
    return uint8_t((uint32_t(raw) * 100 + 511) / 1023);
  }
  int32_t filtered_ = 0;
  uint8_t position_ = 0;
  uint8_t lastPosition_ = 0;
  uint32_t lastAt_ = 0;
  bool sent_ = false;
};
