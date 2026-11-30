import test from 'node:test';
import assert from 'node:assert/strict';
import { Diagnostics } from './diagnostics.js';

test('conta quadros, repeticao e latencia sem inferir ACK recebido', () => {
  let now = 0;
  const diagnostics = new Diagnostics(() => now);
  diagnostics.observe('RX RTS src=1 dst=0 id=1 value=123 game=5');
  now = 100;
  diagnostics.observe('FAULT armed=ACK');
  diagnostics.observe('TX CTS src=0 dst=1 id=1 value=123 game=5');
  diagnostics.observe('RX DATA src=1 dst=0 id=1 value=123 game=5');
  diagnostics.observe('TEST: ACK descartado');
  now = 1200;
  diagnostics.observe('RX RTS src=1 dst=0 id=1 value=123 game=5');
  diagnostics.observe('DUPLICATE: confirmado sem aplicar novamente');
  diagnostics.observe('TX ACK src=0 dst=1 id=1 value=123 game=5');
  diagnostics.observe('Timeout: DATA nao chegou');
  assert.deepEqual(diagnostics.view(), { rts: 2, cts: 1, data: 1, ack: 1, retries: 1, duplicates: 1, timeouts: 1, drops: 1, latencyMs: 1200, armed: null });
  diagnostics.observe('RX RTS src=1 dst=0 id=2 value=123 game=5');
  diagnostics.observe('RX RTS src=1 dst=0 id=1 value=123 game=5');
  assert.equal(diagnostics.view().retries, 1); // volta do ID nao conta como repeticao
});
