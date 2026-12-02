import test from 'node:test';
import assert from 'node:assert/strict';
import { once } from 'node:events';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { createApp, persistentIds } from './server.js';

const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
async function waitFor(predicate) {
  for (let i = 0; i < 100; i++) { if (await predicate()) return; await delay(30); }
  assert.fail('Condicao nao foi atingida no prazo.');
}
test('API simulada: sincronizar, vencer, reiniciar e rejeitar entrada invalida', async t => {
  let id = 0;
  const app = createApp({ simulated: true, nextId: () => ++id });
  t.after(() => new Promise(resolve => { app.close(); app.server.close(resolve); }));
  app.server.listen(0, '127.0.0.1'); await once(app.server, 'listening');
  const base = `http://127.0.0.1:${app.server.address().port}`;
  const page = await fetch(base + '/');
  assert.equal(page.status, 200);
  assert.match(await page.text(), /Preparar missão/);
  for (const asset of ['/app.js', '/style.css', '/sequence-player.js']) assert.equal((await fetch(base + asset)).status, 200);
  const get = async () => (await fetch(base + '/api/state')).json();
  const post = async (path, input = {}) => {
    const response = await fetch(base + path, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(input) });
    return { code: response.status, data: await response.json() };
  };
  await waitFor(async () => { const s = await get(); return s.nodes[1].online && s.nodes[2].online; });
  const started = await post('/api/start', { difficulty: 1, seconds: 30 });
  assert.equal(started.code, 200);
  await waitFor(async () => (await get()).phase === 'playing');
  const streamAbort = new AbortController();
  const stream = await fetch(base + '/api/events', { signal: streamAbort.signal });
  assert.match(stream.headers.get('content-type'), /text\/event-stream/);
  const reader = stream.body.getReader();
  assert.match(new TextDecoder().decode((await reader.read()).value), /data:/);
  assert.match(new TextDecoder().decode((await reader.read()).value), /data:/);
  await reader.cancel(); streamAbort.abort();
  let state = await get();
  const oldId = state.id;
  await post('/api/fault', { type: 'ACK' });
  assert.equal((await post('/api/buttons/ready', { gameId: oldId - 1, round: 0, errors: 0 })).code, 400);
  await post('/api/sim/button', { color: state.config.buttons[0] });
  assert.equal((await get()).nodes[1].progress, 0); // nao aceita antes das piscadas
  async function playRound(round, errors) {
    assert.equal((await post('/api/buttons/ready', { gameId: oldId, round, errors })).code, 200);
    await waitFor(async () => (await get()).nodes[1].inputEnabled);
    for (const color of state.config.buttonSequences[round]) await post('/api/sim/button', { color });
    await waitFor(async () => (await get()).nodes[1].rounds === round + 1);
  }
  await playRound(0, 0); await playRound(1, 0);
  await post('/api/buttons/ready', { gameId: oldId, round: 2, errors: 0 });
  await waitFor(async () => (await get()).nodes[1].inputEnabled);
  await post('/api/sim/button', { color: state.config.buttonSequences[2][0] % 5 + 1 });
  await waitFor(async () => (await get()).nodes[1].errors === 1);
  const failed = (await get()).nodes[1];
  assert.equal(failed.rounds, 2); assert.equal(failed.waiting, true);
  assert.equal((await post('/api/buttons/ready', { gameId: oldId, round: 2, errors: 0 })).code, 400);
  for (let round = 2; round < 5; round++) await playRound(round, 1);
  await post('/api/sim/position', { position: 0 });
  await delay(650);
  for (const target of state.config.targets) { await post('/api/sim/position', { position: target }); await delay(650); }
  await waitFor(async () => (await get()).phase === 'won');
  state = await get();
  assert.equal(state.nodes[1].done, true); assert.equal(state.nodes[2].done, true);
  const evidenceResponse = await fetch(base + '/api/evidence');
  assert.equal(evidenceResponse.status, 200);
  const evidence = await evidenceResponse.json();
  assert.equal(evidence.simulated, true);
  assert.ok(evidence.metrics.drops >= 1 && evidence.metrics.duplicates >= 1);
  assert.ok(evidence.limitations.length > 0);
  const reset = await post('/api/reset');
  assert.equal(reset.data.phase, 'idle'); assert.ok(reset.data.id > oldId);
  assert.equal((await post('/api/sim/position', { position: 101 })).code, 400);
  assert.equal((await post('/api/fault', { type: 'INVALID' })).code, 400);
  assert.equal((await post('/api/start', { difficulty: 1, seconds: 1 })).code, 400);
});
test('contador persiste entre reinicializacoes do servidor', () => {
  const directory = mkdtempSync(join(tmpdir(), 'room-ids-'));
  try {
    const first = persistentIds(directory); assert.equal(first(), 1); assert.equal(first(), 2);
    const reopened = persistentIds(directory); assert.equal(reopened(), 3);
  } finally { rmSync(directory, { recursive: true }); }
});
