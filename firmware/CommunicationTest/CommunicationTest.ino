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
#define NODE_ID 0
#endif
static_assert(NODE_ID >= 0 && NODE_ID <= 2, "NODE_ID deve ser 0, 1 ou 2");

// Um endereco fisico compartilhado; origem/destino ficam no pacote.
RF24 radio(7, 8);
const uint8_t ADDRESS[6] = "ESC01";
constexpr uint8_t GATEWAY = 0;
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
  Serial.print(F("/3 position=")); Serial.print(value & 127);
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
  const uint8_t completed = (value >> 8) & 7;
  const bool done = (value >> 11) & 1;
  Serial.print(F("BUTTONS state="));
  Serial.print(done ? F("DONE") : F("PLAYING"));
  Serial.print(F(" steps=")); Serial.print(completed);
  Serial.print('/'); Serial.print((value >> 24) & 15);
  Serial.print(F(" last="));
  if ((value & 7) == 0) Serial.print(F("NONE"));
  else Serial.print(colorName(value & 7));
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
  if (buttonChallenge.pressMask(pressedMask)) {
    if ((pressedMask & (pressedMask - 1)) != 0) {
      Serial.println(F("BUTTONS_MULTIPLE: pressione uma cor por vez; progresso zerado"));
    } else {
      Serial.print(F("BUTTON_PRESSED color="));
      Serial.println(colorName(buttonChallenge.lastColor()));
    }
    logButtonSnapshot(buttonSnapshot(buttonChallenge));
  } else Serial.println(F("BUTTON_IGNORED: desafio concluido"));
}

// pacote[0] = destino; pacote[1] = origem; pacote[2] = DATA/ACK/RTS/CTS;
// pacote[3] = numero da mensagem; pacote[4..7] = valor do jogo (4 bytes).
const unsigned long TIMEOUT = 1000;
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
    default: return F("INVALID");
  }
}

void printPacote(const __FlashStringHelper *sentido, const byte *pacote) {
  Serial.print(sentido);
  Serial.print(' '); Serial.print(nomeControle(pacote[2]));
  Serial.print(F(" src=")); Serial.print(pacote[1]);
  Serial.print(F(" dst=")); Serial.print(pacote[0]);
  Serial.print(F(" id=")); Serial.print(pacote[3]);
  Serial.print(F(" value=")); Serial.println(leValor(pacote));
}

void transmite(byte destino, byte *pacote, byte controle) {
  pacote[0] = destino;
  pacote[1] = meuEnd;
  pacote[2] = controle;
  radio.stopListening();
  // Com auto ACK desligado, write() nao confirma a entrega ao destinatario.
  const bool escrito = radio.write(pacote, TAMANHO_PACOTE);
  radio.startListening();
  printPacote(F("TX"), pacote);
  if (!escrito) Serial.println(F("Falha ao transmitir pelo radio"));
}

bool lePacote(byte *pacote) {
  if (!radio.available()) return false;
  radio.read(pacote, TAMANHO_PACOTE);
  if (pacote[0] > 2 || pacote[1] > 2 || pacote[2] > CTS) return false;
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
    if (lePacote(recebido) && recebido[0] == meuEnd &&
        recebido[1] == destino && recebido[2] == controle &&
        recebido[3] == enviado[3] && leValor(recebido) == leValor(enviado)) {
      return true;
    }
  }
  return false;
}

