// Executa as funcoes reais do sketch com um radio simulado. Compile uma vez
// com -DNODE_ID=0 (gateway) e outra com -DNODE_ID=1 (emissor).
#include "../firmware/CommunicationTest/CommunicationTest.ino"
#include <assert.h>
#include <stdio.h>

static TestFrame frame(byte destination, byte source, byte control, byte id, uint32_t value) {
  TestFrame packet = {destination, source, control, id, 0, 0, 0, 0};
  colocaValor(packet.data(), value);
  return packet;
}

static void resetRadio() {
  radio.incoming.clear();
  radio.outgoing.clear();
  radio.onWrite = nullptr;
  radio.listening = true;
  Serial.output.clear();
}

int main() {
#if NODE_ID == 0
  // Um ACK perdido nao pode aplicar o mesmo DATA duas vezes.
  dropNextAck = true;
  radio.incoming.push_back(frame(0, 1, RTS, 7, 123));
  radio.incoming.push_back(frame(0, 1, DATA, 7, 123));
  recebe();
  assert(jaRecebeu[1] && ultimoID[1] == 7 && ultimoValor[1] == 123);
  assert(radio.outgoing.size() == 1 && radio.outgoing[0][2] == CTS);
  assert(Serial.output.find("APPLY node=1") != std::string::npos);
  resetRadio();
  radio.incoming.push_back(frame(0, 1, RTS, 7, 123));
  radio.incoming.push_back(frame(0, 1, DATA, 7, 123));
  recebe();
  assert(radio.outgoing.size() == 2 && radio.outgoing[1][2] == ACK);
  assert(Serial.output.find("DUPLICATE") != std::string::npos);
  assert(Serial.output.find("APPLY") == std::string::npos);

  // DATA descartado nao e aplicado; outra tentativa com o mesmo ID e aceita.
  resetRadio();
  dropNextData = true;
  radio.incoming.push_back(frame(0, 2, RTS, 8, 321));
  radio.incoming.push_back(frame(0, 2, DATA, 8, 321));
  recebe();
  assert(!jaRecebeu[2] && radio.outgoing.size() == 1);
  resetRadio();
  radio.incoming.push_back(frame(0, 2, RTS, 8, 321));
  radio.incoming.push_back(frame(0, 1, DATA, 8, 321)); // outro no nao usa a concessao
  radio.incoming.push_back(frame(0, 2, DATA, 9, 321)); // ID errado
  radio.incoming.push_back(frame(0, 2, DATA, 8, 999)); // dados errados
  radio.incoming.push_back(frame(0, 2, DATA, 8, 321));
  recebe();
  assert(ultimoID[2] == 8 && ultimoValor[2] == 321);
  assert(radio.outgoing.size() == 2 && radio.outgoing[1][2] == ACK);

  // DATA sem RTS nao recebe ACK; identificador pode dar a volta em 255.
  resetRadio();
  radio.incoming.push_back(frame(0, 1, DATA, 9, 777));
  recebe();
  assert(radio.outgoing.empty());
  for (byte id : {byte(255), byte(0)}) {
    radio.incoming.push_back(frame(0, 1, RTS, id, 456));
    radio.incoming.push_back(frame(0, 1, DATA, id, 456));
    recebe();
    assert(ultimoID[1] == id && ultimoValor[1] == 456);
  }
  puts("PASS gateway: RTS/CTS/DATA/ACK, DATA e ACK perdidos, deduplicacao, correlacao e rollover");
  resetRadio();
  Serial.input = "START 42 2 1234\n";
  leComandoSerial();
  assert(partidaAtual == 42 && dificuldadeAtual == 2 && sementeAtual == 1234);
  radio.incoming.push_back(frame(0, 1, RTS, 10, 123));
  recebe();
  assert(radio.outgoing.size() == 1 && radio.outgoing[0][2] == CONFIG);
  assert(lePartida(radio.outgoing[0].data()) == 42);
  resetRadio();
  radio.incoming.push_back(frame(0, 1, DATA, 10, 123)); // partida antiga
  recebe();
  assert(Serial.output.find("EVENT") == std::string::npos);
  TestFrame request = frame(0, 1, RTS, 11, 123);
  TestFrame data = frame(0, 1, DATA, 11, 123);
  colocaPartida(request.data(), 42);
  colocaPartida(data.data(), 42);
  radio.incoming.push_back(request);
  radio.incoming.push_back(data);
  recebe();
  assert(Serial.output.find("EVENT node=1 game=42") != std::string::npos);
  puts("PASS gateway: START, CONFIG e isolamento de partidas");
  resetRadio();
  buttonChallenge.configure(2, 1234);
  Serial.input = "ARM 42 0 0\n";
  leComandoSerial();
  TestFrame showRequest = frame(0, 1, RTS, 12, buttonSnapshot(buttonChallenge));
  colocaPartida(showRequest.data(), 42);
  radio.incoming.push_back(showRequest);
  recebe();
  assert(radio.outgoing.size() == 1 && radio.outgoing[0][2] == ARM);
  assert(lePartida(radio.outgoing[0].data()) == 42 && leValor(radio.outgoing[0].data()) == 0);
  resetRadio();
  buttonChallenge.arm(0, 0);
  buttonChallenge.press(buttonChallenge.expectedColor() % 5 + 1); // erro invalida ARM anterior
  TestFrame afterError = frame(0, 1, RTS, 13, buttonSnapshot(buttonChallenge));
  colocaPartida(afterError.data(), 42);
  TestFrame afterErrorData = afterError; afterErrorData[2] = DATA;
  radio.incoming.push_back(afterError); radio.incoming.push_back(afterErrorData);
  recebe();
  assert(radio.outgoing[0][2] == CTS); // nao libera uma apresentacao nova com token velho
  puts("PASS gateway: ARM de rodada atual e rejeicao de ARM anterior ao erro");
#else
  byte packet[TAMANHO_PACOTE] = {0, 1, RTS, 10, 0, 0, 0, 0};
  colocaValor(packet, 123);
  int dataCount = 0;
  radio.onWrite = [&](TestFrame sent) {
    if (sent[2] == RTS) radio.incoming.push_back(frame(1, 0, CTS, 10, 123));
    if (sent[2] == DATA && ++dataCount > 1) {
      radio.incoming.push_back(frame(1, 0, ACK, 11, 123)); // ACK atrasado
      radio.incoming.push_back(frame(1, 0, ACK, 10, 999)); // valor errado
      radio.incoming.push_back(frame(1, 2, ACK, 10, 123)); // origem errada
      radio.incoming.push_back(frame(1, 0, ACK, 10, 123));
    }
  };
  assert(envia(0, packet));
  assert(radio.outgoing.size() == 4 && dataCount == 2);
  for (const TestFrame &sent : radio.outgoing) {
    assert(sent[3] == 10 && leValor(sent.data()) == 123);
  }
  assert(radio.listening);
  resetRadio();
  assert(!envia(0, packet));  // sem CTS, encerra apos tres tentativas
  assert(radio.outgoing.size() == TENTATIVAS && radio.listening);
  for (const TestFrame &sent : radio.outgoing) assert(sent[2] == RTS);

  // A integracao preserva a mensagem quando o gateway fica indisponivel e
  // envia a conclusao mais recente depois de confirmar a mensagem pendente.
  resetRadio();
  configurado = true;
  buttonChallenge.arm(0, 0);
  assert(buttonChallenge.press(1));
  enviaAtualizacao();
  assert(temPendente);
  const byte pendingID = pacotePendente[3];
  const uint32_t pendingValue = leValor(pacotePendente);
  assert(((pendingValue >> 3) & 31) == 1);
  while (!buttonChallenge.done()) {
    if (!buttonChallenge.inputEnabled()) buttonChallenge.arm(buttonChallenge.rounds(), buttonChallenge.errors());
    buttonChallenge.press(buttonChallenge.expectedColor());
  }
  resetRadio();
  radio.onWrite = [&](TestFrame sent) {
    const byte responseType = sent[2] == RTS ? CTS : ACK;
    radio.incoming.push_back(frame(1, 0, responseType, sent[3], leValor(sent.data())));
  };
  enviaAtualizacao();
  assert(!temPendente && radio.outgoing.size() == 2);
  assert(radio.outgoing[0][3] == pendingID);
  assert(leValor(radio.outgoing[0].data()) == pendingValue);
  enviaAtualizacao();
  assert(!temPendente && radio.outgoing.size() == 4);
  assert(radio.outgoing[2][3] != pendingID);
  assert(((leValor(radio.outgoing[2].data()) >> 12) & 1) == 1);
  puts("PASS emissor: perda de ACK, repeticao imutavel, ACK incorreto e timeout limitado");
  puts("PASS integracao: retentativa automatica preserva mensagem e depois entrega DONE");
  resetRadio();
  TestFrame config = frame(1, 0, CONFIG, 1, 2 | (1234UL << 8));
  colocaPartida(config.data(), 44);
  radio.incoming.push_back(config);
  assert(!envia(0, packet));
  assert(partidaAtual == 44 && dificuldadeAtual == 2 && !temPendente);
  assert(buttonChallenge.length() == 8 && buttonChallenge.completed() == 0);
  buttonChallenge.arm(0, 0);
  buttonChallenge.press(buttonChallenge.expectedColor());
  configuraPartida(44, 2 | (1234UL << 8)); // comando repetido nao reinicia
  configuraPartida(43, 2 | (1234UL << 8)); // configuracao antiga e ignorada
  assert(buttonChallenge.completed() == 1 && partidaAtual == 44);
  puts("PASS no: CONFIG cancela envio antigo; configuracao repetida e idempotente");
  resetRadio();
  buttonChallenge.configure(2, 1234);
  TestFrame arm = frame(1, 0, ARM, 1, 0);
  colocaPartida(arm.data(), 44); colocaPartida(packet, 44);
  radio.incoming.push_back(arm); temPendente = true;
  assert(!envia(0, packet));
  assert(buttonChallenge.inputEnabled() && !temPendente);
  puts("PASS no: ARM libera entrada e cancela snapshot antigo de apresentacao");
#endif
}
