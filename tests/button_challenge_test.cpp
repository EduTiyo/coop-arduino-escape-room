#include "../firmware/CommunicationTest/ButtonChallenge.h"
#include "../firmware/CommunicationTest/ButtonInput.h"
#include <assert.h>
#include <stdio.h>

int main() {
  ButtonChallenge challenge;
  assert(challenge.expectedColor() == 1 && challenge.completed() == 0);
  assert(!challenge.press(0) && !challenge.press(6));
  assert(challenge.revision() == 0);
  assert(challenge.press(1) && challenge.completed() == 1);
  assert(challenge.press(2) && challenge.completed() == 2);
  assert(challenge.press(5));  // erro: recomece desde o amarelo
  assert(challenge.completed() == 0 && challenge.errors() == 1);
  assert(challenge.expectedColor() == 1);
  assert(challenge.press(1));
  assert(challenge.press(1));  // amarelo errado nao conta como novo inicio
  assert(challenge.completed() == 0 && challenge.errors() == 2);
  for (uint8_t color = 1; color <= 5; ++color) {
    assert(challenge.press(color));
    assert(challenge.completed() == color);
  }
  assert(challenge.done() && challenge.expectedColor() == 0);
  const uint32_t finalSnapshot = buttonSnapshot(challenge);
  assert(finalSnapshot & BUTTONS_TAG);
  assert((finalSnapshot & 7) == 5);
  assert(((finalSnapshot >> 8) & 7) == 5);
  assert(((finalSnapshot >> 11) & 1) == 1);
  assert(((finalSnapshot >> 16) & 255) == 2);
  assert(((finalSnapshot >> 24) & 15) == 5);
  const uint32_t doneRevision = challenge.revision();
  assert(!challenge.press(3));
  assert(challenge.revision() == doneRevision);
  assert(buttonSnapshot(challenge) == finalSnapshot);

  ButtonChallenge errors;
  for (int i = 0; i < 300; ++i) assert(errors.press(5));
  assert(errors.errors() == 255 && !errors.done());

  ButtonChallenge simultaneous;
  assert(simultaneous.pressMask(1));
  assert(simultaneous.completed() == 1);
  assert(simultaneous.pressMask(31));  // apertar todos juntos nao resolve
  assert(simultaneous.completed() == 0 && simultaneous.errors() == 1);
  assert(!simultaneous.pressMask(0) && !simultaneous.pressMask(32));
  for (uint8_t i = 0; i < 5; ++i) simultaneous.pressMask(uint8_t(1U << i));
  assert(simultaneous.done());

  // Entrada real: rebote e botao segurado so podem gerar um passo.
  ButtonChallenge debounced;
  DebouncedButton button;
  button.begin(true, 0);
  if (button.update(false, 10)) debounced.press(1);
  if (button.update(true, 20)) debounced.press(1);
  if (button.update(false, 25)) debounced.press(1);
  if (button.update(false, 55)) debounced.press(1);
  if (button.update(false, 2000)) debounced.press(1);
  assert(debounced.completed() == 1 && debounced.errors() == 0);

  // Uma mensagem anterior em voo e imutavel; as proximas leituras continuam
  // validando e deixam DONE disponivel para a proxima transacao.
  ButtonChallenge offline;
  offline.press(1);
  const uint32_t inFlight = buttonSnapshot(offline);
  const uint32_t queuedRevision = offline.revision();
  for (uint8_t color = 2; color <= 5; ++color) offline.press(color);
  assert(((inFlight >> 8) & 7) == 1);
  assert(offline.revision() != queuedRevision);
  assert(((buttonSnapshot(offline) >> 11) & 1) == 1);
  puts("PASS: sequencia, erro, reinicio, DONE, saturacao, debounce e snapshot durante espera");
}
