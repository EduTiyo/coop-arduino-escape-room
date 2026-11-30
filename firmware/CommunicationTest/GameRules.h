#pragma once
#include <stdint.h>

inline uint16_t nextGameRandom(uint16_t &seed) {
  seed = uint16_t(uint32_t(seed) * 25173UL + 13849UL);
  return seed;
}
inline uint8_t buttonCount(uint8_t difficulty) {
  return difficulty == 3 ? 12 : (difficulty == 2 ? 8 : 5);
}
inline uint8_t safeCount(uint8_t difficulty) {
  return difficulty == 3 ? 7 : (difficulty == 2 ? 5 : 3);
}
