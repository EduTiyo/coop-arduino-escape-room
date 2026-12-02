#pragma once

#include <Arduino.h>
#include <array>
#include <deque>
#include <functional>
#include <string.h>
#include <vector>

constexpr uint8_t RF24_PA_LOW = 0, RF24_CRC_16 = 2, RF24_250KBPS = 2;
using TestFrame = std::array<byte, 12>;

class RF24 {
 public:
  RF24(uint8_t, uint8_t) {}
  std::deque<TestFrame> incoming;
  std::vector<TestFrame> outgoing;
  std::function<void(TestFrame)> onWrite;
  std::function<void()> onAvailable;
  std::function<void()> onStartListening;
  std::array<byte, 5> readingAddress = {}, writingAddress = {};
  unsigned rxDrops = 0;
  bool listening = true;
  bool begin() { return true; }
  void stopListening() { listening = false; }
  void startListening() { listening = true; if (onStartListening) onStartListening(); }
  bool receive(const TestFrame &frame, const std::array<byte, 5> &address) {
    if (!listening || address != readingAddress) return false;
    if (incoming.size() >= 3) { ++rxDrops; return false; }
    incoming.push_back(frame);
    return true;
  }
  uint8_t flush_rx() { incoming.clear(); return 0; }
  bool available() { if (onAvailable) onAvailable(); return listening && !incoming.empty(); }
  void read(void *destination, uint8_t size) {
    memcpy(destination, incoming.front().data(), size);
    incoming.pop_front();
  }
  bool write(const void *data, uint8_t size) {
    TestFrame frame = {};
    memcpy(frame.data(), data, size);
    outgoing.push_back(frame);
    if (onWrite) onWrite(frame);
    return true;
  }
  void setAutoAck(bool) {}
  void setRetries(uint8_t, uint8_t) {}
  void setCRCLength(uint8_t) {}
  void setPALevel(uint8_t) {}
  void setChannel(uint8_t) {}
  bool setDataRate(uint8_t) { return true; }
  void disableDynamicPayloads() {}
  void setPayloadSize(uint8_t) {}
  void openWritingPipe(const uint8_t *address) { memcpy(writingAddress.data(), address, 5); }
  void openReadingPipe(uint8_t, const uint8_t *address) { memcpy(readingAddress.data(), address, 5); }
};
