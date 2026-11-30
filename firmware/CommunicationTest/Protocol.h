#pragma once

#include <Arduino.h>
#include <string.h>

#define DATA 0
#define ACK 1
#define RTS 2
#define CTS 3

// Destino, origem, controle, identificador e 4 bytes de dados.
#define TAMANHO_PACOTE 8
