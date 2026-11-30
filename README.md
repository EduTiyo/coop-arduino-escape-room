# Escape room cooperativo — comunicacao e desafios

Tres Nanos classicos ATmega328P com um nRF24L01+ por placa. O gateway tem ID 0;
os nos tem IDs 1 e 2. O no 1 valida uma sequencia de cores; o no 2 le a posicao
do potenciometro de 0 a 100 e valida uma combinacao de cofre. Ambos enviam seu
estado pelo radio. Backend, timer, dificuldade e vitoria conjunta ainda serao
implementados.

## Comunicacao simplificada

Esta versao usa a ideia do exemplo da disciplina: arrays de bytes,
`stopListening()`, `write()`, `startListening()` e um `while` esperando resposta.
As funcoes principais ficam no proprio sketch:

- `envia()`: envia RTS, espera CTS, envia DATA e espera ACK.
- `esperaResposta()`: confere destino, origem, controle, ID e valor da resposta.
- `recebe()`: no gateway, recebe RTS, responde CTS, espera DATA e aplica os dados.
- `enviaAck()`: confirma DATA manualmente.

O fluxo e sequencial, sem maquina de estados de comunicacao:

```text
No                         Gateway
RTS ---------------------->
    <---------------------- CTS
DATA --------------------->
    <---------------------- ACK
```

O pacote e `byte pacote[8]`:

| Posicao | Conteudo |
| --- | --- |
| 0 | Destino: 0 gateway, 1 botoes, 2 cofre |
| 1 | Origem |
| 2 | Controle: DATA=0, ACK=1, RTS=2, CTS=3 |
| 3 | ID da mensagem (0..255, depois volta a 0) |
| 4..7 | Valor de 32 bits produzido pelo desafio |

`colocaValor()` e `leValor()` apenas copiam o valor entre o array e uma variavel.
Os numeros grandes de `value` continuam representando progresso, erros e
conclusao; essa codificacao pertence ao jogo e nao mudou.

Cada resposta tem timeout de 1 segundo. O no tenta tres vezes, com espera
aleatoria de 50 a 200 ms entre tentativas. Se nao confirmar, guarda o mesmo
pacote, espera 1 segundo e tenta novamente automaticamente. Nao e necessario
comando `r`. O ID e o valor so mudam ao preparar uma nova mensagem.

O gateway guarda somente o ultimo ID e valor de cada no. Se DATA se repetir,
envia outro ACK sem aplicar novamente. CRC16 continua ligado, auto ACK fica
desligado. O gateway atende um RTS por vez: o outro no pode precisar repetir seu
pedido. Nao ha anuncio de reserva nem espera exponencial nesta versao.

As esperas sao bloqueantes para o fluxo do programa, como no exemplo; dentro
delas, `atualizaEntradas()` continua lendo os controles, para o jogo nao parar
de reconhecer os movimentos. Essa funcao nao executa novos envios de radio.

**Regrave os tres Arduinos.** O novo formato de 8 bytes nao e compativel com o
firmware anterior de 18 bytes. Mantenha os mesmos pinos, canal e IDs.

## Cofre de demonstracao

O no 2 reconhece esta combinacao fixa, na escala 0 a 100:

1. Posicione entre 0 e 10 e segure por 400 ms para iniciar.
2. Gire no sentido que **aumenta** o valor ate **70** e segure por 400 ms.
3. Gire no sentido que **diminui** o valor ate **25** e segure por 400 ms.
4. Aumente ate **55** e segure por 400 ms para abrir.

Cada alvo tolera +/-3 pontos. O sentido fisico do giro depende da orientacao e
da ligacao do potenciometro. Ultrapassar a faixa do alvo ou inverter o movimento
em pelo menos 6 pontos antes de completar a etapa zera a combinacao e incrementa
o contador de erros. Volte a 0..10 para recomecar. Depois de OPEN, permanece
aberto ate reiniciar o no 2; ainda nao ha inicio/reset de partida por backend.

Para testar pelo Arduino IDE, reabra o sketch do disco (nao sobrescreva com uma
aba antiga) e mantenha todos os headers da pasta:

