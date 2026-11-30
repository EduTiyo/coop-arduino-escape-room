# Plano: partida cooperativa completa

Manter Arduino IDE, pinagem atual e fluxo sequencial RTS/CTS/DATA/ACK.
Aplicacao local no notebook: Node.js, SerialPort, HTTP e eventos SSE; interface
HTML/CSS/JavaScript sem etapa de build. Sem publicacao externa.

## Commits e criterios

1. `docs: planejar integracao do jogo e testes de bancada`
   Este plano e exclusoes de arquivos locais.
2. `feat(firmware): configurar e reiniciar desafios por partida`
   Identificador de partida no pacote; comando serial START/STOP; configuracao
   entregue pelo gateway quando cada no solicita acesso; desafios por dificuldade;
   heartbeat e rejeicao de resultados antigos. Compilar os tres papeis e testar
   configuracao, reset, correlacao e desafios em C++.
3. `feat(backend): controlar partidas e integrar gateway serial`
   API local, timer autoritativo, estados idle/preparing/playing/won/lost,
   vitoria conjunta, contador persistente de partidas, serial com reconexao,
   transporte simulado e SSE. Testar prazo, eventos antigos, duplicatas e API.
4. `feat(frontend): adicionar tela cooperativa com timer e dificuldade`
   Selecionar porta/dificuldade, iniciar/reiniciar, cores, alvos e progresso dos
   dois desafios; controles simulados identificados. Testar no navegador,
   incluindo larguras de celular e desktop.
5. `feat(diagnostico): expor falhas e metricas da comunicacao`
   Painel de quadros RTS/CTS/DATA/ACK, pedidos repetidos, duplicatas, timeouts
   observados no gateway, descarte controlado e exportacao de evidencias.
   Atualizar README e roteiro de bancada; repetir checks e registrar limites.

## Contrato de partida

- Backend e dono do prazo. Tempo corre desde Iniciar, incluindo sincronizacao.
- Cada START ou STOP recebe ID novo e persistido. Eventos de outra partida nao
  alteram progresso nem causam vitoria. Reset limpa progresso nos dois nos.
- Gateway responde CONFIG a um RTS de partida diferente. Os nos continuam
  iniciando todas as trocas, evitando transmissoes concorrentes de comandos.
- Pacote passa de 8 a 12 bytes: quatro bytes finais identificam a partida.
  Regravar os tres Arduinos; nao misturar versoes.
- Heartbeats trazem estado atual mesmo sem movimento. Reabrir a serial ou resetar
  uma placa provoca reconciliacao com a configuracao atual; prazo nao e renovado.
- Facil: 5 cores e 3 alvos; medio: 8 cores e 5 alvos; dificil: 12 cores e 7 alvos.
  Sequencias derivadas da mesma semente no firmware, backend e simulador.
- Encerramento por tempo e definitivo no backend; um resultado tardio nao vence.

## Teste final

Primeiro executar testes automaticos e uma partida simulada completa, depois
gravar os tres Nanos e testar USB real. Fechar o Monitor Serial ao usar o backend.
Verificar vitoria, derrota, nova partida sem RESET, desligamento/reconexao,
descarte de CTS/DATA/ACK e funcionamento com os dois nos ativos.

Simulacao verifica software, nao alcance, alimentacao, contato ou interferencia
de RF. Repeticao de RTS observada nao prova colisao. CRC rejeitado pelo chip
nao aparece como contador de corrupcao no backend.

## Resultado da implementacao

As cinco etapas acima foram implementadas em commits separados. Testes de regras,
protocolo, configuracao, partidas, API/SSE, simulador e reconexao serial passaram;
os tres papeis foram compilados para Nano ATmega328P. A interface foi entregue
localmente, sem publicacao. Teste fisico e inspecao visual no navegador ficaram
pendentes por indisponibilidade dos respectivos dispositivos nesta sessao.
Veja `TESTING.md` para executar essas verificacoes.
