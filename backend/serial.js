import { EventEmitter } from 'node:events';
import { SerialPort } from 'serialport';

export class SerialGateway extends EventEmitter {
  constructor(Port = SerialPort, retryMs = 2000) { super(); this.Port = Port; this.retryMs = retryMs; this.connected = false; this.path = null; this.port = null; this.retry = null; this.generation = 0; }
  connect(path) {
    this.disconnect();
    this.path = path;
    const generation = this.generation;
    const open = () => {
      if (generation !== this.generation) return;
      let buffer = '';
      const port = this.port = new this.Port({ path, baudRate: 115200, autoOpen: false });
      const disconnected = () => {
        if (generation !== this.generation || this.port !== port) return;
        this.connected = false; this.emit('connection', false);
        if (!this.retry) this.retry = setTimeout(() => { this.retry = null; open(); }, this.retryMs);
      };
      port.on('data', chunk => {
        if (generation !== this.generation) return;
        buffer += chunk.toString('utf8');
        if (buffer.length > 16384) buffer = buffer.slice(-8192);
        let index;
        while ((index = buffer.indexOf('\n')) >= 0) {
          const line = buffer.slice(0, index).trim(); buffer = buffer.slice(index + 1);
          if (/^BOOT node=0/.test(line)) { this.connected = false; this.emit('connection', false); }
          if (/^READY/.test(line) && !this.connected) { this.connected = true; this.emit('connection', true); }
          if (line) this.emit('line', line);
        }
      });
      port.on('error', error => {
        if (generation !== this.generation || this.port !== port) return;
        this.emit('line', `SERIAL ERROR ${error.message}`);
        if (port.isOpen) port.close(); else disconnected();
      });
      port.on('close', disconnected);
      port.on('open', () => {
        if (generation !== this.generation) { port.close(); return; }
        setTimeout(() => { if (generation === this.generation && port.isOpen) port.write('PING\n', error => { if (error) this.emit('line', `SERIAL ERROR ${error.message}`); }); }, 2000).unref();
      });
      port.open();
    };
    open();
  }
  write(command) {
    if (!this.connected || !this.port?.isOpen) throw new Error('Gateway ainda não está pronto.');
    this.port.write(command + '\n', error => { if (error) this.emit('line', `SERIAL ERROR ${error.message}`); });
  }
  disconnect() {
    this.generation++;
    clearTimeout(this.retry); this.retry = null;
    if (this.port?.isOpen) this.port.close();
    this.port = null; this.connected = false; this.path = null;
  }
  close() { this.disconnect(); }
}
export async function listPorts() {
  return (await SerialPort.list()).map(({ path, manufacturer, serialNumber }) => ({ path, manufacturer, serialNumber }));
}