bool envia(byte destino, byte *pacote) {
  for (byte tentativa = 1; tentativa <= TENTATIVAS; tentativa++) {
    transmite(destino, pacote, RTS);
    if (esperaResposta(destino, pacote, CTS)) {
      delay(2);  // Tempo para o gateway voltar ao modo de recepcao.
      transmite(destino, pacote, DATA);
      if (esperaResposta(destino, pacote, ACK)) {
        Serial.print(F("DELIVERED attempts=")); Serial.println(tentativa);
        return true;
      }
      Serial.println(F("Timeout: ACK nao chegou"));
    } else {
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
  Serial.print(F("APPLY node=")); Serial.print(origem);
  Serial.print(F(" value=")); Serial.println(valor);
  if (origem == 1) {
    if (valor & BUTTONS_TAG) logButtonSnapshot(valor);
    else { Serial.print(F("BUTTON color=")); Serial.println(colorName(valor)); }
  } else if (origem == 2) {
    if (valor & SAFE_TAG) logSafeSnapshot(valor);
    else { Serial.print(F("POT position=")); Serial.println(valor); }
  }
}

// So o gateway executa recebe(). Ele atende um no de cada vez.
void recebe() {
  byte pedido[TAMANHO_PACOTE];
  if (!lePacote(pedido)) return;
  if (pedido[0] != meuEnd || pedido[1] == GATEWAY || pedido[2] != RTS) return;
  const byte origem = pedido[1];
  const byte id = pedido[3];
  const uint32_t valor = leValor(pedido);
  delay(2);
  transmite(origem, pedido, CTS);

  byte dados[TAMANHO_PACOTE];
  const unsigned long inicio = millis();
  while (millis() - inicio < TIMEOUT) {
    if (!lePacote(dados)) continue;
    if (dados[0] != meuEnd || dados[1] != origem || dados[2] != DATA ||
        dados[3] != id || leValor(dados) != valor) continue;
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
    safeLock.update(potentiometer.position(), lastPotSample);
  }
}

void enviaAtualizacao() {
  if (!temPendente) {
    bool mudou = false;
    uint32_t valor = 0;
    if (NODE_ID == 1) {
      mudou = lastQueuedButtonRevision != buttonChallenge.revision();
      valor = buttonSnapshot(buttonChallenge);
    } else if (NODE_ID == 2) {
      uint8_t posicao = 0;
      const bool mudouPosicao = potentiometer.take(millis(), posicao);
      mudou = mudouPosicao || lastQueuedSafeRevision != safeLock.revision();
      valor = safeSnapshot(potentiometer.position(), safeLock);
    }
    if (!mudou) return;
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
  } else {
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
    Serial.println(F("BUTTONS DEMO: AMARELO -> VERMELHO -> VERDE -> AZUL -> PRETO; erro zera; DONE permanece ate RESET"));
  } else if (NODE_ID == 2) {
    pinMode(POTENTIOMETER_PIN, INPUT);
    potentiometer.begin(analogRead(POTENTIOMETER_PIN));
    Serial.println(F("POT: cursor=A0 extremos=GND/5V escala=0..100"));
    Serial.println(F("SAFE DEMO: segure 0..10 por 400ms; suba 70, desca 25, suba 55; tolerancia +/-3; segure cada alvo 400ms"));
  }
  // A6 deve estar livre neste teste. Nonce aleatorio de demonstracao;
  // nao e uma identidade persistente nem uma garantia contra repeticao.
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
  radio.openWritingPipe(ADDRESS);
  radio.openReadingPipe(1, ADDRESS);
  radio.startListening();
  Serial.println(F("READY: simples pacote=8 canal=76 taxa=250kbps CRC16 autoAck=off CE=7 CSN=8"));
  if (NODE_ID == GATEWAY) Serial.println(F("Comandos: a descarta proximo ACK; d descarta proximo DATA"));
  else Serial.println(F("Comunicacao simples: 3 tentativas; se falhar, repete apos 1 segundo"));
}

void loop() {
  if (NODE_ID == GATEWAY) {
    if (Serial.available()) {
      const char comando = Serial.read();
      if (comando == 'a') { dropNextAck = true; Serial.println(F("ARMED: descartar ACK")); }
      if (comando == 'd') { dropNextData = true; Serial.println(F("ARMED: descartar DATA")); }
    }
    recebe();
  } else {
    atualizaEntradas();
    enviaAtualizacao();
  }
}
