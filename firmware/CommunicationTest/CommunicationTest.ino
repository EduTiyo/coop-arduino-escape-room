#include <Arduino.h>
#include <SPI.h>
#include <RF24.h>
#include "Protocol.h"
#include "ButtonInput.h"
#include "ButtonChallenge.h"
#include "PotentiometerInput.h"
#include "SafeLock.h"

// placa: 0 = gateway, 1 = botoes, 2 = cofre.
#ifndef NODE_ID
#define NODE_ID 1
#endif
static_assert(NODE_ID >= 0 && NODE_ID <= 2, "NODE_ID deve ser 0, 1 ou 2");

// Mesmo canal, mas cada placa recebe apenas quadros destinados a ela.
RF24 radio(7, 8);
const uint8_t ADDRESS[3][6] = {"ESC00", "ESC01", "ESC02"};
constexpr uint8_t GATEWAY = 0;
uint32_t partidaAtual = 0;
uint8_t dificuldadeAtual = 0;
uint16_t sementeAtual = 0;
bool configurado = false;
bool recebeuConfig = false;
uint32_t ultimoEnvio = 0;
constexpr uint8_t POTENTIOMETER_PIN = A0;  // Cursor do potenciometro no no 2.
PotentiometerInput potentiometer;
SafeLock safeLock;
uint32_t lastQueuedSafeRevision = UINT32_MAX;
uint32_t lastPotSample = 0;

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

// IDs das cores transmitidos em value: 1 amarelo, 2 vermelho, 3 verde,
// 4 azul, 5 preto. Cada botao conecta seu pino ao GND ao pressionar.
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

// pacote[0] = destino; pacote[1] = origem; pacote[2] = DATA/ACK/RTS/CTS;
// pacote[3] = numero; [4..7] = valor; [8..11] = identificador da partida.
const unsigned long TIMEOUT = 1000;
const unsigned long TIMEOUT_DADOS = 150;
const byte TENTATIVAS = 3;
byte meuEnd = NODE_ID;
byte proximoID = 0;
byte pacotePendente[TAMANHO_PACOTE] = {};
bool temPendente = false;
bool jaRecebeu[3] = {};
byte ultimoID[3] = {};
uint32_t ultimoValor[3] = {};
bool dropNextAck = false;
bool dropNextData = false;
bool dropNextCts = false;
bool armDisponivel = false;
byte armRodada = 0, armErros = 0;
byte pedidosGuardados[3][TAMANHO_PACOTE] = {};
bool temPedidoGuardado[3] = {};
byte proximoNo = 1;
char comandoSerial[64] = {};
byte tamanhoComando = 0;

uint32_t lePartida(const byte *pacote) {
  uint32_t id;
  memcpy(&id, &pacote[8], sizeof(id));
  return id;
}
void colocaPartida(byte *pacote, uint32_t id) {
  memcpy(&pacote[8], &id, sizeof(id));
}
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

bool lePacote(byte *pacote) {
  if (!radio.available()) return false;
  radio.read(pacote, TAMANHO_PACOTE);
  if (pacote[0] > 2 || pacote[1] > 2 || pacote[2] > ARM) return false;
  printPacote(F("RX"), pacote);
  return true;
}

void aguarda(unsigned long tempo) {
  const unsigned long inicio = millis();
  while (millis() - inicio < tempo) atualizaEntradas();
}

bool esperaResposta(byte destino, const byte *enviado, byte controle) {
  byte recebido[TAMANHO_PACOTE];  // Nao sobrescreve a mensagem que sera repetida.
  const unsigned long inicio = millis();
  while (millis() - inicio < TIMEOUT) {
    atualizaEntradas();
    if (!lePacote(recebido)) continue;
    if (NODE_ID == 1 && recebido[0] == meuEnd && recebido[1] == GATEWAY && recebido[2] == ARM && lePartida(recebido) == partidaAtual) {
      const uint32_t token = leValor(recebido);
      if (buttonChallenge.arm(token & 255, (token >> 8) & 255)) {
        temPendente = false; recebeuConfig = true;
        lastQueuedButtonRevision = UINT32_MAX;
      }
      return false;
    }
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
    // Os dois nos esperam tempos diferentes antes de tentar de novo.
    if (tentativa < TENTATIVAS) aguarda(random(50, 201));
  }
  Serial.println(F("Pacote nao confirmado apos 3 tentativas"));
  return false;
}

void enviaAck(byte destino, byte *pacote) {
  delay(2);
  transmite(destino, pacote, ACK);
}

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

// So o gateway executa recebe(). Ele atende um no de cada vez.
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
  if (lePartida(pedido) != partidaAtual || leValor(pedido) == 0) {
    colocaPartida(pedido, partidaAtual);
    colocaValor(pedido, uint32_t(dificuldadeAtual) | (uint32_t(sementeAtual) << 8));
    delay(2);
    transmite(origem, pedido, CONFIG);
    return;
  }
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
void atualizaEntradas() {
  if (NODE_ID == 1) readButtons();
  if (NODE_ID == 2 && uint32_t(millis() - lastPotSample) >= 10) {
    lastPotSample = millis();
    potentiometer.sample(analogRead(POTENTIOMETER_PIN));
    if (dificuldadeAtual > 0) safeLock.update(potentiometer.position(), lastPotSample);
  }
}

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
  radio.setAutoAck(false);
  radio.setRetries(0, 0);
  radio.setCRCLength(RF24_CRC_16);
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

void loop() {
  if (NODE_ID == GATEWAY) {
    leComandoSerial();
    recebe();
  } else {
    atualizaEntradas();
    enviaAtualizacao();
  }
}
