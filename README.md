# Protocolo de Fuga — escape room cooperativo

Tres Arduino Nano com RF24: gateway USB, no dos botoes e no do cofre. O notebook
executa backend e interface locais. Os dois desafios devem terminar antes do
prazo. O timer e a decisao de vitoria pertencem ao backend.

## Executar sem hardware

Requisitos: Node.js 22 ou superior e npm. Na raiz do projeto:

```sh
npm ci
npm run simulate
```

Abra **http://127.0.0.1:3000**. Aguarde os dois nos virtuais ficarem online,
escolha dificuldade e tempo e clique em **Iniciar partida**. Use os botoes e o
slider em **Bancada virtual**. A simulacao nao mede alcance nem interferencia RF.

## Executar com os Arduinos

1. Abra `firmware/CommunicationTest/CommunicationTest.ino` no **Arduino IDE**.
   Mantenha todos os arquivos `.h` da pasta. Instale Arduino AVR Boards e RF24,
   de TMRh20. Selecione Arduino Nano e o processador/bootloader da sua placa.
2. Grave cada placa com o `NODE_ID` correspondente:

| Placa | Papel | NODE_ID | Porta observada anteriormente |
| --- | --- | --- | --- |
| 010 | Gateway | 0 | /dev/cu.usbserial-140 |
| 013 | Botoes | 1 | /dev/cu.usbserial-130 |
| 031 | Cofre | 2 | /dev/cu.usbserial-120 |

As portas podem mudar; confirme em Ferramentas > Porta. O sistema pode listar
`/dev/tty.usbserial-140` como equivalente para a porta do gateway.

3. **Regrave os tres**: o pacote atual tem **12 bytes** e nao e compativel com a
   versao anterior de 8 ou 18 bytes.
4. Feche todos os Monitores Seriais. Mantenha os dois nos alimentados e conecte
   o gateway ao notebook.
5. Execute:

```sh
npm ci
npm start
```

6. Abra **http://127.0.0.1:3000**, selecione a porta do **gateway 010**, clique em
   **Conectar** e aguarde gateway e os dois nos online. Depois escolha a
   dificuldade e o prazo e clique em **Iniciar partida**.

Para listar portas pelo terminal: `npm run ports`. Para selecionar por ambiente:

```sh
SERIAL_PORT=/dev/cu.usbserial-140 npm start
```

