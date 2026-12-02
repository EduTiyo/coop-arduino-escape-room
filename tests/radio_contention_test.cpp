// Reproduz o padrao do arquivo de evidencia: RTS do no 1 chega enquanto
// o gateway aguarda DATA do no 2. O pedido nao pode desaparecer.
#define NODE_ID 0
#include "../firmware/CommunicationTest/CommunicationTest.ino"
#include <assert.h>
#include <stdio.h>

static TestFrame packet(byte source, byte type, byte id, uint32_t value) {
  TestFrame p = {};
  p[0] = 0; p[1] = source; p[2] = type; p[3] = id;
  colocaValor(p.data(), value); colocaPartida(p.data(), 6);
  return p;
}
int main() {
  partidaAtual = 6;
  bool injected = false;
  radio.incoming.push_back(packet(2, RTS, 160, 2165309442UL));
  radio.onWrite = [&](TestFrame sent) {
    if (sent[2] == CTS && sent[0] == 2) {
      // O FIFO real pode conter o pedido do outro no antes do DATA esperado.
      radio.incoming.push_back(packet(1, RTS, 11, 1157627904UL));
      radio.incoming.push_back(packet(2, DATA, 160, 2165309442UL));
      injected = true;
    }
    if (sent[2] == CTS && sent[0] == 1) radio.incoming.push_back(packet(1, DATA, 11, 1157627904UL));
  };
  recebe();
  recebe();
  assert(injected && jaRecebeu[2]);
  assert(jaRecebeu[1] && "RTS do no 1 foi descartado durante a troca do no 2");
  // Se um DATA nao vier, o outro jogador nao pode ficar bloqueado por 1 s.
  memset(jaRecebeu, 0, sizeof(jaRecebeu));
  memset(temPedidoGuardado, 0, sizeof(temPedidoGuardado));
  radio.incoming.clear();
  radio.incoming.push_back(packet(2, RTS, 161, 2165309442UL));
  radio.onWrite = [&](TestFrame sent) {
    if (sent[2] == CTS && sent[0] == 2) radio.incoming.push_back(packet(1, RTS, 12, 1157627904UL));
    if (sent[2] == CTS && sent[0] == 1) radio.incoming.push_back(packet(1, DATA, 12, 1157627904UL));
  };
  const uint32_t start = fakeTime;
  recebe();
  recebe();
  assert(jaRecebeu[1]);
  assert(fakeTime - start < 250 && "DATA ausente bloqueou o outro jogador por tempo demais");
  puts("PASS: os dois nos sao atendidos quando RTS chega durante DATA do outro");
}