1. Grave a versao atual com `NODE_ID 0` no gateway 010.
2. Grave com `NODE_ID 2` no no 2, placa 031. O no 1 nao precisa ser regravado.
3. Abra o monitor do gateway a 115200 baud e acompanhe `SAFE state=...`.

As portas da sessao anterior eram gateway `/dev/cu.usbserial-140` e no 2
`/dev/cu.usbserial-120`. Confirme as portas atuais em Ferramentas > Porta,
pois podem mudar apos reconectar.

O resultado esperado e:

```text
SAFE state=WAIT_START steps=0/3 position=... errors=0 last_error=0
SAFE state=PLAYING steps=0/3 position=... errors=0 last_error=0
SAFE state=PLAYING steps=1/3 position=70 errors=0 last_error=0
SAFE state=PLAYING steps=2/3 position=25 errors=0 last_error=0
SAFE state=OPEN steps=3/3 position=55 errors=0 last_error=0
```

`last_error=1` significa inversao antecipada; `2`, alvo ultrapassado. O campo
guarda o ultimo erro mesmo apos recomecar; o contador satura em 255. As posicoes
do exemplo podem variar dentro da tolerancia.

A validacao ocorre em cada amostragem filtrada, mesmo durante espera aleatoria e espera
por ACK. O radio envia snapshots: se varias etapas ocorrerem durante uma falha
de enlace, a proxima transacao envia o estado mais recente, incluindo OPEN e o
total de erros. Se falhar, o no tenta reenviar automaticamente. O estado esta
em RAM; reset apaga o progresso.

O snapshot usa o campo `value`: bit 31 indica cofre; bits 0..6 sao a posicao,
8..10 etapas completas, 11..12 estado (0 espera, 1 jogando, 2 aberto), 16..23
erros e 24..25 ultimo erro. O pacote tem 8 bytes e ACK manual. Posicoes simples
tambem sao aceitas se enviadas no formato novo; pacotes antigos de 18 bytes
nao sao compativeis.

## Potenciometro no no 2 (placa 031)

Com a placa desligada, ligue as extremidades do potenciometro ao GND e ao 5 V,
e o cursor (terminal central/output) ao **A0**. Nao use A2 para o cursor nesta
montagem. O A0 dos botoes pertence a outra placa, portanto nao ha conflito.

O boot imprime `POT: cursor=A0 ...`. A primeira posicao e enviada automaticamente
dentro do snapshot do cofre. Ao girar, acompanhe `position=...` nas mensagens
`SAFE` tanto no no 2 quanto no gateway atualizado. Nao e necessario regravar o
no 1 para este teste.

A leitura ocorre a cada 10 ms, usa filtro exponencial, histerese de dois pontos
e intervalo minimo de 200 ms entre novas mensagens. Posicoes 0 e 100 podem gerar
atualizacao com diferenca de um ponto. A posicao inicial tambem e enviada.
Enquanto um pacote aguarda ACK, ele permanece imutavel; a leitura continua e a
proxima mensagem usa a posicao mais recente. Nao se preserva todo o historico
do movimento; o cofre ja valida direcoes e alvos localmente, antes do transporte.

Teste girando devagar entre os extremos: o gateway deve receber valores proximos
de 0 e 100. Deixe parado e confira que para de gerar novos eventos depois que o
filtro estabilizar. Se a comunicacao falhar, ele tenta novamente automaticamente.

## Botoes no no 1 (placa 013)

Cada botao deve conectar o pino ao **GND** quando pressionado. O firmware usa
`INPUT_PULLUP`, entao solto e HIGH e pressionado e LOW. Se a montagem usa
resistores externos ou conexao ao 5 V, revise a ligacao antes de usar este modo.

| Cor | Pino | ID da cor |
| --- | --- | --- |
| Amarelo | A0 | 1 |
| Vermelho | A1 | 2 |
| Verde | A2 | 3 |
| Azul | A3 | 4 |
| Preto | A4 | 5 |

Ha debounce de 30 ms e um evento por pressionamento. Solte antes de pressionar
novamente. Botoes ja pressionados ao ligar precisam ser soltos e pressionados
para gerar um evento. Se varias bordas estabilizarem na mesma leitura, isso
conta como erro: apertar todos os botoes juntos nao completa a sequencia.

