// Usa transmite() e envia() reais, com filtro fisico e FIFO RX de tres quadros.
// Reproduz CTS perdido em meio aos quadros do outro jogador, como no log do no 1.
#define NODE_ID 1
#include "../firmware/CommunicationTest/CommunicationTest.ino"
#include <assert.h>
#include <stdio.h>

static TestFrame frame(byte destination, byte source, byte type, byte id, uint32_t value) {
  TestFrame p = {};
  p[0] = destination; p[1] = source; p[2] = type; p[3] = id;
  colocaValor(p.data(), value); colocaPartida(p.data(), 8);
  return p;
}
int main() {
  setup();
  partidaAtual = 8; configurado = true; dificuldadeAtual = 1;
  // Descobre os enderecos usados pelo codigo real para respostas aos nos 1 e 2.
  meuEnd = 0;
  TestFrame probe = {};
  transmite(1, probe.data(), CTS);
  const auto address1 = radio.writingAddress;
  transmite(2, probe.data(), CTS);
  const auto address2 = radio.writingAddress;
  meuEnd = 1;
  TestFrame sent = frame(0, 1, RTS, 2, 1157627904UL);
  byte responseType = CTS;
  radio.onWrite = [&](TestFrame packet) { responseType = packet[2] == RTS ? CTS : ACK; };
  radio.onStartListening = [&]() {
    // Uma rajada do outro no chega antes da resposta para este jogador.
    radio.receive(frame(0, 2, RTS, 82, 2166882337UL), address2);
    radio.receive(frame(2, 0, CTS, 82, 2166882337UL), address2);
    radio.receive(frame(0, 2, DATA, 82, 2166882337UL), address2);
    radio.receive(frame(1, 0, responseType, 2, 1157627904UL), address1);
  };
  assert(envia(0, sent.data()) && "Trafego do no 2 lotou o FIFO e descartou CTS do no 1");
  assert(radio.rxDrops == 0);
  assert(Serial.output.find("DELIVERED attempts=1") != std::string::npos);
  puts("PASS: rajada do outro no nao ocupa FIFO nem perde CTS/ACK do jogador");
}
