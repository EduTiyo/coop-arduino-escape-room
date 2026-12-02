#include <Arduino.h>
#include <SPI.h>
#include <RF24.h>
#include "Protocol.h"
#include "ButtonInput.h"
#include "ButtonChallenge.h"
#include "PotentiometerInput.h"
#include "SafeLock.h"

/*
 * O mesmo sketch e gravado nas tres placas; NODE_ID escolhe o papel de cada uma.
 * O gateway liga o backend (USB/Serial) aos dois nos (radio).
 *
 * Troca normal, sempre iniciada por um no:
 *   no       -> gateway : RTS  (quero enviar este estado)
 *   gateway  -> no      : CTS  (pode enviar)
 *   no       -> gateway : DATA (estado dos botoes ou do cofre)
 *   gateway  -> no      : ACK  (recebi e processei o estado)
 *
 * CONFIG e ARM sao respostas especiais ao RTS: atualizam a partida ou liberam
 * os botoes depois das piscadas. Nesses casos, a troca normal e interrompida;
 * o no prepara uma nova atualizacao com o estado atualizado.
 *
 * A comunicacao e sequencial, com esperas limitadas. O radio nao usa ACK nem
 * reenvio automaticos: essas etapas ficam visiveis neste codigo para o trabalho.
 */
// Altere antes de gravar: 0 = gateway, 1 = botoes, 2 = cofre.
#ifndef NODE_ID
#define NODE_ID 1
#endif
static_assert(NODE_ID >= 0 && NODE_ID <= 2, "NODE_ID deve ser 0, 1 ou 2");

// As tres placas usam o mesmo canal. Os enderecos fisicos sao diferentes para
// que quadros do outro jogador nao ocupem a pequena fila de recepcao do radio.
// ADDRESS e o endereco RF; meuEnd e a identificacao logica dentro do pacote.
// No Nano: CE = D7, CSN = D8; SPI usa D11 (MOSI), D12 (MISO) e D13 (SCK).
RF24 radio(7, 8);
const uint8_t ADDRESS[3][6] = {"ESC00", "ESC01", "ESC02"};
constexpr uint8_t GATEWAY = 0;
// O backend escolhe ID, dificuldade e semente; o gateway os repassa aos nos.
// Dificuldade zero representa espera/partida parada. A semente permite gerar
// a mesma sequencia no firmware e no backend, sem transmitir todas as cores.
uint32_t partidaAtual = 0;
uint8_t dificuldadeAtual = 0;
uint16_t sementeAtual = 0;
bool configurado = false;
// Sinaliza que CONFIG/ARM mudou o contexto durante uma espera. envia() entao
// abandona a troca antiga, sem trata-la como mais um timeout de comunicacao.
bool recebeuConfig = false;
uint32_t ultimoEnvio = 0;
constexpr uint8_t POTENTIOMETER_PIN = A0;  // Cursor do potenciometro no no 2.
PotentiometerInput potentiometer;
SafeLock safeLock;
// A revisao muda quando o desafio muda. Guardamos a ultima enfileirada para
// detectar novidades; UINT32_MAX forca o primeiro envio apos configurar.
uint32_t lastQueuedSafeRevision = UINT32_MAX;
uint32_t lastPotSample = 0;

// Os snapshots compactam varios campos em um uint32_t. As mascaras abaixo
// apenas os traduzem para leitura humana; o formato e definido em SafeLock.h.
void logSafeSnapshot(uint32_t value) {
  const uint8_t status = (value >> 11) & 3;
  Serial.print(F("SAFE state="));
  if (status == SafeLock::OPEN) Serial.print(F("OPEN"));
  else if (status == SafeLock::PLAYING) Serial.print(F("PLAYING"));
  else Serial.print(F("WAIT_START"));
  Serial.print(F(" steps=")); Serial.print((value >> 8) & 7);
  Serial.print('/'); Serial.print(safeCount(dificuldadeAtual)); Serial.print(F(" position=")); Serial.print(value & 127);
  Serial.print(F(" errors=")); Serial.print((value >> 16) & 255);
  Serial.print(F(" last_error=")); Serial.println((value >> 24) & 3);
}

