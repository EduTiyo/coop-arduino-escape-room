import test from 'node:test';
import assert from 'node:assert/strict';
import { SimulatedGateway } from './simulator.js';

const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
test('cofre simulado tolera movimento dentro da propria faixa de partida', t => {
  const gateway = new SimulatedGateway(); t.after(() => gateway.close());
  gateway.write('START 123 1 1234');
  gateway.safe.position = 9;
  gateway.updateSafe(0); gateway.updateSafe(500);
  assert.equal(gateway.safe.status, 1);
  gateway.safe.position = 2; gateway.updateSafe(510);
  assert.equal(gateway.safe.status, 1); assert.equal(gateway.safe.errors, 0);
});
test('descarte simulado de CTS, DATA e ACK recupera a entrega sem duplicar EVENT', async t => {
  const gateway = new SimulatedGateway();
  t.after(() => gateway.close());
  const lines = []; gateway.on('line', line => lines.push(line));
  gateway.write('START 123 1 1234');
  gateway.write('ARM 123 0 0');
  for (const [index, type] of ['CTS', 'DATA', 'ACK'].entries()) {
    const start = lines.length;
    gateway.write('DROP ' + type);
    gateway.press(gateway.config.buttons[index]);
    await sleep(180);
    const transaction = lines.slice(start);
    assert.ok(transaction.includes(`TEST: ${type} descartado`));
    assert.equal(transaction.filter(line => line.startsWith('EVENT node=1')).length, 1);
    assert.ok(transaction.filter(line => line.startsWith('RX RTS src=1')).length >= 2);
  }
});