Grave o sketch atualizado com `NODE_ID 0` no gateway 010 e depois `NODE_ID 1`
na placa 013. O no 2 nao precisa ser atualizado nesta etapa. Reabra o sketch do
disco se o Arduino IDE ainda exibir a versao anterior; mantenha todos os arquivos
`.h` na pasta e nao sobrescreva os novos arquivos com uma aba antiga.

A sequencia fixa e **AMARELO -> VERMELHO -> VERDE -> AZUL -> PRETO**.
Uma cor errada zera o progresso e incrementa `errors`; a cor errada nao e
reaproveitada como inicio de nova tentativa, mesmo que seja amarelo. Comece
novamente desde o amarelo. Depois de concluir, o estado fica DONE e novos
pressionamentos sao ignorados ate reiniciar a placa 013.

No monitor do gateway atualizado a 115200 baud, o esperado e:

```text
BUTTONS state=PLAYING steps=0/5 last=NONE errors=0
BUTTONS state=PLAYING steps=1/5 last=AMARELO errors=0
BUTTONS state=PLAYING steps=2/5 last=VERMELHO errors=0
BUTTONS state=PLAYING steps=3/5 last=VERDE errors=0
BUTTONS state=PLAYING steps=4/5 last=AZUL errors=0
BUTTONS state=DONE steps=5/5 last=PRETO errors=0
```

O no valida cada pressionamento localmente, inclusive enquanto o radio aguarda
ACK. A antiga FIFO de eventos brutos foi substituida por snapshots de progresso.
Uma transacao em voo e imutavel; ao termina-la, a proxima envia o estado mais
recente. Alguns estados intermediarios podem nao aparecer no gateway durante
pressionamentos rapidos ou falhas de enlace, mas a conclusao local permanece
disponivel para envio. Nao se preserva um historico de todas as cores.

O bit 30 de `value` indica snapshot dos botoes; bits 0..2 representam ultima
cor (0 nenhuma), 8..10 progresso, 11 conclusao, 16..23 erros (satura em 255) e
24..27 tamanho da sequencia. O pacote tem 8 bytes. Cores simples tambem sao
aceitas se enviadas nesse formato, sem inferir progresso delas. Atualize as
tres placas para a comunicacao simplificada.

Se a transmissao falhar, o no retenta automaticamente o pacote pendente e depois
envia o estado atual. Reiniciar apaga o progresso.

Teste a sequencia completa; reinicie e erre propositalmente na terceira cor;
confira `steps=0/5 errors=1`. Segure um botao e confira que nao repete o passo.
Envie `a` no gateway antes do preto final para testar retransmissao sem aplicar
a conclusao duas vezes. O pacote de teste descartado pode ser do cofre se o
no 2 tambem estiver transmitindo; para isolar, desligue o no 2 nesse teste.

## Ligacao em cada Nano

Desligue a alimentacao antes de montar. Confira os nomes impressos no modulo;
nao deduza a posicao dos pinos pela orientacao de uma foto.

| nRF24L01+ | Nano classico |
| --- | --- |
| VCC | 3,3 V (nunca 5 V no modulo sem adaptador/regulador) |
| GND | GND |
| CE | D7 |
| CSN / CS | D8 |
| SCK | D13 |
| MOSI | D11 |
| MISO | D12 |
| IRQ | Sem conexao |

Use fios curtos e um capacitor de aproximadamente 10 uF entre VCC e GND perto
do radio, respeitando a polaridade. Modulos PA/LNA com antena externa precisam
de fonte de 3,3 V apropriada; nao conte com a saida do Nano para alimenta-los.
Uma fonte separada precisa compartilhar GND com o Nano. A6 deve ficar livre
neste teste, pois e usado para gerar uma semente aleatoria de inicializacao.

## Compilar e gravar com Arduino IDE

1. No Gerenciador de Placas, instale **Arduino AVR Boards**, se necessario.
2. No Gerenciador de Bibliotecas, instale **RF24**, de **TMRh20**.
3. Abra `firmware/CommunicationTest/CommunicationTest.ino`. Mantenha todos os
   arquivos `.h` na mesma pasta; eles aparecem em outras abas do sketch.
