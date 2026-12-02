#define NODE_ID 1
#include "../firmware/CommunicationTest/CommunicationTest.ino"
#include <assert.h>
#include <stdio.h>

static void pressYellow() {
  fakePressedPin = A0;
  atualizaEntradas();
  fakeTime += 35;
  atualizaEntradas();
}
int main() {
  setup();
  Serial.output.clear();
  pressYellow();
  assert(Serial.output.find("BUTTON_PRESSED color=AMARELO") != std::string::npos &&
         "Leitura fisica ficou invisivel enquanto aguardava configuracao");
  assert(buttonChallenge.completed() == 0 && buttonChallenge.errors() == 0);
  assert(Serial.output.find("BUTTONS_WAIT_CONFIG") != std::string::npos);
  fakePressedPin = -1;
  atualizaEntradas(); fakeTime += 35; atualizaEntradas();
  configurado = true;
  dificuldadeAtual = 1;
  buttonChallenge.arm(0, 0);
  pressYellow();
  assert(buttonChallenge.completed() == 1);
  puts("PASS: botao visivel sem partida e desafio validado apenas quando ativo");
}
