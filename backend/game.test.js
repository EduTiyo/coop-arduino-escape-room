import test from 'node:test';
import assert from 'node:assert/strict';
import { Game } from './game.js';
import { rules, buttonValue, safeValue } from './rules.js';

function fixture() {
  let id = 0, now = 1000;
  return { game: new Game(() => ++id, () => now), advance: ms => { now += ms; } };
}
function doneButtons(config) { return buttonValue({ progress: 0, rounds: 5, color: 5, errors: 0, input: false }, config.buttonCount); }
function doneSafe(config) { return safeValue({ progress: config.safeCount, status: 2, position: config.targets.at(-1), errors: 0, lastError: 0 }); }

test('vitoria exige os dois desafios da mesma partida', () => {
  const { game } = fixture();
  game.start(1, 30, 1234);
  assert.equal(game.receive(1, game.id - 1, doneButtons(game.config)), false);
  assert.equal(game.receive(1, game.id, doneButtons(game.config)), true);
  assert.equal(game.phase, 'preparing');
  game.receive(1, game.id, doneButtons(game.config)); // duplicata nao causa vitoria
  game.receive(2, game.id, doneSafe(game.config));
  assert.equal(game.phase, 'won');
});
test('prazo e definitivo, inclusive durante sincronizacao', () => {
  const { game, advance } = fixture();
  game.start(1, 5, 1);
  game.receive(1, game.id, doneButtons(game.config));
  advance(5000);
  assert.equal(game.receive(2, game.id, doneSafe(game.config)), false);
  assert.equal(game.phase, 'lost');
  assert.equal(game.view().remainingMs, 0);
});
test('reset usa ID novo, limpa progresso e ignora conclusao antiga', () => {
  const { game } = fixture();
  game.start(2, 30, 9);
  const oldId = game.id;
  game.receive(1, game.id, doneButtons(game.config));
  game.reset();
  game.start(3, 30, 10);
  assert.ok(game.id > oldId);
  assert.deepEqual(game.nodes, {});
  assert.equal(game.receive(2, oldId, doneSafe(rules(2, 9))), false);
  assert.equal(game.phase, 'preparing');
  assert.equal(game.config.buttonCount, 12);
});
test('reboot do no reduz o progresso sem renovar prazo', () => {
  const { game, advance } = fixture();
  game.start(1, 30, 1234);
  const deadline = game.deadline;
  game.receive(1, game.id, doneButtons(game.config));
  advance(1000);
  game.receive(1, game.id, buttonValue({ progress: 0, color: 0, errors: 0 }, 5));
  assert.equal(game.nodes[1].done, false);
  assert.equal(game.deadline, deadline);
});
test('online expira, valores invalidos e dificuldade errada sao rejeitados', () => {
  const { game, advance } = fixture();
  game.observe(1); assert.equal(game.online(1), true);
  advance(10000); assert.equal(game.online(1), false);
  game.start(1, 30, 1);
  assert.equal(game.receive(1, game.id, 123), false);
  assert.equal(game.receive(1, game.id, doneButtons(rules(3, 1))), false);
  assert.throws(() => game.start(9, 10));
});
test('regras deterministicas mantem faixas e dificuldades', () => {
  for (const difficulty of [1, 2, 3]) {
    const config = rules(difficulty, 1234);
    assert.deepEqual(config, rules(difficulty, 1234));
    assert.equal(config.buttons.length, config.buttonCount);
    assert.ok(config.buttons.every(color => color >= 1 && color <= 5));
    assert.equal(config.buttonSequences.length, 5);
    config.buttonSequences.forEach((sequence, round) => {
      assert.equal(sequence.length, config.buttonCount + round);
      assert.equal(new Set(sequence).size, 5);
    });
    assert.ok(config.targets.every((target, i) => i % 2 ? target >= 15 && target <= 30 : target >= 70 && target <= 85));
  }
});

test('fixture compartilhada com C++ mantem a mesma sequencia no frontend e Nano', () => {
  const config = rules(1, 1234);
  assert.deepEqual(config.buttonSequences, [[1,5,2,4,3], [2,1,4,5,3,5], [1,4,5,2,3,1,5], [2,3,4,5,1,4,1,2], [3,2,1,5,4,5,1,4,5]]);
  assert.deepEqual(config.targets, [71, 29, 85]);
});

test('ARM e liberado apenas para a apresentacao atual e antes do prazo', () => {
  const { game, advance } = fixture(); game.start(1, 30, 1234);
  game.receive(1, game.id, buttonValue({ progress: 0, rounds: 0, color: 0, errors: 0, input: false }, 5));
  assert.equal(game.buttonReady(game.id, 0, 0), `ARM ${game.id} 0 0`);
  assert.throws(() => game.buttonReady(game.id - 1, 0, 0));
  assert.throws(() => game.buttonReady(game.id, 1, 0));
  assert.throws(() => game.buttonReady(game.id, 0, 1));
  game.receive(1, game.id, buttonValue({ progress: 1, rounds: 0, color: 1, errors: 0, input: true }, 5));
  assert.throws(() => game.buttonReady(game.id, 0, 0));
  advance(30000); assert.throws(() => game.buttonReady(game.id, 0, 0));
});
