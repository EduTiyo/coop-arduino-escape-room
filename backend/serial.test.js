import test from 'node:test';
import assert from 'node:assert/strict';
import { EventEmitter } from 'node:events';
import { SerialGateway } from './serial.js';

const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
class Port extends EventEmitter {
  static instances = [];
  constructor(options) { super(); this.path = options.path; this.isOpen = false; Port.instances.push(this); }
  open() { queueMicrotask(() => { this.isOpen = true; this.emit('open'); }); }
  close() { this.isOpen = false; this.emit('close'); }
  write(value, callback) { this.lastWrite = value; callback?.(null); }
}
test('trocar porta durante abertura fecha a conexao antiga', async t => {
  Port.instances = [];
  const gateway = new SerialGateway(Port, 5); t.after(() => gateway.close());
  gateway.connect('antiga'); gateway.connect('nova');
  await sleep(10);
  assert.equal(Port.instances[0].isOpen, false);
  assert.equal(Port.instances[1].isOpen, true);
  assert.equal(gateway.connected, false);
  Port.instances[1].emit('data', Buffer.from('READY gateway\n'));
  assert.equal(gateway.connected, true);
  gateway.write('STOP 1');
  assert.equal(Port.instances[1].lastWrite, 'STOP 1\n');
});
test('erro da serial fecha, reconecta e aguarda READY novamente', async t => {
  Port.instances = [];
  const gateway = new SerialGateway(Port, 5); t.after(() => gateway.close());
  gateway.connect('usb'); await sleep(5);
  const first = Port.instances[0]; first.emit('data', Buffer.from('READY gateway\n'));
  assert.equal(gateway.connected, true);
  first.emit('error', new Error('desconectado'));
  assert.equal(gateway.connected, false); assert.equal(first.isOpen, false);
  await sleep(15);
  assert.equal(Port.instances.length, 2);
  const second = Port.instances[1]; second.emit('data', Buffer.from('READY gate'));
  assert.equal(gateway.connected, false);
  second.emit('data', Buffer.from('way\n'));
  assert.equal(gateway.connected, true);
});