// IDs das cores: 1 amarelo, 2 vermelho, 3 verde, 4 azul, 5 preto.
// No jogo, value leva o snapshot completo, incluindo a ultima cor (nao apenas
// seu ID). Cada botao conecta o pino ao GND; INPUT_PULLUP deixa-o HIGH solto.
const uint8_t BUTTON_PINS[] = {A0, A1, A2, A3, A4};
DebouncedButton buttons[5];
ButtonChallenge buttonChallenge;
uint32_t lastQueuedButtonRevision = UINT32_MAX;

const __FlashStringHelper *colorName(uint32_t color) {
  switch (color) {
    case 1: return F("AMARELO");
    case 2: return F("VERMELHO");
    case 3: return F("VERDE");
    case 4: return F("AZUL");
    case 5: return F("PRETO");
    default: return F("DESCONHECIDO");
  }
}

// Le os campos definidos por buttonSnapshot(), em ButtonChallenge.h.
// SHOW = esperando apresentacao; INPUT = pode pressionar; DONE = cinco rodadas.
void logButtonSnapshot(uint32_t value) {
  Serial.print(F("BUTTONS rounds=")); Serial.print((value >> 8) & 7);
  Serial.print(F("/5 step=")); Serial.print((value >> 3) & 31);
  Serial.print('/'); Serial.print((value >> 24) & 31);
  Serial.print(F(" state="));
  if ((value >> 12) & 1) Serial.print(F("DONE"));
  else if ((value >> 13) & 1) Serial.print(F("SHOW"));
  else Serial.print(F("INPUT"));
  Serial.print(F(" errors=")); Serial.println((value >> 16) & 255);
}

// Debounce evita contar os varios contatos mecanicos de um unico clique.
// Cada bit de pressedMask representa uma nova borda de pressionamento:
// duas bordas na mesma leitura sao entregues juntas ao desafio como erro.
void readButtons() {
  const uint32_t now = millis();
  uint8_t pressedMask = 0;
  for (uint8_t i = 0; i < 5; ++i) {
    if (buttons[i].update(digitalRead(BUTTON_PINS[i]) == HIGH, now)) {
      pressedMask |= uint8_t(1U << i);
    }
  }
  if (pressedMask == 0) return;
  for (uint8_t i = 0; i < 5; ++i) {
    if (pressedMask & (1U << i)) {
      Serial.print(F("BUTTON_PRESSED color="));
      Serial.println(colorName(i + 1));
    }
  }
  // O log fisico funciona mesmo sem partida; a regra do jogo so roda ativa.
  if (!configurado || dificuldadeAtual == 0) {
    Serial.println(!configurado ? F("BUTTONS_WAIT_CONFIG: aguardando configuracao do gateway") :
                                 F("BUTTONS_WAIT_START: aguardando iniciar partida"));
    return;
  }
  if (buttonChallenge.pressMask(pressedMask)) {
    if ((pressedMask & (pressedMask - 1)) != 0) {
      Serial.println(F("BUTTONS_MULTIPLE: pressione uma cor por vez; progresso zerado"));
    }
    logButtonSnapshot(buttonSnapshot(buttonChallenge));
  } else Serial.println(buttonChallenge.done() ? F("BUTTON_IGNORED: desafio concluido") : F("BUTTONS_WAIT_SEQUENCE: aguarde as piscadas"));
}

