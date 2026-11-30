#include "../firmware/CommunicationTest/ButtonInput.h"
#include <assert.h>
#include <stdio.h>

int main() {
  DebouncedButton button;
  button.begin(true, 0);
  assert(!button.update(false, 10));
  assert(!button.update(true, 15));  // rebote
  assert(!button.update(false, 20));
  assert(!button.update(false, 49));
  assert(button.update(false, 50));
  assert(!button.update(false, 2000));  // segurar nao repete
  assert(!button.update(true, 2010));
  assert(!button.update(true, 2040));   // soltar nao gera evento
  assert(!button.update(false, 2050));
  assert(button.update(false, 2080));  // segundo pressionamento

  button.begin(true, UINT32_MAX - 20);
  assert(!button.update(false, UINT32_MAX - 10));
  assert(!button.update(false, 18));
  assert(button.update(false, 19));   // rollover de millis

  puts("PASS: debounce, pressionamento unico, soltura e rollover");
}