4. Em **Ferramentas > Placa**, selecione **Arduino Nano**. Em **Processador**,
   selecione **ATmega328P**. Se o upload falhar por sincronizacao, tente
   **ATmega328P (Old Bootloader)**. Selecione a porta USB correspondente.
5. Clique em **Verificar** para compilar.
6. Conecte uma placa por vez. Altere `#define NODE_ID 0` no inicio do sketch:
   use **0** para o gateway, **1** para o primeiro no e **2** para o segundo.
   Clique em **Carregar** para cada placa e etiquete seu papel.
7. Mantenha os tres alimentados. Selecione a porta do gateway e abra o
   **Monitor Serial** a **115200 baud**.

O mesmo sketch serve para as tres placas; apenas `NODE_ID` muda entre uploads.
Feche outros programas que estejam usando a porta serial antes de carregar.

O esperado e `BOOT node=0`, `READY`, e ciclos `RX RTS`, `TX CTS`, `RX DATA`,
`APPLY node=1 value=...`, `BUTTONS state=...`, `TX ACK`. Devem aparecer eventos dos dois nos.
No no 1, pressione um botao; no no 2, gire o potenciometro. No monitor de cada no, procure
`DELIVERED attempts=...`.

## Testes de recuperacao

1. No monitor do gateway envie `a`: o proximo ACK sera descartado. O no deve
   retransmitir; o gateway imprime `DUPLICATE` e confirma sem repetir `APPLY`.
2. Envie `d`: o proximo DATA sera ignorado. Deve ocorrer retransmissao e um unico
   `APPLY` para aquela transacao.
3. Desligue o gateway e acompanhe um no. Apos tres tentativas, ele imprime
   `Pacote nao confirmado apos 3 tentativas`, espera 1 segundo e tenta novamente.
   Religue o gateway: o no deve confirmar e continuar sem comando `r`.
4. Mantenha os dois nos transmitindo para observar disputa e repeticoes.

## Limites desta etapa

O algoritmo acima e uma base didatica. ACK significa aceito no gateway, nao
persistido em backend. A deduplicacao e volatil e so compara a ultima mensagem:
nao existe sessao, versao de protocolo nem identificador de partida. Nao garante
separacao entre dados antigos e uma nova partida apos reiniciar as placas.

A futura integracao deve incluir ID de partida, reconciliacao de estado e
confirmacao de entrega ao backend. Nao ha troca automatica de canal, autenticacao
nem garantia de entrega sob interferencia continua. Canal 76 e apenas um ponto
de partida; alterar o canal exige regravar os tres com o mesmo valor.

Nao confunda `TX` com entrega: somente `DELIVERED` confirma o ACK no no.
Testes por descarte simulado verificam a logica, mas nao substituem testes
fisicos com os tres radios e com interferencia real.

Testes de logica no computador (nao substituem compilacao AVR nem
teste eletrico):

```sh
c++ -std=c++11 -Wall -Wextra -Werror tests/buttons_test.cpp -o /tmp/escape-room-buttons-test
/tmp/escape-room-buttons-test
c++ -std=c++11 -Wall -Wextra -Werror tests/potentiometer_test.cpp -o /tmp/escape-room-pot-test
/tmp/escape-room-pot-test
c++ -std=c++11 -Wall -Wextra -Werror tests/safe_lock_test.cpp -o /tmp/escape-room-safe-test
/tmp/escape-room-safe-test
c++ -std=c++11 -Wall -Wextra -Werror tests/button_challenge_test.cpp -o /tmp/escape-room-button-challenge-test
/tmp/escape-room-button-challenge-test
```

Testes da comunicacao real do sketch com radio simulado:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -Itests/stubs -DNODE_ID=0 tests/simple_communication_test.cpp -o /tmp/escape-room-simple-gateway-test
/tmp/escape-room-simple-gateway-test
c++ -std=c++11 -Wall -Wextra -Werror -Itests/stubs -DNODE_ID=1 tests/simple_communication_test.cpp -o /tmp/escape-room-simple-node-test
/tmp/escape-room-simple-node-test
```