A biblioteca [SerialPort](https://serialport.io/docs/guide-usage/) faz a ponte
USB. O backend tenta reabrir a mesma porta quando ela desconecta. Se o sistema
atribuir outra porta, selecione-a novamente na tela. Abrir a serial pode resetar
fisicamente o Nano; o backend aguarda READY antes de enviar a configuracao.

## Ligacoes

### Radios nos tres Nanos

| Radio nRF24L01+ | Nano |
| --- | --- |
| VCC | 3,3 V, nunca 5 V direto no modulo |
| GND | GND |
| CE | D7 |
| CSN | D8 |
| SCK | D13 |
| MOSI | D11 |
| MISO | D12 |
| IRQ | Sem conexao |

Manter A6 livre para variar a semente da espera aleatoria. Se usar fonte
separada para o radio, compartilhar GND. Modulos PA/LNA precisam de alimentacao
apropriada. A montagem existente usa shields com radios de antena integrada.

### No 1: botoes

| Cor | Pino | ID |
| --- | --- | --- |
| Amarelo | A0 | 1 |
| Vermelho | A1 | 2 |
| Verde | A2 | 3 |
| Azul | A3 | 4 |
| Preto | A4 | 5 |

Outro terminal de cada botao ao GND, com INPUT_PULLUP. Debounce de 30 ms e uma
acao por pressionamento; solte antes de pressionar de novo. Uma cor errada zera
a sequencia e soma erro. Varias bordas estabilizadas na mesma leitura contam
como erro. DONE permanece ate a proxima configuracao de partida.

### No 2: potenciometro

Extremidades em GND/5 V, cursor (output) em **A0**. O sentido fisico depende da
ligacao; a tela instrui **aumentar/diminuir** o valor. Leitura filtrada a cada
10 ms, escala de 0 a 100. Comece em 0..10, mantenha para armar e depois siga os
alvos alternados mostrados na tela. Permaneca em cada alvo pelo tempo indicado.
Ultrapassar a tolerancia ou inverter pelo menos seis pontos antes de confirmar
a etapa zera o cofre; volte a 0..10 para recomecar. OPEN permanece ate nova partida.

## Partidas e dificuldade

| Dificuldade | Cores | Alvos | Prazo padrao | Tolerancia | Permanencia |
| --- | --- | --- | --- | --- | --- |
| Facil | 5 | 3 | 180 s | +/-5 | 500 ms |
| Medio | 8 | 5 | 120 s | +/-3 | 400 ms |
| Dificil | 12 | 7 | 90 s | +/-2 | 300 ms |

O prazo pode ser ajustado entre 5 e 1800 segundos antes de iniciar. A semente
varia a combinacao por partida. Firmware e backend usam as mesmas regras.

- **Iniciar** cria ID novo, limpa progresso e envia configuracao aos nos.
- O tempo corre desde o clique, inclusive durante a sincronizacao.
- **Reiniciar** interrompe a partida, cria outro ID e coloca ambos em espera;
  clique em Iniciar para jogar novamente. Nao e preciso apertar RESET.
- Cada no envia heartbeat aproximadamente a cada segundo, mesmo parado. A tela
  considera offline apos 10 segundos sem estado recebido.
- Desconexoes nao pausam o timer. Ao retornar, a configuracao vigente e
  reconciliada. Reboot de um no perde seu progresso local; o prazo nao e renovado.
- Eventos antigos ou apos o fim do prazo nao causam vitoria. O backend declara
  vitoria apenas com os dois desafios concluidos na mesma partida.
- Reiniciar o servidor abandona a partida atual e coloca o hardware em espera.
  O contador de IDs fica em `data/game-id.json`, ignorado pelo Git. Nao apague
  esse arquivo durante uma sessao de hardware.

## Comunicacao didatica

Continuam as funcoes `envia()`, `recebe()` e `enviaAck()`, com arrays e espera
sequencial. Fluxo normal: **RTS -> CTS -> DATA -> ACK**. Timeout de 1 segundo,
tres tentativas, espera aleatoria de 50..200 ms; se falhar, repetir apos 1 segundo.
Entradas continuam sendo lidas durante as esperas. CRC16 ligado, auto ACK desligado.

| Bytes | Conteudo |
| --- | --- |
| 0 | Destino |
| 1 | Origem |
| 2 | DATA=0, ACK=1, RTS=2, CTS=3, CONFIG=4 |
| 3 | ID da transacao, 0..255 |
| 4..7 | Valor do jogo ou configuracao, uint32 |
| 8..11 | ID da partida, uint32 |

A copia dos uint32 usa a ordem de bytes nativa dos Nanos AVR. O backend nao le
pacotes binarios: recebe linhas de texto do gateway a 115200 baud.

O gateway responde **CONFIG** quando o no ainda nao conhece a partida. CONFIG
usa dificuldade no byte baixo e semente de 16 bits nos dois bytes seguintes do
valor. O no cancela a mensagem antiga, reinicia seu desafio e envia o estado
com o ID novo. CONFIG repetido nao zera progresso. Todas as trocas sao iniciadas
pelos nos; o gateway nao disputa o meio enviando comandos espontaneos.

O gateway confirma DATA repetido sem reaplicar. O jogo valida cada entrada
localmente; snapshots podem pular estados intermediarios no transporte, mas a
proxima mensagem traz o estado mais recente. ACK significa aceito no gateway,
nao armazenamento duravel no backend. Heartbeats permitem reenviar o estado caso
a linha USB seja perdida. Sem banco de ranking ou historico permanente nesta fase.

Comandos seriais, sempre terminados por newline:

```text
START 100 1 1234
STOP 101
DROP CTS
DROP DATA
DROP ACK
PING
```

Nao envie manualmente START/STOP enquanto o backend estiver controlando a porta.
Ao testar manualmente, use IDs crescentes. `a` e `d` continuam como aliases de
DROP ACK e DROP DATA, mas agora tambem precisam de newline no Monitor Serial.

A linha `EVENT node=1 game=100 value=...` e consumida pelo backend. Os numeros
codificam o estado do desafio; a interface mostra progresso e erros legiveis.
Snapshot dos botoes: tag bit 30, ultima cor 0..2, progresso 8..11, DONE 12,
erros 16..23, tamanho 24..27. Cofre: tag bit 31, posicao 0..6, progresso 8..10,
estado 11..12, erros 16..23 e ultimo erro 24..25.

## Diagnostico e verificacao

O painel mostra quadros recebidos/enviados, pedidos repetidos, duplicatas,
timeouts observados no gateway, descartes e tempo de RTS ate envio de ACK.
**Exportar evidencias** salva um JSON local com estado, contadores e as ultimas
200 linhas. Os contadores acumulam desde o inicio do servidor, entre partidas.

Os botoes de descarte armam **o proximo quadro do tipo**, inclusive heartbeat
de qualquer no. Verifique `TEST: ... descartado` e o incremento dos contadores.
Perda de ACK deve resultar em DUPLICATE e outro ACK, sem reaplicar a conclusao.
Repeticao de RTS nao prova colisao. O chip nao informa ao backend quantos CRCs
foram descartados. Simulacao nao demonstra resistencia a ruido fisico.

```sh
npm test
npm run test:firmware
# Opcional: Arduino CLI instalado, core AVR e RF24 ja disponiveis
npm run test:firmware -- --compile
```

Testes de firmware precisam de Python 3 e compilador C++. A compilacao AVR
opcional usa o Arduino CLI do PATH ou o instalado com Arduino IDE no macOS.
Os testes nao gravam placas.

Roteiro completo: [docs/TESTING.md](docs/TESTING.md).
Plano e commits: [docs/IMPLEMENTATION_PLAN.md](docs/IMPLEMENTATION_PLAN.md).
