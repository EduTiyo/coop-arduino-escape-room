#include "../firmware/CommunicationTest/PotentiometerInput.h"
#include <assert.h>
#include <stdio.h>

int main() {
  PotentiometerInput pot;
  uint8_t value = 0;
  pot.begin(512);
  assert(pot.take(0, value) && value == 50);
  for (uint32_t i = 1; i <= 100; ++i) {
    pot.sample(i % 2 ? 510 : 514);
    assert(!pot.take(i * 10, value));  // ruido pequeno nao envia
  }
  for (int i = 0; i < 100; ++i) pot.sample(1023);
  assert(pot.take(1100, value) && value == 100);
  assert(!pot.take(1400, value));      // parado nao repete
  for (int i = 0; i < 100; ++i) pot.sample(0);
  assert(!pot.take(1200, value));      // intervalo minimo entre mensagens
  assert(pot.take(1300, value) && value == 0);
  for (int i = 0; i < 100; ++i) pot.sample(200);
  for (int i = 0; i < 100; ++i) pot.sample(800);
  assert(pot.take(1500, value) && value == 78);  // entrega ultima posicao

  pot.begin(0);
  assert(pot.take(UINT32_MAX - 100, value) && value == 0);
  for (int i = 0; i < 100; ++i) pot.sample(1023);
  assert(!pot.take(98, value));
  assert(pot.take(99, value) && value == 100);   // rollover
  puts("PASS: filtro, limites, histerese, taxa, ultima posicao e rollover");
}