// ---------------- PACOTE E ESTADO DA COMUNICACAO ----------------
// Formato fixo de 12 bytes, igual nas tres placas (controles em Protocol.h):
// [0] destino | [1] origem | [2] RTS/CTS/DATA/ACK/CONFIG/ARM | [3] numero
// [4..7] valor de 32 bits | [8..11] ID da partida de 32 bits.
// O numero e um byte e volta a zero depois de 255. Nas repeticoes, numero,
// valor e partida permanecem iguais para reconhecer a mesma mensagem.
// TIMEOUT e a espera do no por CTS/ACK. O gateway espera menos por DATA para
// nao prender o outro jogador por um segundo quando uma transmissao falha.
const unsigned long TIMEOUT = 1000;
const unsigned long TIMEOUT_DADOS = 150;
const byte TENTATIVAS = 3;
byte meuEnd = NODE_ID;
byte proximoID = 0;
// Uma unica mensagem fica pendente por no. Enquanto ela nao for confirmada,
// o desafio continua sendo lido; seu estado mais recente sera enviado depois.
// Nao e uma fila de todos os cliques: o que viaja e o progresso acumulado.
byte pacotePendente[TAMANHO_PACOTE] = {};
bool temPendente = false;
// Historico do ultimo DATA aceito por origem. Permite responder novamente ao
// ACK perdido sem aplicar o mesmo DATA duas vezes. E limpo a cada START/STOP.
bool jaRecebeu[3] = {};
byte ultimoID[3] = {};
uint32_t ultimoValor[3] = {};
// Falhas controladas para demonstrar recuperacao: cada flag descarta so uma
// ocorrencia do quadro correspondente, depois volta ao funcionamento normal.
bool dropNextAck = false;
bool dropNextData = false;
bool dropNextCts = false;
// ARM guarda a autorizacao do frontend para uma rodada e contador de erros
// especificos. Um comando atrasado nao deve liberar outra apresentacao.
bool armDisponivel = false;
byte armRodada = 0, armErros = 0;
// O gateway pode ouvir RTS do outro no enquanto espera DATA. Guarda o pedido
// mais recente de cada origem e alterna a prioridade no atendimento seguinte.
byte pedidosGuardados[3][TAMANHO_PACOTE] = {};
bool temPedidoGuardado[3] = {};
byte proximoNo = 1;
char comandoSerial[64] = {};
byte tamanhoComando = 0;

// memcpy copia os quatro bytes sem depender de alinhamento de ponteiros.
// Leitura/escrita usam a mesma ordem de bytes dos Nanos em toda a rede.
uint32_t lePartida(const byte *pacote) {
  uint32_t id;
  memcpy(&id, &pacote[8], sizeof(id));
  return id;
}
void colocaPartida(byte *pacote, uint32_t id) {
  memcpy(&pacote[8], &id, sizeof(id));
}
// CONFIG usa value = dificuldade nos bits 0..7 e semente nos bits 8..23.
// IDs repetidos/antigos sao ignorados para uma retransmissao nao reiniciar o
// desafio. Um ID novo invalida o pacote pendente e reinicia os estados locais.
void configuraPartida(uint32_t id, uint32_t valor) {
  if (configurado && id <= partidaAtual) return;
  partidaAtual = id;
  dificuldadeAtual = valor & 255;
  sementeAtual = (valor >> 8) & 65535;
  buttonChallenge.configure(dificuldadeAtual, sementeAtual);
  safeLock.configure(dificuldadeAtual, sementeAtual);
  for (byte i = 0; i < 5; ++i) buttons[i].begin(digitalRead(BUTTON_PINS[i]) == HIGH, millis());
  temPendente = false;
  configurado = true;
  recebeuConfig = true;
  lastQueuedButtonRevision = lastQueuedSafeRevision = UINT32_MAX;
  ultimoEnvio = 0;
  Serial.print(F("CONFIGURED game=")); Serial.print(id);
  Serial.print(F(" difficulty=")); Serial.println(dificuldadeAtual);
}
// Apenas o gateway le comandos do backend. Cada linha termina em '\n':
// START id dificuldade semente / STOP id / ARM id rodada erros / DROP tipo.
// START/STOP atualizam o gateway; cada no recebe CONFIG ao enviar seu RTS.
// A leitura usa um buffer fixo para poupar a RAM do Nano.
void leComandoSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') {
      if (tamanhoComando < sizeof(comandoSerial) - 1) comandoSerial[tamanhoComando++] = c;
      else tamanhoComando = 0;
      continue;
    }
    comandoSerial[tamanhoComando] = 0;
    unsigned long id = 0;
    unsigned int dificuldade = 0, semente = 0, rodada = 0, erros = 0;
    if (sscanf(comandoSerial, "START %lu %u %u", &id, &dificuldade, &semente) == 3 && id > 0 && dificuldade >= 1 && dificuldade <= 3) {
      partidaAtual = id; dificuldadeAtual = dificuldade; sementeAtual = semente; armDisponivel = false;
      memset(jaRecebeu, 0, sizeof(jaRecebeu));
      Serial.print(F("COMMAND START game=")); Serial.println(partidaAtual);
    } else if (sscanf(comandoSerial, "STOP %lu", &id) == 1 && id > 0) {
      partidaAtual = id; dificuldadeAtual = 0; sementeAtual = 0; armDisponivel = false;
      memset(jaRecebeu, 0, sizeof(jaRecebeu));
      Serial.print(F("COMMAND STOP game=")); Serial.println(partidaAtual);
    } else if (sscanf(comandoSerial, "ARM %lu %u %u", &id, &rodada, &erros) == 3 && id == partidaAtual && dificuldadeAtual > 0 && rodada < 5 && erros <= 255) {
      armDisponivel = true; armRodada = rodada; armErros = erros;
      Serial.println(F("COMMAND ARM"));
    } else if (strcmp(comandoSerial, "PING") == 0) Serial.println(F("READY gateway"));
    else if (strcmp(comandoSerial, "DROP ACK") == 0 || strcmp(comandoSerial, "a") == 0) { dropNextAck = true; Serial.println(F("FAULT armed=ACK")); }
    else if (strcmp(comandoSerial, "DROP DATA") == 0 || strcmp(comandoSerial, "d") == 0) { dropNextData = true; Serial.println(F("FAULT armed=DATA")); }
    else if (strcmp(comandoSerial, "DROP CTS") == 0) { dropNextCts = true; Serial.println(F("FAULT armed=CTS")); }
    else Serial.println(F("COMMAND ERROR"));
    tamanhoComando = 0;
  }
}

