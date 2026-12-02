#include "../firmware/CommunicationTest/ButtonChallenge.h"
#include "../firmware/CommunicationTest/SafeLock.h"
#include <assert.h>
#include <stdio.h>

int main() {
  const uint8_t goldenColors[5][9] = {{1,5,2,4,3}, {2,1,4,5,3,5}, {1,4,5,2,3,1,5}, {2,3,4,5,1,4,1,2}, {3,2,1,5,4,5,1,4,5}};
  const uint8_t goldenTargets[] = {71, 29, 85};
  for (uint8_t difficulty = 1; difficulty <= 3; ++difficulty) {
    ButtonChallenge challenge;
    challenge.configure(difficulty, 1234);
    for (uint8_t round = 0; round < 5; ++round) {
      assert(challenge.arm(round, 0));
      bool seen[6] = {};
      const uint8_t length = buttonCount(difficulty) + round;
      assert(challenge.length() == length);
      for (uint8_t i = 0; i < length; ++i) {
        const uint8_t color = challenge.expectedColor();
        if (difficulty == 1) assert(color == goldenColors[round][i]);
        seen[color] = true;
        challenge.press(color);
      }
      for (uint8_t color = 1; color <= 5; ++color) assert(seen[color]);
    }
    assert(challenge.done());
    challenge.configure(difficulty, 1234);
    assert(!challenge.done() && challenge.rounds() == 0 && challenge.errors() == 0);
    uint16_t seed;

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
