import test from 'node:test';
import assert from 'node:assert/strict';
import { EventEmitter, once } from 'node:events';
import { createApp } from './server.js';

test('rajada de logs nao encerra o SSE nem atrasa o estado seguinte', async t => {
  let id = 0;
  const transport = new EventEmitter();
  Object.assign(transport, { connected: false, close() {}, write() {} });
  const app = createApp({ nextId: () => ++id, transport });
  const abort = new AbortController();
  t.after(() => { abort.abort(); app.close(); return new Promise(resolve => app.server.close(resolve)); });
  app.server.listen(0, '127.0.0.1'); await once(app.server, 'listening');
  const response = await fetch(`http://127.0.0.1:${app.server.address().port}/api/events`, { signal: abort.signal });
  const reader = response.body.getReader();
  await reader.read();
  // A captura real tem varias linhas com o mesmo timestamp: uma unica leitura
  // USB pode trazer uma rajada. O cliente deve continuar conectado apos ela.
  for (let i = 0; i < 200; i++) transport.emit('line', `RX RTS src=2 dst=0 id=${i} value=2165114880 game=6`);
  transport.emit('line', 'AFTER_BURST');
  let text = '';
  const deadline = Date.now() + 2500;
  while (!text.includes('AFTER_BURST') && Date.now() < deadline) {
    const chunk = await reader.read();
    assert.equal(chunk.done, false, 'SSE foi fechado por backpressure e deixou a interface desatualizada');
    text += new TextDecoder().decode(chunk.value);
  }
  assert.ok(text.includes('AFTER_BURST'));
  await reader.cancel();
});