// Os desafios continuam sendo lidos enquanto esperamos o radio.
void atualizaEntradas();

uint32_t leValor(const byte *pacote) {
  uint32_t valor;
  memcpy(&valor, &pacote[4], sizeof(valor));
  return valor;
}

void colocaValor(byte *pacote, uint32_t valor) {
  memcpy(&pacote[4], &valor, sizeof(valor));
}

const __FlashStringHelper *nomeControle(byte controle) {
  switch (controle) {
    case RTS: return F("RTS");
    case CTS: return F("CTS");
    case DATA: return F("DATA");
    case ACK: return F("ACK");
    case CONFIG: return F("CONFIG");
    case ARM: return F("ARM");
    default: return F("INVALID");
  }
}

void printPacote(const __FlashStringHelper *sentido, const byte *pacote) {
  Serial.print(sentido);
  Serial.print(' '); Serial.print(nomeControle(pacote[2]));
  Serial.print(F(" src=")); Serial.print(pacote[1]);
  Serial.print(F(" dst=")); Serial.print(pacote[0]);
  Serial.print(F(" id=")); Serial.print(pacote[3]);
  Serial.print(F(" value=")); Serial.print(leValor(pacote));
  Serial.print(F(" game=")); Serial.println(lePartida(pacote));
}

// O nRF24 alterna entre ouvir e transmitir (nao faz os dois ao mesmo tempo).
// Preenche o cabecalho, escolhe o destino fisico e volta imediatamente a ouvir
// a resposta. Os outros campos do pacote sao mantidos entre RTS/DATA/reenvios.
void transmite(byte destino, byte *pacote, byte controle) {
  pacote[0] = destino;
  pacote[1] = meuEnd;
  pacote[2] = controle;
  radio.stopListening();
  radio.openWritingPipe(ADDRESS[destino]);
  // Com auto ACK desligado, write() nao confirma a entrega ao destinatario.
  const bool escrito = radio.write(pacote, TAMANHO_PACOTE);
  radio.startListening();
  printPacote(F("TX"), pacote);
  if (!escrito) Serial.println(F("Falha ao transmitir pelo radio"));
}

