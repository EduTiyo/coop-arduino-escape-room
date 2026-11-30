#include "../firmware/CommunicationTest/ButtonChallenge.h"
#include "../firmware/CommunicationTest/SafeLock.h"
#include <assert.h>
#include <stdio.h>

int main() {
  const uint8_t goldenColors[] = {3, 5, 4, 2, 3};
  const uint8_t goldenTargets[] = {71, 29, 85};
  for (uint8_t difficulty = 1; difficulty <= 3; ++difficulty) {
    ButtonChallenge challenge;
    challenge.configure(difficulty, 1234);
    uint16_t seed = 1234;
    for (uint8_t i = 0; i < buttonCount(difficulty); ++i) {
      const uint8_t color = nextGameRandom(seed) % 5 + 1;
      assert(challenge.expectedColor() == color);
      if (difficulty == 1) assert(color == goldenColors[i]);
      challenge.press(color);
    }
    assert(challenge.done());
    challenge.configure(difficulty, 1234);
    assert(!challenge.done() && challenge.completed() == 0 && challenge.errors() == 0);

    SafeLock lock;
    lock.configure(difficulty, 1234);
    uint32_t time = 0;
    lock.update(0, time);
    time += 600;
    lock.update(0, time);
    seed = 1234 ^ 0x5A5A;
    for (uint8_t i = 0; i < safeCount(difficulty); ++i) {
      const uint8_t offset = nextGameRandom(seed) % 16;
      const uint8_t target = i % 2 == 0 ? 70 + offset : 15 + offset;
      if (difficulty == 1) assert(target == goldenTargets[i]);
      lock.update(target, time += 100);
      lock.update(target, time += 600);
      assert(lock.completed() == i + 1);
    }
    assert(lock.status() == SafeLock::OPEN);
    lock.configure(difficulty, 1234);
    assert(lock.status() == SafeLock::WAIT_START && lock.errors() == 0);
  }
  puts("PASS: configuracao, sequencias e reinicio nas tres dificuldades");
}
