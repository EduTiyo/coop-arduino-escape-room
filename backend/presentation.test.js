import test from 'node:test';
import assert from 'node:assert/strict';
import { SequencePlayer } from '../web/sequence-player.js';

test('apresentacao pisca cores repetidas separadamente e termina somente apos a ultima pausa', async () => {
  const flashes = [], phases = [], waits = [];
  const player = new SequencePlayer({ flash: color => flashes.push(color), phase: phase => phases.push(phase), wait: async ms => { waits.push(ms); } });
  assert.equal(await player.play([4, 4, 1, 5], { flashMs: 600, gapMs: 250, leadMs: 900 }), true);
  assert.deepEqual(flashes, [null, 4, null, 4, null, 1, null, 5, null]);
  assert.deepEqual(waits, [900, 600, 250, 600, 250, 600, 250, 600, 250]);
  assert.deepEqual(phases, ['showing', 'ready']);
});
test('cancelar por desconexao ou nova partida nunca libera entrada da apresentacao antiga', async () => {
  const phases = [], flashes = [], gates = [];
  const player = new SequencePlayer({ flash: color => flashes.push(color), phase: phase => phases.push(phase), wait: () => new Promise(resolve => gates.push(resolve)) });
  const playing = player.play([1, 2, 3], { flashMs: 600, gapMs: 250 });
  player.cancel(); gates.shift()();
  assert.equal(await playing, false);
  assert.ok(!phases.includes('ready'));
  assert.deepEqual(flashes, [null, null]);
});