// Retira um quadro da fila do radio e valida os campos basicos. A verificacao
// de destinatario, tipo esperado e correlacao pertence a quem chamou a funcao.
// Por isso um log RX, sozinho, nao significa que a mensagem foi aceita.
bool lePacote(byte *pacote) {
  if (!radio.available()) return false;
  radio.read(pacote, TAMANHO_PACOTE);
  if (pacote[0] > 2 || pacote[1] > 2 || pacote[2] > ARM) return false;
  printPacote(F("RX"), pacote);
  return true;
}

// Espera mantendo a leitura das entradas, diferente de um delay longo.
// A subtracao de millis() tambem funciona quando o contador volta a zero.
void aguarda(unsigned long tempo) {
  const unsigned long inicio = millis();
  while (millis() - inicio < tempo) atualizaEntradas();
}

// Espera CTS ou ACK por ate TIMEOUT. So aceita uma resposta que corresponda
// a origem/destino, controle, numero, partida E valor do pacote enviado.
// Isso evita que uma resposta atrasada confirme outra mensagem.
bool esperaResposta(byte destino, const byte *enviado, byte controle) {
  byte recebido[TAMANHO_PACOTE];  // Nao sobrescreve a mensagem que sera repetida.
  const unsigned long inicio = millis();
  while (millis() - inicio < TIMEOUT) {
    atualizaEntradas();
    if (!lePacote(recebido)) continue;
    // ARM usa value = rodada nos bits 0..7 e erros nos bits 8..15.
    // arm() valida esses dois campos; em caso de sucesso, o snapshot SHOW
    // pendente e cancelado para publicar INPUT. ARM nao e ACK daquele DATA.
    if (NODE_ID == 1 && recebido[0] == meuEnd && recebido[1] == GATEWAY && recebido[2] == ARM && lePartida(recebido) == partidaAtual) {
      const uint32_t token = leValor(recebido);
      if (buttonChallenge.arm(token & 255, (token >> 8) & 255)) {
        temPendente = false; recebeuConfig = true;
        lastQueuedButtonRevision = UINT32_MAX;
      }
      return false;
    }
    // Uma configuracao pode chegar no lugar do CTS esperado, inclusive na
    // primeira conexao. O proximo envio passa a refletir a partida recebida.
    if (recebido[0] == meuEnd && recebido[1] == GATEWAY && recebido[2] == CONFIG) {
      const uint32_t valor = leValor(recebido);
      if ((valor & 255) <= 3 && (valor >> 24) == 0) configuraPartida(lePartida(recebido), valor);
      return false;
    }
    if (recebido[0] == meuEnd &&
        recebido[1] == destino && recebido[2] == controle &&
        recebido[3] == enviado[3] && lePartida(recebido) == lePartida(enviado) && leValor(recebido) == leValor(enviado)) {
      return true;
    }
  }
  return false;
}

// Fluxo do emissor, parecido com o exemplo da disciplina:
// RTS -> esperar CTS -> DATA -> esperar ACK. Se qualquer resposta faltar,
// recomeca desde RTS com a MESMA mensagem, por ate tres tentativas neste lote.
// So receber ACK correspondente faz esta funcao retornar true.
bool envia(byte destino, byte *pacote) {
  recebeuConfig = false;
  for (byte tentativa = 1; tentativa <= TENTATIVAS; tentativa++) {
    transmite(destino, pacote, RTS);
    if (esperaResposta(destino, pacote, CTS)) {
      delay(2);  // Tempo para o gateway voltar ao modo de recepcao.
      transmite(destino, pacote, DATA);
      if (esperaResposta(destino, pacote, ACK)) {
        Serial.print(F("DELIVERED attempts=")); Serial.println(tentativa);
        return true;
      }
      if (lePartida(pacote) != partidaAtual || recebeuConfig) return false;
      Serial.println(F("Timeout: ACK nao chegou"));
    } else {
      if (lePartida(pacote) != partidaAtual || recebeuConfig) return false;
      Serial.println(F("Timeout: CTS nao chegou"));
    }
    // Espera aleatoria reduz a chance de os dois nos colidirem repetidamente.
    // Nao elimina interferencia nem garante entrega se o enlace estiver ruim.
    if (tentativa < TENTATIVAS) aguarda(random(50, 201));
  }
  Serial.println(F("Pacote nao confirmado apos 3 tentativas"));
  return false;
}

