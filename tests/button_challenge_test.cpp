#include "../firmware/CommunicationTest/ButtonChallenge.h"
#include "../firmware/CommunicationTest/ButtonInput.h"
#include <assert.h>
#include <stdio.h>

static void finishRound(ButtonChallenge &challenge) {
  assert(challenge.arm(challenge.rounds(), challenge.errors()));
  const uint8_t length = challenge.length();
  bool colors[6] = {};
  for (uint8_t i = 0; i < length; ++i) {
    colors[challenge.expectedColor()] = true;
    assert(challenge.press(challenge.expectedColor()));
  }
  for (uint8_t color = 1; color <= 5; ++color) assert(colors[color]);
}
int main() {
  ButtonChallenge challenge;
  challenge.configure(1, 1234);
  assert(!challenge.press(challenge.expectedColor())); // durante as piscadas
  assert(!challenge.arm(1, 0) && !challenge.arm(2, 1));
  for (uint8_t round = 0; round < 5; ++round) {
    assert(challenge.rounds() == round && challenge.length() == 5 + round);
    finishRound(challenge);
    assert(challenge.rounds() == round + 1 && !challenge.inputEnabled());
  }
  assert(challenge.done() && challenge.expectedColor() == 0);
  const uint32_t snapshot = buttonSnapshot(challenge);
  assert((snapshot & BUTTONS_TAG) == BUTTONS_TAG);
  assert(((snapshot >> 8) & 7) == 5 && ((snapshot >> 12) & 1) == 1);
  assert(((snapshot >> 13) & 1) == 0);
  assert(!challenge.arm(5, 0) && !challenge.press(1));

  challenge.configure(3, 1234);
  finishRound(challenge); finishRound(challenge);
  assert(challenge.rounds() == 2 && challenge.length() == 14);
  challenge.arm(2, 0);
  const uint8_t wrong = challenge.expectedColor() % 5 + 1;
  challenge.press(wrong);
  assert(challenge.rounds() == 2 && challenge.length() == 14 && challenge.completed() == 0 && challenge.errors() == 1);
  assert(!challenge.inputEnabled() && !challenge.arm(2, 0) && !challenge.arm(2, 0));
  assert(challenge.arm(2, 1));
  assert(challenge.pressMask(31));
  assert(challenge.errors() == 2 && challenge.rounds() == 2 && !challenge.inputEnabled());
  assert(!challenge.pressMask(0) && !challenge.pressMask(32));

  ButtonChallenge debounced;
  debounced.arm(0, 0);
  DebouncedButton button; button.begin(true, 0);
  if (button.update(false, 10)) debounced.press(1);
  if (button.update(true, 20)) debounced.press(1);
  if (button.update(false, 25)) debounced.press(1);
  if (button.update(false, 55)) debounced.press(1);
  if (button.update(false, 2000)) debounced.press(1);
  assert(debounced.completed() == 1 && debounced.errors() == 0);
  puts("PASS: cinco rodadas, todas as cores, comprimentos >5, bloqueio durante piscadas, erro preserva rodadas concluidas, ARM antigo e debounce");
}
