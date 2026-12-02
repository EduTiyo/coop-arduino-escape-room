#pragma once

#include <stdint.h>
#include <sstream>
#include <string>

using byte = uint8_t;
class __FlashStringHelper;
#define F(value) reinterpret_cast<const __FlashStringHelper *>(value)
constexpr uint8_t A0 = 14, A1 = 15, A2 = 16, A3 = 17, A4 = 18, A6 = 20;
constexpr uint8_t HIGH = 1, INPUT = 0, INPUT_PULLUP = 2;
static uint32_t fakeTime = 0;
inline unsigned long millis() { return fakeTime++; }
inline void delay(unsigned long ms) { fakeTime += ms; }
inline void delayMicroseconds(unsigned int us) { fakeTime += us / 1000; }
inline unsigned long micros() { return fakeTime * 1000; }
inline void randomSeed(unsigned long) {}
inline long random(long minimum, long) { return minimum; }
inline void pinMode(uint8_t, uint8_t) {}
inline int analogRead(uint8_t) { return 0; }
static int fakePressedPin = -1;
inline int digitalRead(uint8_t pin) { return pin == fakePressedPin ? 0 : HIGH; }

struct TestSerial {
  std::string output;
  void begin(unsigned long) {}
  std::string input;
  int available() { return int(input.size()); }
  int read() { if (input.empty()) return -1; char c = input[0]; input.erase(0, 1); return c; }
  void print(const __FlashStringHelper *text) {
    output += reinterpret_cast<const char *>(text);
  }
  void print(uint8_t value) { output += std::to_string(unsigned(value)); }
  template <typename T> void print(T value) {
    std::ostringstream stream;
    stream << value;
    output += stream.str();
  }
  template <typename T> void println(T value) { print(value); output += '\n'; }
};
static TestSerial Serial;