// Pequena pausa para o emissor sair do modo TX antes de receber a confirmacao.
void enviaAck(byte destino, byte *pacote) {
  delay(2);
  transmite(destino, pacote, ACK);
}

// Publica um DATA novo para o backend. EVENT e a linha lida pelo servidor;
// APPLY e os logs dos desafios ajudam a acompanhar o teste no Monitor Serial.
void aplicaDados(byte origem, uint32_t valor) {
  Serial.print(F("EVENT node=")); Serial.print(origem);
  Serial.print(F(" game=")); Serial.print(partidaAtual);
  Serial.print(F(" value=")); Serial.println(valor);
  Serial.print(F("APPLY node=")); Serial.print(origem);
  Serial.print(F(" value=")); Serial.println(valor);
  if (origem == 1) {
    if ((valor & BUTTONS_TAG) == BUTTONS_TAG) logButtonSnapshot(valor);
    else { Serial.print(F("BUTTON color=")); Serial.println(colorName(valor)); }
  } else if (origem == 2) {
    if (valor & SAFE_TAG) logSafeSnapshot(valor);
    else { Serial.print(F("POT position=")); Serial.println(valor); }
  }
}

// Fluxo do receptor, executado apenas no gateway:
// obter RTS -> responder CTS -> esperar DATA correspondente -> aplicar -> ACK.
// CONFIG/ARM podem substituir CTS quando for preciso sincronizar o jogo.
// Nao ha reserva fisica do canal: o outro no ainda pode transmitir durante isso.
void recebe() {
  byte pedido[TAMANHO_PACOTE];
  bool encontrou = false;
  for (byte i = 0; i < 2; ++i) {
    const byte no = (proximoNo - 1 + i) % 2 + 1;
    if (temPedidoGuardado[no]) {
      memcpy(pedido, pedidosGuardados[no], TAMANHO_PACOTE);
      temPedidoGuardado[no] = false;
      encontrou = true;
      break;
    }
  }
  if (!encontrou && !lePacote(pedido)) return;
  if (pedido[0] != meuEnd || pedido[1] == GATEWAY || pedido[2] != RTS) return;
  const byte origem = pedido[1];
  proximoNo = origem == 1 ? 2 : 1;
  // value zero pede configuracao inicial; partida diferente indica que o no
  // ainda nao recebeu o START/STOP mais recente. CONFIG substitui o CTS.
  if (lePartida(pedido) != partidaAtual || leValor(pedido) == 0) {
    colocaPartida(pedido, partidaAtual);
    colocaValor(pedido, uint32_t(dificuldadeAtual) | (uint32_t(sementeAtual) << 8));
    delay(2);
    transmite(origem, pedido, CONFIG);
    return;
  }
  // Libera os botoes somente se o frontend terminou as piscadas da mesma
  // rodada/tentativa. O token fica disponivel: se ARM se perder, outro RTS
  // ainda em SHOW pode solicita-lo de novo; depois de INPUT nao corresponde.
  const uint32_t snapshot = leValor(pedido);
  if (origem == 1 && armDisponivel && (snapshot & BUTTONS_TAG) == BUTTONS_TAG &&
      ((snapshot >> 13) & 1) && ((snapshot >> 8) & 7) == armRodada && ((snapshot >> 16) & 255) == armErros) {
    colocaValor(pedido, uint32_t(armRodada) | (uint32_t(armErros) << 8));
    delay(2); transmite(origem, pedido, ARM); return;
  }
  if (dropNextCts) { dropNextCts = false; Serial.println(F("TEST: CTS descartado")); return; }
  const byte id = pedido[3];
  const uint32_t valor = leValor(pedido);
  delay(2);
  transmite(origem, pedido, CTS);

  byte dados[TAMANHO_PACOTE];
  const unsigned long inicio = millis();
  while (millis() - inicio < TIMEOUT_DADOS) {
    if (!lePacote(dados)) continue;
    // Nao descarte o RTS do outro jogador enquanto aguarda este DATA.
    if (dados[0] == meuEnd && dados[1] != GATEWAY && dados[1] != origem && dados[2] == RTS) {
      memcpy(pedidosGuardados[dados[1]], dados, TAMANHO_PACOTE);
      temPedidoGuardado[dados[1]] = true;
      continue;
    }
    if (dados[0] != meuEnd || dados[1] != origem || dados[2] != DATA ||
        dados[3] != id || lePartida(dados) != partidaAtual || leValor(dados) != valor) continue;
    if (dropNextData) {
      dropNextData = false;
      Serial.println(F("TEST: DATA descartado"));
      return;
    }
    // Se o ACK anterior se perdeu, este DATA pode ja ter sido aplicado.
    // Confirmamos de novo, mas nao emitimos outro EVENT para o backend.
    if (jaRecebeu[origem] && ultimoID[origem] == id && ultimoValor[origem] == valor) {
      Serial.println(F("DUPLICATE: confirmado sem aplicar novamente"));
    } else {
      jaRecebeu[origem] = true;
      ultimoID[origem] = id;
      ultimoValor[origem] = valor;
      aplicaDados(origem, valor);
    }
    if (dropNextAck) {
      dropNextAck = false;
      Serial.println(F("TEST: ACK descartado"));
    } else enviaAck(origem, dados);
    return;
  }
  Serial.println(F("Timeout: DATA nao chegou"));
}

