# Roteiro de teste

## 1. Testes automaticos

Na raiz: `npm ci`, `npm test` e `npm run test:firmware`.
Para compilar os tres papeis sem upload: `npm run test:firmware -- --compile`.
Precisa do core Arduino AVR e da RF24 instalados no Arduino IDE/CLI.

Cobertura: partidas antigas, prazo inclusive na fronteira de expiracao,
reset, contador persistente, reconexao de estado, SSE, arquivos da interface,
vitoria simulada, descarte CTS/DATA/ACK, deduplicacao, validacao local e fixture
de semente compartilhada entre JavaScript e C++.

## 2. Bancada virtual

1. `npm run simulate`, abrir http://127.0.0.1:3000.
2. Conferir faixa MODO SIMULADO e ambos os nos online.
3. Iniciar Facil com 180 segundos; pressionar as cores indicadas usando as
   entradas simuladas. Conferir DONE e que a partida continua aguardando o cofre.
4. Mover o slider para 0, manter pelo menos 600 ms e observar o cofre armado.
   Mover para cada alvo mostrado e segurar pelo menos 600 ms. Conferir vitoria.
5. Reiniciar, selecionar Medio e depois Dificil; conferir 8/12 cores e 5/7 alvos.
6. Iniciar com 5 segundos e nao resolver; conferir derrota definitiva. Resolver
   entradas depois do prazo nao pode trocar a derrota por vitoria.
7. Repetir errando uma cor e invertendo o cofre antes de confirmar o alvo.
   Conferir contador de erros e reinicio apenas do desafio correspondente.
8. Testar os botoes de descarte. A falha pode atingir um heartbeat. Aguardar
   recuperacao e conferir contadores/log; exportar evidencias.
9. Recarregar a pagina durante partida; o timer nao deve recomecar.
10. Verificar visualmente em janela de desktop e celular, teclado, contraste,
    nomes das cores e ausencia de rolagem horizontal.

Simulador recebe diretamente as posicoes do slider; o teste fisico acrescenta
a filtragem ADC e as caracteristicas reais do potenciometro.

## 3. Gravacao e teste real

1. Reabrir o sketch atualizado do disco, mantendo todos os headers.
2. Gravar 010 com NODE_ID=0, 013 com NODE_ID=1 e 031 com NODE_ID=2.
3. Confirmar READY com `pacote=12`; todos precisam da mesma versao. Depois
   fechar o Monitor Serial e Serial Plotter de todas as placas.
4. Alimentar os dois nos, conectar o gateway ao notebook e rodar `npm start`.
5. Selecionar a porta do gateway, Conectar e aguardar ambos online. Se o nome
   mudou, usar `npm run ports` para identificar a porta atual.
6. Iniciar Facil; conferir configuracao/sincronizacao dos dois nos e timer.
7. Resolver os botoes fisicos na ordem da tela. Segurar um botao deve contar
   uma vez; erro deve zerar o progresso. Verde A2 tambem precisa ser conferido.
8. Girar o potenciometro: comecar em 0..10, seguir aumentar/diminuir conforme
   os alvos e a tolerancia da tela. Conferir vitoria somente com os dois completos.
9. Reiniciar pela tela e repetir. Nao apertar RESET para iniciar a nova partida.
   Confirmar ID novo, progresso limpo e combinacoes conforme dificuldade.

## 4. Recuperacao e evidencia para avaliacao

| Teste | Resultado esperado |
| --- | --- |
| Descartar CTS | Novo RTS e recuperacao; nao aplicar DATA sem permissao |
| Descartar DATA | Repetir mesma transacao e aplicar uma vez |
| Descartar ACK | DATA repetido, DUPLICATE e nova confirmacao |
| Desligar um no por >10 s | Mostrar offline; prazo continua |
| Religar no | Configurar partida atual e mostrar seu progresso reiniciado |
| Remover USB do gateway | Mostrar desconexao; servidor tenta reabrir a mesma porta |
| Reconectar gateway | Reenviar configuracao vigente sem reiniciar prazo |
| Recarregar navegador | Recuperar estado e timer do servidor |
| Reiniciar servidor | Criar ID novo e voltar a espera; nao retomar partida antiga |
| Ruido/atenuacao real na bancada | Observar recuperacao e falhas; nao prometer entrega com canal bloqueado |

Para cada caso, exportar JSON antes/depois ou registrar o log. ACK transmitido
nao confirma recepcao no no; os pedidos repetidos e o estado final ajudam a
interpretar a troca. O painel nao mede RSSI nem corrupcoes descartadas pelo CRC.
A verificacao mecanica anteriormente adiada continua pendente; esses testes nao
comprovam que o contato intermitente foi reparado.

## 5. Limites da verificacao nesta implementacao

Foram executados testes automaticos de C++, Node/API/SSE/simulador e compilacao
AVR dos tres papeis. Nenhuma placa USB estava disponivel para testar esta versao.
O recurso de controle do navegador estava indisponivel, portanto inspecao visual
real (desktop/celular) e interacoes da tela precisam ser feitas manualmente.
