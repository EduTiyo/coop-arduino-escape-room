#include "../firmware/CommunicationTest/SafeLock.h"
#include "../firmware/CommunicationTest/PotentiometerInput.h"
#include <assert.h>
#include <stdio.h>

static void arm(SafeLock &lock, uint32_t now = 0) {
  lock.update(0, now);
  lock.update(0, now + 399);
  assert(lock.status() == SafeLock::WAIT_START);
  lock.update(0, now + 400);
  assert(lock.status() == SafeLock::PLAYING);
}

int main() {
  SafeLock lock;
  lock.update(70, 0);
  lock.update(70, 1000);
  assert(lock.status() == SafeLock::WAIT_START);  // iniciar no alvo nao libera
  arm(lock, 1100);
  lock.update(40, 1600);
  lock.update(70, 1700);
  lock.update(71, 2099);
  assert(lock.completed() == 0);
  lock.update(70, 2100);
  assert(lock.completed() == 1);
  lock.update(50, 2200);
  lock.update(25, 2300);
  lock.update(25, 2700);
  assert(lock.completed() == 2);
  lock.update(40, 2800);
  lock.update(55, 2900);
  lock.update(55, 3300);
  assert(lock.status() == SafeLock::OPEN && lock.completed() == 3);
  const uint32_t revision = lock.revision();
  lock.update(0, 4000);
  assert(lock.status() == SafeLock::OPEN && lock.revision() == revision);
  const uint32_t snapshot = safeSnapshot(0, lock);
  assert(snapshot & SAFE_TAG);
  assert(((snapshot >> 8) & 7) == 3);
  assert(((snapshot >> 11) & 3) == SafeLock::OPEN);

  SafeLock reversed;
  arm(reversed);
  reversed.update(40, 500);
  reversed.update(38, 600);  // jitter tolerado
  assert(reversed.status() == SafeLock::PLAYING);
  reversed.update(34, 700);
  assert(reversed.status() == SafeLock::WAIT_START);
  assert(reversed.errors() == 1 && reversed.lastError() == SafeLock::WRONG_DIRECTION);

  SafeLock overshot;
  arm(overshot);
  overshot.update(74, 500);
  assert(overshot.status() == SafeLock::WAIT_START);
  assert(overshot.lastError() == SafeLock::OVERSHOOT);
  arm(overshot, 600);
  overshot.update(70, 1100);
  overshot.update(74, 1200);  // sair da tolerancia interrompe a permanencia
  assert(overshot.completed() == 0 && overshot.errors() == 2);

  SafeLock interruptedHold;
  arm(interruptedHold);
  interruptedHold.update(67, 500);
  interruptedHold.update(65, 700);  // saiu da faixa, sem inversao suficiente para erro
  interruptedHold.update(70, 800);
  interruptedHold.update(70, 1199);
  assert(interruptedHold.completed() == 0);
  interruptedHold.update(70, 1200);
  assert(interruptedHold.completed() == 1);

  SafeLock wrapped;
  arm(wrapped, UINT32_MAX - 200);
  assert(wrapped.status() == SafeLock::PLAYING);

  SafeLock filteredLock;
  PotentiometerInput sensor;
  sensor.begin(0);
  uint32_t now = 0;
  const auto sample = [&](uint16_t raw) {
    now += 10;
    sensor.sample(raw);
    filteredLock.update(sensor.position(), now);
  };
  for (int i = 0; i < 60; ++i) sample(0);
  for (int raw = 0; raw <= 716; raw += 4) sample(raw);
  for (int i = 0; i < 80; ++i) sample(716);
  assert(filteredLock.completed() == 1);
  for (int raw = 716; raw >= 256; raw -= 4) sample(raw);
  for (int i = 0; i < 80; ++i) sample(256);
  assert(filteredLock.completed() == 2);
  for (int raw = 256; raw <= 563; raw += 4) sample(raw);
  for (int i = 0; i < 80; ++i) sample(563);
  assert(filteredLock.status() == SafeLock::OPEN && filteredLock.errors() == 0);
  puts("PASS: sequencia completa, permanencia, direcao, overshoot, reinicio, snapshot e rollover");
  puts("PASS: percurso ADC pelo filtro real ate abertura do cofre");
}