// ---------------- ENTRADAS E ENVIO DO JOGO ----------------
// Botoes usam debounce; potenciometro e amostrado a cada 10 ms e filtrado
// pela classe de entrada. As regras locais atualizam revisoes dos snapshots.
void atualizaEntradas() {
  if (NODE_ID == 1) readButtons();
  if (NODE_ID == 2 && uint32_t(millis() - lastPotSample) >= 10) {
    lastPotSample = millis();
    potentiometer.sample(analogRead(POTENTIOMETER_PIN));
    if (dificuldadeAtual > 0) safeLock.update(potentiometer.position(), lastPotSample);
  }
}

// Monta um snapshot quando o desafio muda ou como sinal de vida a cada 1 s.
// O ID so avanca ao criar um pacote, nunca ao retransmiti-lo. Sem CONFIG,
// envia value zero para pedir ao gateway os parametros atuais da partida.
void enviaAtualizacao() {
  if (!temPendente) {
    bool mudou = false;
    uint32_t valor = 0;
    if (NODE_ID == 1) {
      mudou = lastQueuedButtonRevision != buttonChallenge.revision() || uint32_t(millis() - ultimoEnvio) >= 1000;
      valor = buttonSnapshot(buttonChallenge);
    } else if (NODE_ID == 2) {
      uint8_t posicao = 0;
      const bool mudouPosicao = potentiometer.take(millis(), posicao);
      mudou = mudouPosicao || lastQueuedSafeRevision != safeLock.revision() || uint32_t(millis() - ultimoEnvio) >= 1000;
      valor = safeSnapshot(potentiometer.position(), safeLock);
    }
    if (!configurado) { mudou = true; valor = 0; }
    if (!mudou) return;
    colocaPartida(pacotePendente, partidaAtual);
    pacotePendente[3] = ++proximoID;
    colocaValor(pacotePendente, valor);
    if (NODE_ID == 1) lastQueuedButtonRevision = buttonChallenge.revision();
    if (NODE_ID == 2) {
      lastQueuedSafeRevision = safeLock.revision();
      logSafeSnapshot(valor);
    }
    temPendente = true;
  }
  // Se o lote falhar, mantem a mensagem para o proximo loop. CONFIG/ARM podem
  // cancela-la durante envia(); nesse caso, nao reenvia o estado ultrapassado.
  if (envia(GATEWAY, pacotePendente)) {
    temPendente = false;
    ultimoEnvio = millis();
  } else if (temPendente) {
    // Guarda a mesma mensagem para tentar novamente, sem precisar enviar 'r'.
    Serial.println(F("Nova tentativa em 1 segundo"));
    aguarda(1000);
  }
}

