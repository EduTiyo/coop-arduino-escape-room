#include "../firmware/CommunicationTest/SafeLock.h"
#include <assert.h>
#include <stdio.h>

int main() {
  SafeLock lock;
  lock.configure(1, 1234);
  lock.update(9, 0);
  lock.update(9, 500);
  assert(lock.status() == SafeLock::PLAYING);
  lock.update(2, 510);
  assert(lock.errors() == 0 && "Oscilacao dentro da faixa inicial nao e inversao de uma etapa");
  for (uint32_t t = 520; t < 1000; t += 10) lock.update(t % 11, t);
  assert(lock.status() == SafeLock::PLAYING && lock.errors() == 0);
  puts("PASS: faixa de partida 0..10 nao produz falsos erros de direcao");
}