void setup() {
  Serial.begin(115200);
  if (NODE_ID == 1) {
    for (uint8_t i = 0; i < 5; ++i) {
      pinMode(BUTTON_PINS[i], INPUT_PULLUP);
      buttons[i].begin(digitalRead(BUTTON_PINS[i]) == HIGH, millis());
    }
    Serial.println(F("BUTTONS: A0=AMARELO A1=VERMELHO A2=VERDE A3=AZUL A4=PRETO; GND/PULLUP"));
    Serial.println(F("BUTTONS: aguardando configuracao da partida pelo backend"));
  } else if (NODE_ID == 2) {
    pinMode(POTENTIOMETER_PIN, INPUT);
    potentiometer.begin(analogRead(POTENTIOMETER_PIN));
    Serial.println(F("POT: cursor=A0 extremos=GND/5V escala=0..100"));
    Serial.println(F("SAFE: aguardando configuracao da partida pelo backend"));
  }
  // A6 livre fornece variacao para a espera aleatoria entre tentativas.
  uint32_t seed = micros() + NODE_ID;
  for (uint8_t i = 0; i < 16; ++i) seed = seed * 33UL + analogRead(A6);
  randomSeed(seed);
  Serial.print(F("BOOT node=")); Serial.println(NODE_ID);
  if (!radio.begin()) {
    Serial.println(F("ERRO: radio nao responde. Verifique alimentacao/SPI/CE/CSN."));
    while (true) delay(1000);
  }
  // ACK e repeticoes sao feitos acima, no protocolo do trabalho. O CRC16 do
  // radio continua ativo para rejeitar quadros corrompidos; um quadro perdido
  // resulta em timeout/reenvio, sem precisar implementar CRC manualmente.
  radio.setAutoAck(false);
  radio.setRetries(0, 0);
  radio.setCRCLength(RF24_CRC_16);
  // Todos precisam usar o mesmo canal, taxa, CRC e tamanho de payload.
  radio.setPALevel(RF24_PA_LOW);
  radio.setChannel(76);
  if (!radio.setDataRate(RF24_250KBPS)) {
    Serial.println(F("ERRO: radio nao suporta 250 kbps; confira se e nRF24L01+."));
    while (true) delay(1000);
  }
  radio.disableDynamicPayloads();
  radio.setPayloadSize(TAMANHO_PACOTE);
  radio.openWritingPipe(ADDRESS[GATEWAY]);
  radio.openReadingPipe(1, ADDRESS[meuEnd]);
  radio.startListening();
  Serial.println(F("READY: rede=separada botoes=5rodadas pacote=12 canal=76 taxa=250kbps CRC16 autoAck=off CE=7 CSN=8"));
  if (NODE_ID == GATEWAY) Serial.println(F("Comandos: START id dificuldade semente; STOP id; DROP CTS/DATA/ACK"));
  else Serial.println(F("Comunicacao simples: 3 tentativas; se falhar, repete apos 1 segundo"));
}

// Gateway: recebe comandos USB e atende pedidos RF.
// Nos: leem o hardware e enviam estados ao gateway. Durante as esperas de
// comunicacao, atualizaEntradas() continua sendo chamada para ler os controles.
void loop() {
  if (NODE_ID == GATEWAY) {
    leComandoSerial();
    recebe();
  } else {
    atualizaEntradas();
    enviaAtualizacao();
  }
}
